/* The wall as a Home Assistant device (HA.md "The wall in Home
 * Assistant"): MQTT discovery via esp-mqtt. Portable logic (entities,
 * payloads, commands, backoff) is ha_mqtt.h, host-tested; this file is
 * NVS, the client lifecycle and applying commands.
 *
 * Heap posture: the task below is the only permanent cost while the
 * integration is off (it idles, checking the configuration). The
 * esp-mqtt client is created only when enabled with a broker, with
 * 1 KiB in/out buffers (the largest payload, a discovery config, is
 * ~0.8 KiB) and a 4 KiB task stack; while the broker is unreachable it
 * is destroyed between attempts, so a dead broker holds no buffers.
 * Reconnects back off 5 s doubling to 5 min (fw_mqtt_backoff_ms); the
 * failure count only resets after a connection stays up 60 s, so a
 * connect-then-die loop backs off instead of spinning at 5 s.
 * Discovery, availability and state publish QoS 0 retained: retained
 * delivery is what HA needs, while QoS 1 kept all 26 discovery configs
 * in the esp-mqtt outbox in heap until PUBACK (~20 KiB burst), which
 * closed the client on this heap and looped. Command subscriptions
 * stay QoS 1; the LWT stays QoS 1 (broker-side).
 *
 * Commands from HA are applied on this task, never in the MQTT event
 * handler, through fw_settings_apply + fw_store_save +
 * fw_feed_settings_changed: exactly the dashboard's path, so validation,
 * revision handling and the feed/display reload are the same. Board
 * switches go through fw_ha_config_save; ha_client reloads its config
 * every cycle, so they take effect within ~20 s. The state document is
 * republished after every command with the values as actually applied.
 *
 * Never logs the broker password, the user, or command payloads (the
 * quiet message is the owner's words). */
#include "ha_mqtt_client.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sdkconfig.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "nvs.h"

#include "display.h"
#include "feed.h"
#include "fw_quiet.h"
#include "fw_settings.h"
#include "games_server.h"
#include "ha_config.h"
#include "memory_probe.h"
#include "settings_store.h"
#include "wall_log.h"
#include "web_update.h"

static const char *TAG = "ha_mqtt";

/* ------------------------------------------------------------ config */

void fw_ha_mqtt_config_load(FwMqttConfig *out) {
    if (!out) return;
    fw_mqtt_config_defaults(out);
    nvs_handle_t h;
    if (nvs_open("fw_mqtt", NVS_READONLY, &h) == ESP_OK) {
        size_t sz = sizeof *out;
        nvs_get_blob(h, "cfg", out, &sz);   /* shorter old blob: rest stays default */
        nvs_close(h);
    }
    fw_mqtt_config_sanitize(out);
    if (!out->prefix[0]) snprintf(out->prefix, sizeof out->prefix, "homeassistant");
    if (!out->name[0]) snprintf(out->name, sizeof out->name, "FlightWall");
    if (!out->port) out->port = 1883;
}

bool fw_ha_mqtt_config_save(const FwMqttConfig *cfg) {
    if (!cfg || fw_mqtt_config_why(cfg)) return false;
    nvs_handle_t h;
    if (nvs_open("fw_mqtt", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, "cfg", cfg, sizeof *cfg);
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        nvs_erase_key(h, "cfg");
        nvs_commit(h);
        err = nvs_set_blob(h, "cfg", cfg, sizeof *cfg);
    }
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

bool fw_ha_mqtt_config_erase(void) {
    nvs_handle_t h;
    if (nvs_open("fw_mqtt", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_erase_key(h, "cfg");
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

/* ------------------------------------------------------------ state */

typedef struct {
    char key[24];
    char val[80];               /* quiet_text is at most 63 */
} Command;

static QueueHandle_t s_cmdq;
static volatile bool s_connected;
static volatile bool s_dead;            /* disconnected: task destroys the client */
static volatile bool s_rediscover;      /* HA birth message, or just connected */
static volatile bool s_config_dirty = true;
static esp_mqtt_client_handle_t s_client;
static FwMqttConfig s_cfg;              /* the running configuration */
static char s_node[24] = "flightwall_000000";
static char s_uri[96];
static char s_avail_topic[72];
static char s_detail[64] = "desligado";
static unsigned s_failures;
static uint32_t s_next_try_ms;
static uint32_t s_last_publish_ms;
static uint32_t s_last_state_hash;
static volatile uint32_t s_connected_since_ms;
static uint32_t s_rediscover_at_ms;
static bool s_board_cache[FW_MQTT_BOARD_COUNT];
static uint32_t s_board_cache_ms;
static bool s_auto_update_cache;
static uint32_t s_auto_update_serial = UINT32_MAX;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void set_detail(const char *d) { snprintf(s_detail, sizeof s_detail, "%s", d); }

void fw_ha_mqtt_config_changed(void) { s_config_dirty = true; }

void fw_ha_mqtt_status(FwHaMqttStatus *out) {
    FwMqttConfig cfg;
    fw_ha_mqtt_config_load(&cfg);
    memset(out, 0, sizeof *out);
    out->enabled = cfg.enabled;
    out->configured = fw_mqtt_config_usable(&cfg);
    out->connected = s_connected;
    snprintf(out->node, sizeof out->node, "%s", s_node);
    snprintf(out->detail, sizeof out->detail, "%s",
             !cfg.enabled ? "desligado"
             : !out->configured ? "sem broker configurado"
             : s_connected ? "ligado ao broker" : s_detail);
    memset(&cfg, 0, sizeof cfg);
}

/* ------------------------------------------------------------ applying commands */

static void now_iso(char *out, size_t cap) {
    time_t t = time(NULL);
    struct tm tm;
    if (t < 1700000000) { snprintf(out, cap, "%s", ""); return; }
    gmtime_r(&t, &tm);
    strftime(out, cap, "%Y-%m-%dT%H:%M:%SZ", &tm);
}

/* The dashboard's settings path (dashboard_api.c settings_put), minus
 * HTTP: validate and merge, save at the current revision (one retry if
 * the dashboard saved meanwhile), tell the feed. */
static bool apply_settings_edit(const char *edit) {
    for (int attempt = 0; attempt < 2; attempt++) {
        uint32_t rev = 0;
        char *cur = fw_store_settings(&rev);
        char iso[24];
        char *next = NULL;
        FwSettingsError err;
        now_iso(iso, sizeof iso);
        int rc = fw_settings_apply(cur ? cur : fw_settings_default(), edit, iso, &next, &err);
        free(cur);
        if (rc != FW_SETTINGS_OK) {
            if (rc == FW_SETTINGS_INVALID)
                fw_state("{\"event\":\"mqtt_command_refused\",\"field\":\"%s\"}", err.field);
            else
                fw_state("{\"event\":\"mqtt_command_refused\",\"rc\":%d}", rc);
            return false;
        }
        esp_err_t e = fw_store_save(next, &rev);
        free(next);
        if (e == ESP_OK) {
            fw_feed_settings_changed();
            return true;
        }
        if (e != ESP_ERR_INVALID_STATE) return false;   /* stale revision: retry once */
    }
    return false;
}

static bool apply_board(int board, bool on) {
    fw_ha_config_t *cfg = malloc(sizeof *cfg);
    if (!cfg) return false;
    fw_ha_config_load(cfg);
    switch (board) {
    case 0: cfg->en_energy = on; break;
    case 1: cfg->en_weather = on; break;    /* Jardim */
    case 2: cfg->en_machines = on; break;
    default: cfg->en_youtube = on; break;
    }
    bool ok = fw_ha_config_save(cfg);
    memset(cfg, 0, sizeof *cfg);
    free(cfg);
    if (ok) {
        s_board_cache[board] = on;
        s_board_cache_ms = now_ms();
    }
    return ok;
}

static void apply_command(const Command *cmd) {
    FwFeedDisplay d;
    bool loaded = fw_feed_display_copy(&d) != 0;
    bool quiet[FW_MQTT_QUIET_COUNT];
    for (int i = 0; i < FW_MQTT_QUIET_COUNT; i++)
        quiet[i] = loaded ? d.quiet.on[i] : (i == FW_QUIET_HA || i == FW_QUIET_YOUTUBE);
    char edit[320];
    int board = -1;
    bool on = false;
    int kind = fw_mqtt_command(cmd->key, cmd->val, quiet, edit, sizeof edit, &board, &on);
    bool ok = false;
    if (kind == FW_MQTT_CMD_SETTINGS) ok = apply_settings_edit(edit);
    else if (kind == FW_MQTT_CMD_BOARD) ok = apply_board(board, on);
    if (kind != FW_MQTT_CMD_NONE)
        fw_state("{\"event\":\"mqtt_command\",\"key\":\"%s\",\"applied\":%s}",
                 cmd->key, ok ? "true" : "false");
}

/* ------------------------------------------------------------ state document */

static bool auto_update_now(void) {
    uint32_t serial = fw_store_serial();
    if (serial == s_auto_update_serial) return s_auto_update_cache;
    s_auto_update_serial = serial;
    s_auto_update_cache = false;    /* absent = off, as web_update reads it */
    uint32_t rev;
    char *doc = fw_store_settings(&rev);
    if (doc) {
        cJSON *root = cJSON_Parse(doc);
        cJSON *owned = root ? cJSON_GetObjectItemCaseSensitive(root, "owned_config") : NULL;
        s_auto_update_cache =
            cJSON_IsTrue(owned ? cJSON_GetObjectItemCaseSensitive(owned, "auto_update") : NULL);
        cJSON_Delete(root);
        free(doc);
    }
    return s_auto_update_cache;
}

static void boards_now(bool board[FW_MQTT_BOARD_COUNT]) {
    uint32_t now = now_ms();
    if (now - s_board_cache_ms < 20000 && s_board_cache_ms) {
        memcpy(board, s_board_cache, sizeof s_board_cache);
        return;
    }
    fw_ha_config_t *cfg = malloc(sizeof *cfg);
    if (cfg) {
        fw_ha_config_load(cfg);
        s_board_cache[0] = cfg->en_energy;
        s_board_cache[1] = cfg->en_weather;
        s_board_cache[2] = cfg->en_machines;
        s_board_cache[3] = cfg->en_youtube;
        memset(cfg, 0, sizeof *cfg);
        free(cfg);
        s_board_cache_ms = now ? now : 1;
    }
    memcpy(board, s_board_cache, sizeof s_board_cache);
}

static void collect_state(FwMqttState *s) {
    FwFeedDisplay d;
    memset(s, 0, sizeof *s);
    /* Before the feed loads the settings (serial 0) the copy is zeroes:
     * report the defaults, not a wall that looks switched off. */
    bool loaded = fw_feed_display_copy(&d) != 0;
    s->display_on = loaded ? d.display_enabled : true;
    s->brightness = d.brightness_percent
                        ? d.brightness_percent
                        : (CONFIG_FW_DISPLAY_BRIGHTNESS * 100 + 127) / 255;
    if (s->brightness < 1) s->brightness = 1;
    if (s->brightness > 100) s->brightness = 100;
    s->dwell_s = (int)(d.dwell_ms / 1000);
    if (!fw_mqtt_dwell_ok(s->dwell_s)) s->dwell_s = 3;
    for (int i = 0; i < FW_MQTT_QUIET_COUNT; i++)
        s->quiet[i] = loaded ? d.quiet.on[i] : (i == FW_QUIET_HA || i == FW_QUIET_YOUTUBE);
    snprintf(s->quiet_text, sizeof s->quiet_text, "%s", d.quiet.text);
    boards_now(s->board);
    s->auto_update = auto_update_now();
    fw_display_screen_label(s->screen, sizeof s->screen);

    FwFlight f;
    int count = 0, overflow = 0;
    bool tracked = false;
    s->nearest_alt_m = -1;
    s->nearest_speed_kmh = -1;
    if (fw_feed_flight(0, &f, &count, &tracked, &overflow)) {
        /* The first flight of the feed answer: the nearest the wall
         * knows (the radius answer is nearest-first). */
        snprintf(s->nearest_flight, sizeof s->nearest_flight, "%s", f.cs[0] ? f.cs : f.fn);
        const char *o = f.orig_iata[0] ? f.orig_iata : f.orig_icao;
        const char *dst = f.dest_iata[0] ? f.dest_iata : f.dest_icao;
        if (o[0] && dst[0]) snprintf(s->nearest_route, sizeof s->nearest_route, "%s-%s", o, dst);
        snprintf(s->nearest_airline, sizeof s->nearest_airline, "%s",
                 f.al_short[0] ? f.al_short : f.al_name);
        if (f.alt_b == f.alt_b) s->nearest_alt_m = (int)(f.alt_b + 0.5);
        if (f.vel == f.vel) s->nearest_speed_kmh = (int)(f.vel * 3.6 + 0.5);
    }
    s->flights = count + overflow;

    fw_games_status(s->game, sizeof s->game, s->game_score, sizeof s->game_score);
    const esp_app_desc_t *desc = esp_ota_get_app_description();
    snprintf(s->firmware, sizeof s->firmware, "%s", desc && desc->version[0] ? desc->version : "dev");
    s->uptime_min = (uint32_t)(esp_timer_get_time() / 60000000LL);
    wifi_ap_record_t ap;
    s->wifi_rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
    s->free_heap_kib = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024;
    FwWebUpdateStatus u;
    fw_web_update_status(&u);
    s->update_available = u.newer;
    snprintf(s->update_version, sizeof s->update_version, "%s", u.available);
}

static uint32_t hash32(const char *s) {
    uint32_t h = 2166136261u;
    while (*s) { h ^= (unsigned char)*s++; h *= 16777619u; }
    return h;
}

static void publish_state(bool force) {
    if (!s_client || !s_connected) return;
    FwMqttState st;
    char json[1024], topic[64];
    collect_state(&st);
    /* Hash a copy with the jittery diagnostics zeroed (ha_mqtt.h):
     * RSSI/heap alone must not republish every 2 s. */
    FwMqttState hashed = st;
    fw_mqtt_state_for_hash(&hashed);
    if (fw_mqtt_state_json(&hashed, json, sizeof json) < 0) return;
    uint32_t h = hash32(json);
    int n = fw_mqtt_state_json(&st, json, sizeof json);
    if (n < 0) return;
    uint32_t now = now_ms();
    if (!force && now - s_last_publish_ms < 2000) return;   /* screen/game churn */
    if (!force && h == s_last_state_hash && now - s_last_publish_ms < 60000) return;
    if (fw_mqtt_state_topic(topic, sizeof topic, s_node) < 0) return;
    if (esp_mqtt_client_publish(s_client, topic, json, n, 0, 1)  /* QoS 0 retained: no outbox heap */ >= 0) {
        s_last_state_hash = h;
        s_last_publish_ms = now;
    }
}

/* False when deferred/failed: caller reschedules instead of bursting. */
static bool publish_discovery(void) {
    /* Heap guard: do not start the 26-config burst without room. */
    if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) < 4096 ||
        heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < 8192) {
        fw_state("{\"event\":\"mqtt_discovery_deferred\",\"free\":%u,\"largest\":%u}",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        return false;
    }
    char topic[160], payload[1024], url[48];
    const esp_app_desc_t *desc = esp_ota_get_app_description();
    if (!fw_dashboard_url(url, sizeof url)) url[0] = '\0';
    for (size_t i = 0; i < FW_MQTT_ENTITY_COUNT; i++) {
        const FwMqttEntity *e = &FW_MQTT_ENTITIES[i];
        int n = fw_mqtt_discovery(e, s_node, s_cfg.name,
                                  desc ? desc->version : "", url, payload, sizeof payload);
        if (n < 0 || fw_mqtt_discovery_topic(topic, sizeof topic, s_cfg.prefix, e, s_node) < 0)
            continue;
        /* QoS 0 retained: no per-message outbox copy held in heap. */
        if (esp_mqtt_client_publish(s_client, topic, payload, n, 0, 1) < 0) {
            fw_state("{\"event\":\"mqtt_discovery_failed\",\"at\":%u}", (unsigned)i);
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(20));  /* pace the burst for the broker/HA */
    }
    char cmd[80];
    snprintf(cmd, sizeof cmd, "flightwall/%s/set/+", s_node);
    esp_mqtt_client_subscribe(s_client, cmd, 1);
    esp_mqtt_client_subscribe(s_client, "homeassistant/status", 0);
    if (esp_mqtt_client_publish(s_client, s_avail_topic, "online", 6, 0, 1) < 0)
        return false;
    fw_state("{\"event\":\"mqtt_discovery\",\"entities\":%u}", (unsigned)FW_MQTT_ENTITY_COUNT);
    return true;
}

/* ------------------------------------------------------------ client lifecycle */

static void mqtt_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg; (void)base;
    esp_mqtt_event_handle_t e = data;
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
        s_connected = true;
        s_connected_since_ms = now_ms() ? now_ms() : 1;
        /* s_failures resets only once stable (mqtt_task): a connection
         * that dies during discovery must grow the backoff. */
        s_rediscover = true;
        s_rediscover_at_ms = 0;
        set_detail("ligado ao broker");
        fw_state("{\"event\":\"mqtt_connected\",\"node\":\"%s\"}", s_node);
        fw_mem_report("mqtt_connected", NULL);
        break;
    case MQTT_EVENT_DISCONNECTED:
        if (s_connected) fw_state("{\"event\":\"mqtt_disconnected\"}");
        s_connected = false;
        s_connected_since_ms = 0;
        s_dead = true;      /* the task destroys it and backs off */
        break;
    case MQTT_EVENT_DATA: {
        if (!e->topic || e->topic_len <= 0) break;
        char topic[96];
        int tl = e->topic_len < (int)sizeof topic - 1 ? e->topic_len : (int)sizeof topic - 1;
        memcpy(topic, e->topic, tl);
        topic[tl] = '\0';
        if (!strcmp(topic, "homeassistant/status")) {
            if (e->data_len == 6 && !memcmp(e->data, "online", 6)) s_rediscover = true;
            break;
        }
        const char *set = strstr(topic, "/set/");
        if (!set || e->data_len < 0 || e->data_len >= 80 ||
            e->data_len != e->total_data_len) break;
        Command cmd;
        snprintf(cmd.key, sizeof cmd.key, "%s", set + 5);
        memcpy(cmd.val, e->data, e->data_len);
        cmd.val[e->data_len] = '\0';
        if (s_cmdq) xQueueSend(s_cmdq, &cmd, 0);    /* full: dropped, state stays true */
        break;
    }
    case MQTT_EVENT_ERROR:
        if (e->error_handle && e->error_handle->error_type == MQTT_ERROR_TYPE_CONNECTION_REFUSED)
            set_detail("broker recusou a ligação (utilizador/password?)");
        else
            set_detail("broker inacessível");
        break;
    default:
        break;
    }
}

static void client_teardown(bool say_offline) {
    if (!s_client) return;
    if (say_offline && s_connected) {
        esp_mqtt_client_publish(s_client, s_avail_topic, "offline", 7, 0, 1);
        vTaskDelay(pdMS_TO_TICKS(250)); /* let it leave before DISCONNECT */
    }
    esp_mqtt_client_stop(s_client);
    esp_mqtt_client_destroy(s_client);
    s_client = NULL;
    s_connected = false;
    s_connected_since_ms = 0;
    s_dead = false;
}

static bool client_start(void) {
    /* Do not squeeze the wall: without room for the client, wait. */
    if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < 24576) {
        set_detail("pouca memória livre; a aguardar");
        return false;
    }
    snprintf(s_uri, sizeof s_uri, "mqtt://%s:%u", s_cfg.host, (unsigned)s_cfg.port);
    fw_mqtt_availability_topic(s_avail_topic, sizeof s_avail_topic, s_node);
    esp_mqtt_client_config_t cfg = {
        .uri = s_uri,
        .client_id = s_node,
        .username = s_cfg.user[0] ? s_cfg.user : NULL,
        .password = s_cfg.pass[0] ? s_cfg.pass : NULL,
        .lwt_topic = s_avail_topic,
        .lwt_msg = "offline",
        .lwt_qos = 1,
        .lwt_retain = 1,
        .keepalive = 60,
        .disable_auto_reconnect = true,     /* our backoff, below */
        .buffer_size = 512,
        .out_buffer_size = 1024,
        .task_stack = 4096,
        .network_timeout_ms = 10000,
    };
    s_client = esp_mqtt_client_init(&cfg);
    if (!s_client) {
        set_detail("sem memória para o cliente MQTT");
        return false;
    }
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event, NULL);
    if (esp_mqtt_client_start(s_client) != ESP_OK) {
        client_teardown(false);
        set_detail("não foi possível iniciar o cliente MQTT");
        return false;
    }
    set_detail("a ligar ao broker…");
    return true;
}

static void mqtt_task(void *arg) {
    (void)arg;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(s_node, sizeof s_node, "flightwall_%02x%02x%02x", mac[3], mac[4], mac[5]);
    fw_mqtt_availability_topic(s_avail_topic, sizeof s_avail_topic, s_node);

    for (;;) {
        Command cmd;
        bool commanded = false;
        while (s_cmdq && xQueueReceive(s_cmdq, &cmd, 0) == pdTRUE) {
            apply_command(&cmd);
            commanded = true;
        }
        if (commanded) publish_state(true);

        if (s_config_dirty) {
            s_config_dirty = false;
            client_teardown(true);
            fw_ha_mqtt_config_load(&s_cfg);
            s_failures = 0;
            s_next_try_ms = 0;
            s_last_state_hash = 0;
            if (!s_cfg.enabled) set_detail("desligado");
            else if (!fw_mqtt_config_usable(&s_cfg)) set_detail("sem broker configurado");
            fw_state("{\"event\":\"mqtt_config\",\"enabled\":%s,\"usable\":%s}",
                     s_cfg.enabled ? "true" : "false",
                     fw_mqtt_config_usable(&s_cfg) ? "true" : "false");
        }

        if (s_dead && s_client) {
            client_teardown(false);
            uint32_t wait = fw_mqtt_backoff_ms(s_failures++);
            s_next_try_ms = now_ms() + wait;
            if (!strstr(s_detail, "recusou")) set_detail("broker inacessível");
            fw_state("{\"event\":\"mqtt_retry\",\"in_ms\":%u,\"failures\":%u}",
                     (unsigned)wait, s_failures);
        }

        if (fw_mqtt_config_usable(&s_cfg) && !s_client &&
            (int32_t)(now_ms() - s_next_try_ms) >= 0) {
            if (!client_start()) s_next_try_ms = now_ms() + fw_mqtt_backoff_ms(s_failures++);
        }

        if (s_connected && s_failures &&
            fw_mqtt_connection_stable(s_connected_since_ms, now_ms()))
            s_failures = 0;     /* earned: stayed up a full minute */

        if (s_connected && s_rediscover &&
            (int32_t)(now_ms() - s_rediscover_at_ms) >= 0) {
            if (publish_discovery()) {
                s_rediscover = false;
                s_rediscover_at_ms = 0;
                publish_state(true);
            } else {
                /* Heap guard or a failed publish: retry discovery in
                 * 30 s on the same connection, never burst-loop. */
                s_rediscover_at_ms = now_ms() + 30000;
            }
        } else if (s_connected && !s_rediscover) {
            publish_state(false);   /* on change, at least every minute */
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void fw_ha_mqtt_start(void) {
    s_cmdq = xQueueCreate(4, sizeof(Command));
    if (!s_cmdq) {
        ESP_LOGE(TAG, "no memory for the MQTT command queue");
        return;
    }
    if (xTaskCreate(mqtt_task, "ha_mqtt", 5120, NULL, 2, NULL) != pdPASS)
        ESP_LOGE(TAG, "MQTT task did not start");
}
