#pragma once
/* The wall as a Home Assistant device (HA.md "The wall in Home Assistant"):
 * MQTT discovery, so the FlightWall shows up in HA with controls for the
 * monitor (brightness, dwell, the quiet-sky checkboxes and message,
 * auto-update, which HA boards show) and sensors (screen/board now,
 * nearest flight, game and score, firmware, uptime, Wi-Fi, update
 * pending). The boards' contents (entities and labels) stay on the
 * wall's own dashboard, never in HA.
 *
 * This header is the portable half: configuration shape and validation,
 * the entity table, discovery payloads, command -> settings edit, the
 * state document and the reconnect backoff. No ESP-IDF, no allocation;
 * host-tested in tests/test_ha_mqtt.c. main/ha_mqtt.c is the board half
 * (NVS, esp-mqtt, applying commands through the same settings path the
 * dashboard uses).
 *
 * Topics (node = "flightwall_<mac suffix>", e.g. flightwall_a1b2c3):
 *   <prefix>/<component>/<node>/<key>/config   discovery, retained
 *   flightwall/<node>/state                    one JSON document, retained
 *   flightwall/<node>/set/<key>                commands from HA
 *   flightwall/<node>/availability             online/offline (LWT), retained
 * Every entity reads its value out of the state document with a
 * value_template, so one publish updates the whole device and a command
 * is answered by republishing the values as actually applied. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------ config */

/* Stored as one NVS blob (namespace "fw_mqtt", key "cfg"). New fields go
 * at the end: the loader lays a shorter old blob over the defaults, as
 * fw_ha_config_load does. Off until the owner fills the broker in on the
 * dashboard (signed in); no broker, user or password is compiled in. */
typedef struct {
    bool enabled;
    char host[64];              /* broker host name or address, no scheme */
    uint16_t port;              /* 1883 unless changed */
    char user[48];              /* "" = anonymous */
    char pass[64];              /* write-only on the dashboard, as the HA token */
    char prefix[32];            /* discovery prefix, "homeassistant" */
    char name[32];              /* device name in HA, "FlightWall" */
} FwMqttConfig;

static inline void fw_mqtt_config_defaults(FwMqttConfig *c) {
    memset(c, 0, sizeof *c);
    c->enabled = false;
    c->port = 1883;
    snprintf(c->prefix, sizeof c->prefix, "homeassistant");
    snprintf(c->name, sizeof c->name, "FlightWall");
}

/* Force every string NUL-terminated and enabled to 0/1: a corrupt or
 * layout-shifted blob must never make a later strlen walk out. */
static inline void fw_mqtt_config_sanitize(FwMqttConfig *c) {
    if (!c) return;
    c->enabled = !!c->enabled;
    c->host[sizeof c->host - 1] = '\0';
    c->user[sizeof c->user - 1] = '\0';
    c->pass[sizeof c->pass - 1] = '\0';
    c->prefix[sizeof c->prefix - 1] = '\0';
    c->name[sizeof c->name - 1] = '\0';
}

static inline bool fw_mqtt_host_ok(const char *h) {
    size_t n = strlen(h);
    if (!n || n >= 64) return false;
    if (h[0] == '.' || h[0] == '-' || h[n - 1] == '.' || h[n - 1] == '-') return false;
    for (size_t i = 0; i < n; i++) {
        char ch = h[i];
        bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '.' || ch == '-' || ch == '_';
        if (!ok) return false;
        if (ch == '.' && h[i + 1] == '.') return false;
    }
    return true;
}

/* A discovery prefix is one or more topic levels: no wildcards, no
 * leading/trailing slash, nothing HA would refuse. */
static inline bool fw_mqtt_prefix_ok(const char *p) {
    size_t n = strlen(p);
    if (!n || n >= 32 || p[0] == '/' || p[n - 1] == '/') return false;
    for (size_t i = 0; i < n; i++) {
        char ch = p[i];
        bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '/';
        if (!ok) return false;
        if (ch == '/' && p[i + 1] == '/') return false;
    }
    return true;
}

/* Why a configuration cannot be saved/used, or NULL when it can. A
 * disabled configuration may be incomplete (the owner is still typing);
 * enabling it needs a broker. */
static inline const char *fw_mqtt_config_why(const FwMqttConfig *c) {
    if (c->host[0] && !fw_mqtt_host_ok(c->host)) return "broker host is not a host name or address";
    if (!c->port) return "broker port must be 1-65535";
    if (!fw_mqtt_prefix_ok(c->prefix)) return "discovery prefix is not a topic prefix";
    if (c->pass[0] && !c->user[0]) return "a broker password needs a user";
    if (c->enabled && !c->host[0]) return "a broker host is needed to switch MQTT on";
    return NULL;
}

static inline bool fw_mqtt_config_usable(const FwMqttConfig *c) {
    return c->enabled && !fw_mqtt_config_why(c);
}

/* Reconnect delay after `failures` failed connections in a row:
 * 5 s doubling to a 5 min ceiling, so a broker that is down (or a wrong
 * password) costs the wall almost nothing and never spins. */
static inline uint32_t fw_mqtt_backoff_ms(unsigned failures) {
    uint32_t ms = 5000;
    while (failures-- > 0 && ms < 300000) ms *= 2;
    return ms > 300000 ? 300000 : ms;
}

/* A connection only earns a backoff reset after staying up this long.
 * Resetting on CONNECTED made a connect-then-die loop (discovery burst
 * exhausting the heap) retry at the 5 s floor forever. Wrap-safe. */
#define FW_MQTT_STABLE_MS 60000u
static inline bool fw_mqtt_connection_stable(uint32_t connected_since_ms, uint32_t now_ms) {
    return connected_since_ms != 0 &&
           (uint32_t)(now_ms - connected_since_ms) >= FW_MQTT_STABLE_MS;
}

/* ------------------------------------------------------------ JSON out */

/* Appends `s` JSON-escaped (without quotes) at *at; false when it does
 * not fit (nothing is written past cap, the result stays terminated). */
static inline bool fw_mqtt_json_escape(char *out, size_t cap, size_t *at, const char *s) {
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        char tmp[8];
        const char *rep = NULL;
        switch (*p) {
        case '"': rep = "\\\""; break;
        case '\\': rep = "\\\\"; break;
        case '\n': rep = "\\n"; break;
        case '\r': rep = "\\r"; break;
        case '\t': rep = "\\t"; break;
        default:
            if (*p < 0x20) { snprintf(tmp, sizeof tmp, "\\u%04x", *p); rep = tmp; }
            break;
        }
        size_t n = rep ? strlen(rep) : 1;
        if (*at + n >= cap) { if (cap) out[cap - 1] = '\0'; return false; }
        if (rep) memcpy(out + *at, rep, n); else out[*at] = (char)*p;
        *at += n;
        out[*at] = '\0';
    }
    return true;
}

static inline bool fw_mqtt_puts(char *out, size_t cap, size_t *at, const char *s) {
    size_t n = strlen(s);
    if (*at + n >= cap) { if (cap) out[cap - 1] = '\0'; return false; }
    memcpy(out + *at, s, n + 1);
    *at += n;
    return true;
}

static inline bool fw_mqtt_put_escaped(char *out, size_t cap, size_t *at, const char *s) {
    return fw_mqtt_puts(out, cap, at, "\"") && fw_mqtt_json_escape(out, cap, at, s) &&
           fw_mqtt_puts(out, cap, at, "\"");
}

static inline bool fw_mqtt_put_num(char *out, size_t cap, size_t *at, long v) {
    char tmp[24];
    snprintf(tmp, sizeof tmp, "%ld", v);
    return fw_mqtt_puts(out, cap, at, tmp);
}

/* ------------------------------------------------------------ entities */

/* quiet[] order matches fw_quiet.h (FW_QUIET_*); board[] matches
 * ha_client.h (FW_HA_ENERGY/GARDEN/MACHINES/YOUTUBE). Kept as plain
 * arrays so this header needs neither. */
enum { FW_MQTT_QUIET_COUNT = 8, FW_MQTT_BOARD_COUNT = 4 };

typedef struct {
    const char *component;      /* switch, number, select, text, sensor, binary_sensor */
    const char *key;            /* state key, command topic tail, unique_id tail */
    const char *name;           /* shown in HA (pt-PT, as the boards are) */
    const char *icon;           /* mdi:..., or NULL */
    const char *unit;           /* or NULL */
    const char *device_class;   /* or NULL */
    const char *category;       /* "config", "diagnostic", or NULL */
    bool command;               /* HA may set it (flightwall/<node>/set/<key>) */
} FwMqttEntity;

static const FwMqttEntity FW_MQTT_ENTITIES[] = {
    /* The monitor itself */
    {"switch", "display_on", "Ecrã ligado", "mdi:monitor", NULL, NULL, NULL, true},
    {"number", "brightness", "Brilho", "mdi:brightness-6", "%", NULL, NULL, true},
    {"select", "dwell", "Tempo por ecrã", "mdi:timer-outline", NULL, NULL, "config", true},
    /* When the sky is quiet (the dashboard checkboxes) */
    {"switch", "quiet_ha", "Sem voos: Home Assistant", "mdi:home-assistant", NULL, NULL, "config", true},
    {"switch", "quiet_youtube", "Sem voos: YouTube", "mdi:youtube", NULL, NULL, "config", true},
    {"switch", "quiet_matrix", "Sem voos: Matrix", "mdi:matrix", NULL, NULL, "config", true},
    {"switch", "quiet_rickroll", "Sem voos: Rickroll", "mdi:music-note", NULL, NULL, "config", true},
    {"switch", "quiet_clock", "Sem voos: Relógio", "mdi:clock-outline", NULL, NULL, "config", true},
    {"switch", "quiet_weather", "Sem voos: Meteorologia", "mdi:weather-partly-cloudy", NULL, NULL, "config", true},
    {"switch", "quiet_text_on", "Sem voos: Mensagem", "mdi:message-text-outline", NULL, NULL, "config", true},
    {"switch", "quiet_dots", "Sem voos: Pontos", "mdi:dots-grid", NULL, NULL, "config", true},
    {"text", "quiet_text", "Mensagem sem voos", "mdi:message-text", NULL, NULL, "config", true},
    /* Which HA boards may show (their contents stay on the wall dashboard) */
    {"switch", "board_energia", "Quadro Energia", "mdi:flash", NULL, NULL, "config", true},
    {"switch", "board_jardim", "Quadro Jardim", "mdi:flower-outline", NULL, NULL, "config", true},
    {"switch", "board_maquinas", "Quadro Máquinas", "mdi:washing-machine", NULL, NULL, "config", true},
    {"switch", "board_youtube", "Quadro YouTube", "mdi:youtube", NULL, NULL, "config", true},
    {"switch", "auto_update", "Atualizações automáticas", "mdi:update", NULL, NULL, "config", true},
    /* What the wall is doing */
    {"sensor", "screen", "Ecrã atual", "mdi:monitor-eye", NULL, "enum", NULL, false},
    {"sensor", "nearest_flight", "Voo mais próximo", "mdi:airplane", NULL, NULL, NULL, false},
    {"sensor", "flights", "Voos próximos", "mdi:airplane-clock", NULL, NULL, NULL, false},
    {"sensor", "game", "Jogo", "mdi:gamepad-variant-outline", NULL, NULL, NULL, false},
    {"sensor", "game_score", "Pontuação do jogo", "mdi:counter", NULL, NULL, NULL, false},
    /* Diagnostics */
    {"sensor", "firmware", "Firmware", "mdi:chip", NULL, NULL, "diagnostic", false},
    {"sensor", "uptime", "Tempo ligado", "mdi:clock-start", "min", "duration", "diagnostic", false},
    {"sensor", "wifi_rssi", "Sinal Wi-Fi", "mdi:wifi", "dBm", "signal_strength", "diagnostic", false},
    {"sensor", "free_heap", "Memória livre", "mdi:memory", "KiB", NULL, "diagnostic", false},
    {"binary_sensor", "update_available", "Atualização disponível", "mdi:update", NULL, "update", "diagnostic", false},
};
#define FW_MQTT_ENTITY_COUNT (sizeof FW_MQTT_ENTITIES / sizeof FW_MQTT_ENTITIES[0])

/* The quiet switch keys in fw_quiet.h order; quiet_text_on is the Text
 * group (owned_config.quiet_show_text), quiet_text the message itself. */
static const char *const FW_MQTT_QUIET_KEYS[FW_MQTT_QUIET_COUNT] = {
    "quiet_ha", "quiet_youtube", "quiet_matrix", "quiet_clock",
    "quiet_weather", "quiet_text_on", "quiet_dots", "quiet_rickroll",
};
static const char *const FW_MQTT_QUIET_OWNED[FW_MQTT_QUIET_COUNT] = {
    "quiet_ha", "quiet_youtube", "quiet_matrix", "quiet_clock",
    "quiet_weather", "quiet_show_text", "quiet_dots", "quiet_rickroll",
};
static const char *const FW_MQTT_BOARD_KEYS[FW_MQTT_BOARD_COUNT] = {
    "board_energia", "board_jardim", "board_maquinas", "board_youtube",
};

/* Screen sensor values (display.cpp reports one of these). */
#define FW_MQTT_SCREEN_OPTIONS \
    "\"starting\",\"demo\",\"wifi\",\"setup\",\"pair_code\",\"qr\",\"game\"," \
    "\"flights\",\"tracked\",\"sync\",\"configure\",\"energia\",\"jardim\"," \
    "\"maquinas\",\"youtube\",\"matrix\",\"rickroll\",\"clock\",\"weather\",\"text\"," \
    "\"dots\",\"blank\""

/* flight_display_seconds only takes these (fw_settings v_seconds). */
static inline bool fw_mqtt_dwell_ok(int s) {
    return s == 2 || s == 3 || s == 5 || s == 10 || s == 20 || s == 30;
}

/* ------------------------------------------------------------ topics */

/* <prefix>/<component>/<node>/<key>/config */
static inline int fw_mqtt_discovery_topic(char *out, size_t cap, const char *prefix,
                                          const FwMqttEntity *e, const char *node) {
    int n = snprintf(out, cap, "%s/%s/%s/%s/config", prefix, e->component, node, e->key);
    return n < 0 || (size_t)n >= cap ? -1 : n;
}

/* flightwall/<node>/state, .../availability, .../set/<key> */
static inline int fw_mqtt_state_topic(char *out, size_t cap, const char *node) {
    int n = snprintf(out, cap, "flightwall/%s/state", node);
    return n < 0 || (size_t)n >= cap ? -1 : n;
}
static inline int fw_mqtt_availability_topic(char *out, size_t cap, const char *node) {
    int n = snprintf(out, cap, "flightwall/%s/availability", node);
    return n < 0 || (size_t)n >= cap ? -1 : n;
}
static inline int fw_mqtt_command_topic(char *out, size_t cap, const char *node, const char *key) {
    int n = snprintf(out, cap, "flightwall/%s/set/%s", node, key);
    return n < 0 || (size_t)n >= cap ? -1 : n;
}

/* ------------------------------------------------------------ discovery */

/* One entity's discovery payload. node is the stable id
 * ("flightwall_a1b2c3"), name the owner's device name, version the
 * firmware version, url the dashboard address ("" for none).
 * Returns the length, or -1 when it does not fit. */
static inline int fw_mqtt_discovery(const FwMqttEntity *e, const char *node,
                                    const char *name, const char *version,
                                    const char *url, char *out, size_t cap) {
    char state[64], avail[72], cmd[80];
    size_t at = 0;
    bool ok;
    if (fw_mqtt_state_topic(state, sizeof state, node) < 0 ||
        fw_mqtt_availability_topic(avail, sizeof avail, node) < 0 ||
        fw_mqtt_command_topic(cmd, sizeof cmd, node, e->key) < 0)
        return -1;
    if (!cap) return -1;
    out[0] = '\0';
    ok = fw_mqtt_puts(out, cap, &at, "{\"name\":") && fw_mqtt_put_escaped(out, cap, &at, e->name);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"unique_id\":");
    {
        char uid[96];
        snprintf(uid, sizeof uid, "%s_%s", node, e->key);
        ok = ok && fw_mqtt_put_escaped(out, cap, &at, uid);
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"default_entity_id\":");
        snprintf(uid, sizeof uid, "%s.flightwall_%s", e->component, e->key);
        ok = ok && fw_mqtt_put_escaped(out, cap, &at, uid);
    }
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"state_topic\":") && fw_mqtt_put_escaped(out, cap, &at, state);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"availability_topic\":") && fw_mqtt_put_escaped(out, cap, &at, avail);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"payload_available\":\"online\",\"payload_not_available\":\"offline\"");
    /* Value out of the one state document. An empty nearest flight is
     * unknown in HA, not an empty string. */
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"value_template\":\"{{ value_json.");
    ok = ok && fw_mqtt_puts(out, cap, &at, e->key);
    ok = ok && fw_mqtt_puts(out, cap, &at,
                            !strcmp(e->key, "nearest_flight") ? " or none }}\"" : " }}\"");
    if (!strcmp(e->key, "nearest_flight") || !strcmp(e->key, "update_available")) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"json_attributes_topic\":") &&
             fw_mqtt_put_escaped(out, cap, &at, state);
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"json_attributes_template\":\"{{ value_json.");
        ok = ok && fw_mqtt_puts(out, cap, &at,
                                !strcmp(e->key, "nearest_flight") ? "nearest_attrs" : "update_attrs");
        ok = ok && fw_mqtt_puts(out, cap, &at, " | tojson }}\"");
    }
    if (e->command) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"command_topic\":") && fw_mqtt_put_escaped(out, cap, &at, cmd);
    }
    if (!strcmp(e->component, "switch") || !strcmp(e->component, "binary_sensor"))
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"payload_on\":\"ON\",\"payload_off\":\"OFF\"");
    if (!strcmp(e->key, "brightness"))
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"min\":1,\"max\":100,\"step\":1,\"mode\":\"slider\"");
    if (!strcmp(e->key, "dwell"))
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"options\":[\"2\",\"3\",\"5\",\"10\",\"20\",\"30\"]");
    if (!strcmp(e->key, "quiet_text"))
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"min\":0,\"max\":63");
    if (!strcmp(e->key, "screen"))
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"options\":[" FW_MQTT_SCREEN_OPTIONS "]");
    if (e->unit) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"unit_of_measurement\":") &&
             fw_mqtt_put_escaped(out, cap, &at, e->unit);
    }
    if (e->device_class) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"device_class\":") &&
             fw_mqtt_put_escaped(out, cap, &at, e->device_class);
    }
    if (e->category) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"entity_category\":") &&
             fw_mqtt_put_escaped(out, cap, &at, e->category);
    }
    if (e->icon) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"icon\":") && fw_mqtt_put_escaped(out, cap, &at, e->icon);
    }
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"device\":{\"identifiers\":[");
    ok = ok && fw_mqtt_put_escaped(out, cap, &at, node);
    ok = ok && fw_mqtt_puts(out, cap, &at, "],\"name\":") && fw_mqtt_put_escaped(out, cap, &at, name);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"manufacturer\":\"freebirdwall-ha\",\"model\":\"FlightWall mini\"");
    if (version && version[0]) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"sw_version\":") && fw_mqtt_put_escaped(out, cap, &at, version);
    }
    if (url && url[0]) {
        ok = ok && fw_mqtt_puts(out, cap, &at, ",\"configuration_url\":") && fw_mqtt_put_escaped(out, cap, &at, url);
    }
    ok = ok && fw_mqtt_puts(out, cap, &at, "}}");
    return ok ? (int)at : -1;
}

/* ------------------------------------------------------------ state */

typedef struct {
    bool display_on;
    int brightness;             /* 1..100 */
    int dwell_s;                /* one of fw_mqtt_dwell_ok */
    bool quiet[FW_MQTT_QUIET_COUNT];
    char quiet_text[64];        /* "" = the default message shows */
    bool board[FW_MQTT_BOARD_COUNT];
    bool auto_update;
    char screen[24];            /* one of FW_MQTT_SCREEN_OPTIONS */
    char nearest_flight[16];    /* callsign, "" = none nearby */
    char nearest_route[24];     /* "LIS-OPO", "" unknown */
    char nearest_airline[24];
    int nearest_alt_m;          /* -1 unknown */
    int nearest_speed_kmh;      /* -1 unknown */
    int flights;                /* flights in the latest feed answer */
    char game[16];              /* "none" when no game is on */
    char game_score[24];        /* "3-5", "120", "" when no game */
    char firmware[33];
    uint32_t uptime_min;
    int wifi_rssi;              /* dBm, 0 when not associated */
    uint32_t free_heap_kib;
    bool update_available;
    char update_version[33];    /* "" before a check found one */
} FwMqttState;

/* The diagnostics jitter on their own (RSSI and free heap move between
 * almost every pair of checks, uptime every minute): they must not count
 * as a state change, or the retained QoS 1 document republishes every
 * couple of seconds forever, churning heap allocations in the MQTT
 * outbox on a wall with no PSRAM. Zero them in a copy and hash that;
 * the published document still carries the real values, refreshed by
 * the next real change or the once-a-minute heartbeat. */
static inline void fw_mqtt_state_for_hash(FwMqttState *s) {
    s->uptime_min = 0;
    s->wifi_rssi = 0;
    s->free_heap_kib = 0;
}

static inline bool fw_mqtt_put_onoff(char *out, size_t cap, size_t *at, const char *key, bool on, bool first) {
    return fw_mqtt_puts(out, cap, at, first ? "\"" : ",\"") && fw_mqtt_puts(out, cap, at, key) &&
           fw_mqtt_puts(out, cap, at, on ? "\":\"ON\"" : "\":\"OFF\"");
}

/* The one retained state document every entity reads. Switches are
 * "ON"/"OFF" strings (their payload_on/off), the rest plain JSON.
 * Returns the length, or -1 when it does not fit. */
static inline int fw_mqtt_state_json(const FwMqttState *s, char *out, size_t cap) {
    size_t at = 0;
    bool ok;
    if (!cap) return -1;
    out[0] = '\0';
    ok = fw_mqtt_puts(out, cap, &at, "{");
    ok = ok && fw_mqtt_put_onoff(out, cap, &at, "display_on", s->display_on, true);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"brightness\":") && fw_mqtt_put_num(out, cap, &at, s->brightness);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"dwell\":\"") && fw_mqtt_put_num(out, cap, &at, s->dwell_s) &&
         fw_mqtt_puts(out, cap, &at, "\"");
    for (int i = 0; i < FW_MQTT_QUIET_COUNT; i++)
        ok = ok && fw_mqtt_put_onoff(out, cap, &at, FW_MQTT_QUIET_KEYS[i], s->quiet[i], false);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"quiet_text\":") && fw_mqtt_put_escaped(out, cap, &at, s->quiet_text);
    for (int i = 0; i < FW_MQTT_BOARD_COUNT; i++)
        ok = ok && fw_mqtt_put_onoff(out, cap, &at, FW_MQTT_BOARD_KEYS[i], s->board[i], false);
    ok = ok && fw_mqtt_put_onoff(out, cap, &at, "auto_update", s->auto_update, false);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"screen\":") && fw_mqtt_put_escaped(out, cap, &at, s->screen);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"nearest_flight\":") &&
         fw_mqtt_put_escaped(out, cap, &at, s->nearest_flight);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"nearest_attrs\":{\"route\":") &&
         fw_mqtt_put_escaped(out, cap, &at, s->nearest_route);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"airline\":") && fw_mqtt_put_escaped(out, cap, &at, s->nearest_airline);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"altitude_m\":");
    ok = ok && (s->nearest_alt_m >= 0 ? fw_mqtt_put_num(out, cap, &at, s->nearest_alt_m)
                                      : fw_mqtt_puts(out, cap, &at, "null"));
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"speed_kmh\":");
    ok = ok && (s->nearest_speed_kmh >= 0 ? fw_mqtt_put_num(out, cap, &at, s->nearest_speed_kmh)
                                          : fw_mqtt_puts(out, cap, &at, "null"));
    ok = ok && fw_mqtt_puts(out, cap, &at, "},\"flights\":") && fw_mqtt_put_num(out, cap, &at, s->flights);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"game\":") && fw_mqtt_put_escaped(out, cap, &at, s->game);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"game_score\":") && fw_mqtt_put_escaped(out, cap, &at, s->game_score);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"firmware\":") && fw_mqtt_put_escaped(out, cap, &at, s->firmware);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"uptime\":") && fw_mqtt_put_num(out, cap, &at, (long)s->uptime_min);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"wifi_rssi\":") && fw_mqtt_put_num(out, cap, &at, s->wifi_rssi);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"free_heap\":") && fw_mqtt_put_num(out, cap, &at, (long)s->free_heap_kib);
    ok = ok && fw_mqtt_put_onoff(out, cap, &at, "update_available", s->update_available, false);
    ok = ok && fw_mqtt_puts(out, cap, &at, ",\"update_attrs\":{\"available\":") &&
         fw_mqtt_put_escaped(out, cap, &at, s->update_version);
    ok = ok && fw_mqtt_puts(out, cap, &at, "}}");
    return ok ? (int)at : -1;
}

/* ------------------------------------------------------------ commands */

enum {
    FW_MQTT_CMD_NONE = 0,       /* not a command we take: ignore it */
    FW_MQTT_CMD_SETTINGS = 1,   /* edit holds a fw_settings_apply edit */
    FW_MQTT_CMD_BOARD = 2,      /* board/board_on: an HA board switch */
};

static inline bool fw_mqtt_parse_onoff(const char *p, bool *on) {
    if (!strcmp(p, "ON")) { *on = true; return true; }
    if (!strcmp(p, "OFF")) { *on = false; return true; }
    return false;
}

/* A command from HA (key = topic tail, payload NUL-terminated, at most
 * 63 bytes for the text). quiet_now is the effective quiet set, needed
 * because the first quiet_* key ever stored ends the migration default
 * (HA + YouTube): a quiet command therefore writes all eight keys, so
 * toggling one group never silently switches the others off.
 * Anything invalid is FW_MQTT_CMD_NONE and changes nothing; the state
 * republish after a command always shows the values as applied. */
static inline int fw_mqtt_command(const char *key, const char *payload,
                                  const bool quiet_now[FW_MQTT_QUIET_COUNT],
                                  char *edit, size_t edit_cap, int *board, bool *board_on) {
    bool on;
    size_t at = 0;
    if (!key || !payload || !edit || edit_cap < 32) return FW_MQTT_CMD_NONE;
    edit[0] = '\0';

    for (int i = 0; i < FW_MQTT_BOARD_COUNT; i++) {
        if (!strcmp(key, FW_MQTT_BOARD_KEYS[i])) {
            if (!fw_mqtt_parse_onoff(payload, &on)) return FW_MQTT_CMD_NONE;
            if (board) *board = i;
            if (board_on) *board_on = on;
            return FW_MQTT_CMD_BOARD;
        }
    }
    for (int i = 0; i < FW_MQTT_QUIET_COUNT; i++) {
        if (!strcmp(key, FW_MQTT_QUIET_KEYS[i])) {
            if (!fw_mqtt_parse_onoff(payload, &on)) return FW_MQTT_CMD_NONE;
            if (!fw_mqtt_puts(edit, edit_cap, &at, "{\"owned_config\":{")) return FW_MQTT_CMD_NONE;
            for (int k = 0; k < FW_MQTT_QUIET_COUNT; k++) {
                bool v = k == i ? on : quiet_now[k];
                if (!fw_mqtt_puts(edit, edit_cap, &at, k ? ",\"" : "\"") ||
                    !fw_mqtt_puts(edit, edit_cap, &at, FW_MQTT_QUIET_OWNED[k]) ||
                    !fw_mqtt_puts(edit, edit_cap, &at, v ? "\":true" : "\":false"))
                    return FW_MQTT_CMD_NONE;
            }
            return fw_mqtt_puts(edit, edit_cap, &at, "}}") ? FW_MQTT_CMD_SETTINGS : FW_MQTT_CMD_NONE;
        }
    }
    if (!strcmp(key, "display_on")) {
        if (!fw_mqtt_parse_onoff(payload, &on)) return FW_MQTT_CMD_NONE;
        snprintf(edit, edit_cap, "{\"display_config\":{\"display_enabled\":%s}}", on ? "true" : "false");
        return FW_MQTT_CMD_SETTINGS;
    }
    if (!strcmp(key, "auto_update")) {
        if (!fw_mqtt_parse_onoff(payload, &on)) return FW_MQTT_CMD_NONE;
        snprintf(edit, edit_cap, "{\"owned_config\":{\"auto_update\":%s}}", on ? "true" : "false");
        return FW_MQTT_CMD_SETTINGS;
    }
    if (!strcmp(key, "brightness")) {
        char *end;
        long v = strtol(payload, &end, 10);
        if (end == payload || *end || v < 1 || v > 100) return FW_MQTT_CMD_NONE;
        snprintf(edit, edit_cap, "{\"display_config\":{\"brightness_percent\":%ld}}", v);
        return FW_MQTT_CMD_SETTINGS;
    }
    if (!strcmp(key, "dwell")) {
        char *end;
        long v = strtol(payload, &end, 10);
        if (end == payload || *end || !fw_mqtt_dwell_ok((int)v)) return FW_MQTT_CMD_NONE;
        snprintf(edit, edit_cap, "{\"display_config\":{\"flight_display_seconds\":%ld}}", v);
        return FW_MQTT_CMD_SETTINGS;
    }
    if (!strcmp(key, "quiet_text")) {
        if (strlen(payload) > 63) return FW_MQTT_CMD_NONE;
        if (!fw_mqtt_puts(edit, edit_cap, &at, "{\"owned_config\":{\"quiet_text\":") ||
            !fw_mqtt_put_escaped(edit, edit_cap, &at, payload) ||
            !fw_mqtt_puts(edit, edit_cap, &at, "}}"))
            return FW_MQTT_CMD_NONE;
        return FW_MQTT_CMD_SETTINGS;
    }
    return FW_MQTT_CMD_NONE;
}

#ifdef __cplusplus
}
#endif
