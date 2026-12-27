/* Home Assistant boards + YouTube counter (HA.md).
 *
 * One task polls HA every 20 s (backing off to 5 min while HA keeps
 * failing): a single /api/template request renders
 * every entity's state and unit, with a per-entity /api/states fallback
 * when the template request fails. Values are formatted for the panel
 * here (ha_format.h); display.cpp only draws the snapshot. A failed
 * cycle keeps the last values (board_ready() stops showing them after
 * five minutes), an entity HA calls unavailable is cleared at once.
 * Secrets are never logged. */
#include "ha_client.h"
#include "ha_config.h"
#include "ha_format.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

static const char *TAG = "ha_client";
static SemaphoreHandle_t s_lock = NULL;
static fw_ha_snapshot_t s_snap;
static bool s_started = false;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* Give way while the heap is short, as the feed's extras do (feed.c
 * room_for): an HTTP client plus its body and JSON tree is several KiB
 * of allocations, and the YouTube TLS handshake far more. The boards
 * keep their last values meanwhile (staleness blanks them after five
 * minutes); squeezing the heap until Wi-Fi drops frames helps nobody
 * (UPDATES.md "Network watchdog"). */
static bool heap_room(size_t free_need, size_t block_need) {
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >= free_need &&
           heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) >= block_need;
}

/* ------------------------------------------------------------ HTTP */

struct HttpBody {
    char *buf;                  /* heap, NUL-terminated, grown on demand */
    size_t len, cap, max_cap;
    bool overflow;
    uint32_t deadline_ms;       /* total budget, not per socket operation */
};

static esp_err_t http_event(esp_http_client_event_t *evt) {
    if (evt->event_id != HTTP_EVENT_ON_DATA || !evt->data_len) return ESP_OK;
    HttpBody *b = (HttpBody *)evt->user_data;
    if ((int32_t)(now_ms() - b->deadline_ms) > 0) return ESP_FAIL;  /* slow drip: abort */
    size_t need = b->len + (size_t)evt->data_len + 1;
    if (need > b->max_cap) { b->overflow = true; return ESP_OK; }
    if (need > b->cap) {
        size_t cap = b->cap ? b->cap : 1024;
        while (cap < need) cap *= 2;
        if (cap > b->max_cap) cap = b->max_cap;
        char *grown = (char *)realloc(b->buf, cap);
        if (!grown) { b->overflow = true; return ESP_FAIL; }
        b->buf = grown;
        b->cap = cap;
    }
    memcpy(b->buf + b->len, evt->data, (size_t)evt->data_len);
    b->len += (size_t)evt->data_len;
    b->buf[b->len] = '\0';
    return ESP_OK;
}

/* GET (post_body NULL) or POST JSON. Returns the status code, or -1;
 * *body_out is malloc'd (caller frees) when the answer fit. Chunked
 * answers and long attribute lists are fine: the body is collected by
 * event, not sized from Content-Length. */
/* max_cap bounds the answer (template/YouTube answers are ~1-2 KiB;
 * a single state with attributes gets more). The buffer only grows to
 * what actually arrives: the wall's heap low-water mark is ~13 KiB, so
 * a fixed 16 KiB body per request was the bug, not the answer size. */
static int http_request(const char *url, const char *bearer, const char *api_key,
                        const char *post_body, char **body_out, size_t max_cap) {
    *body_out = NULL;
    HttpBody body = {};
    body.max_cap = max_cap;
    body.deadline_ms = now_ms() + 8000;

    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.timeout_ms = 3000;   /* per operation; deadline_ms bounds the whole request */
    cfg.event_handler = http_event;
    cfg.user_data = &body;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;   /* verify HTTPS (YouTube) */
    if (post_body) cfg.method = HTTP_METHOD_POST;
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) { free(body.buf); return -1; }
    if (!body.buf) { body.buf = (char *)malloc(1); if (body.buf) body.buf[0] = '\0'; }
    if (bearer && bearer[0]) {
        char auth[280];
        snprintf(auth, sizeof auth, "Bearer %s", bearer);
        esp_http_client_set_header(client, "Authorization", auth);
        memset(auth, 0, sizeof auth);
    }
    if (api_key && api_key[0]) esp_http_client_set_header(client, "X-goog-api-key", api_key);
    if (post_body) {
        esp_http_client_set_header(client, "Content-Type", "application/json");
        esp_http_client_set_post_field(client, post_body, (int)strlen(post_body));
    }
    esp_err_t err = esp_http_client_perform(client);
    int status = err == ESP_OK ? esp_http_client_get_status_code(client) : -1;
    esp_http_client_cleanup(client);
    if (status != 200 || body.overflow) {
        if (body.overflow) ESP_LOGW(TAG, "answer too large, dropped");
        free(body.buf);
        return status;
    }
    if (!body.buf) { body.buf = (char *)malloc(1); if (body.buf) body.buf[0] = '\0'; }
    *body_out = body.buf;
    return status;
}

/* ------------------------------------------------------------ entities */

enum Fetch { FETCH_OK, FETCH_UNAVAILABLE, FETCH_ERROR };

struct Slot {
    fw_ha_item_t *item;
    const char *id;
    const char *label;
    int board;                  /* FW_HA_* for per-board staleness */
    bool answered;              /* HA gave a state for this slot this cycle */
};

/* Entity ids go into a Jinja template: only HA's own charset may pass. */
static bool entity_id_ok(const char *id) {
    if (!id || !id[0]) return false;
    for (const char *p = id; *p; ++p) {
        char c = *p;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.'))
            return false;
    }
    return strchr(id, '.') != NULL;
}

static Fetch apply_state(Slot *slot, const char *state, const char *unit) {
    snprintf(slot->item->label, sizeof slot->item->label, "%s", slot->label);
    char value[sizeof slot->item->value];
    if (!fw_ha_format_value(state, unit, (int64_t)time(nullptr), value, sizeof value)) {
        slot->item->valid = false;
        slot->item->value[0] = '\0';
        return FETCH_UNAVAILABLE;
    }
    snprintf(slot->item->value, sizeof slot->item->value, "%s", value);
    slot->item->valid = true;
    return FETCH_OK;
}

/* One template request for every slot. False when HA did not answer it
 * usefully; the caller then falls back to per-entity requests. */
static bool fetch_template(const fw_ha_config_t *cfg, Slot *slots, int count,
                           int *answered, int *status_out) {
    char *tmpl = (char *)malloc(256 + (size_t)count * 96);
    if (!tmpl) return false;
    int n = snprintf(tmpl, 256 + (size_t)count * 96, "{%% set ids=[");
    for (int i = 0; i < count; ++i)
        n += snprintf(tmpl + n, 256 + (size_t)count * 96 - (size_t)n, "%s'%s'",
                      i ? "," : "", slots[i].id);
    snprintf(tmpl + n, 256 + (size_t)count * 96 - (size_t)n,
             "] %%}[{%% for id in ids %%}{\"s\":{{states(id)|tojson}},"
             "\"u\":{{state_attr(id,'unit_of_measurement')|tojson}}}"
             "{{',' if not loop.last}}{%% endfor %%}]");
    cJSON *req = cJSON_CreateObject();
    cJSON_AddStringToObject(req, "template", tmpl);
    free(tmpl);
    char *req_txt = cJSON_PrintUnformatted(req);
    cJSON_Delete(req);
    if (!req_txt) return false;

    char url[160];
    snprintf(url, sizeof url, "%s/api/template", cfg->ha_url);
    char *body = NULL;
    int status = http_request(url, cfg->ha_token, NULL, req_txt, &body, 4096);
    free(req_txt);
    *status_out = status;
    if (!body) return false;
    if (!fw_ha_json_depth_ok(body, 32)) { free(body); return false; }
    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!cJSON_IsArray(root) || cJSON_GetArraySize(root) != count) {
        cJSON_Delete(root);
        return false;
    }
    for (int i = 0; i < count; ++i) {
        cJSON *row = cJSON_GetArrayItem(root, i);
        cJSON *st = row ? cJSON_GetObjectItem(row, "s") : NULL;
        cJSON *un = row ? cJSON_GetObjectItem(row, "u") : NULL;
        if (cJSON_IsString(st)) {
            apply_state(&slots[i], st->valuestring,
                        cJSON_IsString(un) ? un->valuestring : "");
            slots[i].answered = true;
            (*answered)++;
        }
    }
    cJSON_Delete(root);
    return *answered > 0;
}

static void fetch_one(const fw_ha_config_t *cfg, Slot *slot, int *answered,
                      int *status_out) {
    char url[224];
    snprintf(url, sizeof url, "%s/api/states/%s", cfg->ha_url, slot->id);
    char *body = NULL;
    int status = http_request(url, cfg->ha_token, NULL, NULL, &body, 8192);
    *status_out = status;
    if (!body) return;
    if (!fw_ha_json_depth_ok(body, 32)) { free(body); return; }
    cJSON *root = cJSON_Parse(body);
    free(body);
    if (!root) return;
    cJSON *st = cJSON_GetObjectItem(root, "state");
    cJSON *attrs = cJSON_GetObjectItem(root, "attributes");
    cJSON *un = attrs ? cJSON_GetObjectItem(attrs, "unit_of_measurement") : NULL;
    if (cJSON_IsString(st)) {
        apply_state(slot, st->valuestring, cJSON_IsString(un) ? un->valuestring : "");
        slot->answered = true;
        (*answered)++;
    }
    cJSON_Delete(root);
}

/* ------------------------------------------------------------ YouTube */

static bool fetch_youtube(const fw_ha_config_t *cfg, fw_ha_snapshot_t *next) {
    if (!cfg->yt_channel[0] || !cfg->yt_key[0]) return false;
    char channel[160];
    if (!fw_ha_url_encode(cfg->yt_channel, channel, sizeof channel)) return false;
    char url[320];
    /* The key travels in a header, not in the URL; the channel id is
     * percent-encoded so it cannot inject query parameters. */
    snprintf(url, sizeof url,
             "https://www.googleapis.com/youtube/v3/channels?part=statistics&id=%s",
             channel);
    char *body = NULL;
    int status = http_request(url, NULL, cfg->yt_key, NULL, &body, 4096);
    if (!body) {
        ESP_LOGW(TAG, "youtube fetch failed (status %d)", status);
        return false;
    }
    bool ok = false;
    cJSON *root = fw_ha_json_depth_ok(body, 32) ? cJSON_Parse(body) : NULL;
    free(body);
    if (root) {
        cJSON *items = cJSON_GetObjectItem(root, "items");
        cJSON *first = cJSON_IsArray(items) ? cJSON_GetArrayItem(items, 0) : NULL;
        cJSON *stats = first ? cJSON_GetObjectItem(first, "statistics") : NULL;
        cJSON *subs = stats ? cJSON_GetObjectItem(stats, "subscriberCount") : NULL;
        if (cJSON_IsString(subs))
            ok = fw_ha_format_subs(subs->valuestring, next->yt_subs, sizeof next->yt_subs);
        cJSON_Delete(root);
    }
    if (ok) {
        next->yt_valid = true;
        next->board_last_ok_ms[FW_HA_YOUTUBE] = now_ms();
    }
    return ok;
}

/* ------------------------------------------------------------ task */

static void clear_board(fw_ha_item_t *items) {
    for (int i = 0; i < 12; ++i) { items[i].valid = false; items[i].value[0] = '\0'; }
}

static bool any_valid(const fw_ha_item_t *items) {
    for (int i = 0; i < 12; ++i) if (items[i].valid) return true;
    return false;
}

static void ha_task(void *arg) {
    (void)arg;
    /* The config and snapshot are kilobytes: heap, not task stack. */
    fw_ha_config_t *cfg = (fw_ha_config_t *)malloc(sizeof *cfg);
    fw_ha_snapshot_t *next = (fw_ha_snapshot_t *)malloc(sizeof *next);
    if (!cfg || !next) {
        ESP_LOGE(TAG, "no memory for the HA task");
        free(cfg);
        free(next);
        vTaskDelete(NULL);
        return;
    }
    int failures = 0;           /* consecutive failed HA cycles: backoff */
    uint32_t next_yt_ms = 0;    /* 0: fetch YouTube at the first chance */
    char prev_yt_channel[sizeof cfg->yt_channel] = "";
    char prev_yt_key[sizeof cfg->yt_key] = "";
    bool prev_en_youtube = false;
    for (;;) {
        fw_ha_config_load(cfg);
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
            *next = s_snap;             /* keep last values on failure */
            xSemaphoreGive(s_lock);
        } else {
            memset(next, 0, sizeof *next);
        }

        Slot slots[37];
        int count = 0;
        fw_ha_item_t water = {};
        struct { bool en; fw_ha_item_t *items; char (*ids)[80]; char (*lbls)[12]; char (*ids2)[80]; char (*lbls2)[12]; } boards[3] = {
            {cfg->en_energy, next->energy, cfg->e_id, cfg->e_lbl, cfg->e_id2, cfg->e_lbl2},
            {cfg->en_weather, next->weather, cfg->w_id, cfg->w_lbl, cfg->w_id2, cfg->w_lbl2},
            {cfg->en_machines, next->machines, cfg->m_id, cfg->m_lbl, cfg->m_id2, cfg->m_lbl2},
        };
        for (int b = 0; b < 3; ++b) {
            if (!boards[b].en) { clear_board(boards[b].items); continue; }
            for (int i = 0; i < 12; ++i) {
                const char *id = i < 6 ? boards[b].ids[i] : boards[b].ids2[i - 6];
                const char *lbl = i < 6 ? boards[b].lbls[i] : boards[b].lbls2[i - 6];
                if (!entity_id_ok(id)) {
                    boards[b].items[i].valid = false;
                    continue;
                }
                slots[count++] = {&boards[b].items[i], id, lbl, b, false};
            }
        }
        bool want_water = cfg->en_energy && entity_id_ok(cfg->water_id);
        if (want_water) slots[count++] = {&water, cfg->water_id, cfg->water_lbl, FW_HA_ENERGY, false};
        else next->water_valid = false;

        int answered = 0, status = 0;
        bool auth_failed = false;
        bool squeezed = count && cfg->ha_url[0] && cfg->ha_token[0] && !heap_room(16384, 8192);
        if (squeezed)
            ESP_LOGW(TAG, "heap short; HA poll skipped this cycle");
        if (count && cfg->ha_url[0] && cfg->ha_token[0] && !squeezed) {
            if (!fetch_template(cfg, slots, count, &answered, &status)) {
                /* Fall back per entity only when HA answered but the
                 * template route is the problem. Unreachable (-1),
                 * auth (401/403) and rate-limit (429) would just turn
                 * one failure into 19, every cycle, forever. */
                auth_failed = status == 401 || status == 403;
                if (status != -1 && !auth_failed && status != 429) {
                    answered = 0;
                    uint32_t until = now_ms() + 15000;   /* whole-cycle budget */
                    for (int i = 0; i < count && (int32_t)(now_ms() - until) < 0; ++i)
                        fetch_one(cfg, &slots[i], &answered, &status);
                }
            }
        }
        /* Per-board freshness: a board only stays fresh on its own answers. */
        for (int b = 0; b < 3; ++b) {
            bool board_answered = false;
            for (int i = 0; i < count; ++i)
                if (slots[i].board == b && slots[i].answered) board_answered = true;
            if (board_answered) next->board_last_ok_ms[b] = now_ms();
        }
        if (count && answered < count)
            ESP_LOGW(TAG, "HA answered %d/%d entities (last status %d)",
                     answered, count, status);
        if (answered > 0) next->last_ok_ms = now_ms();
        if (want_water && water.valid) {
            snprintf(next->water_temp, sizeof next->water_temp, "%s", water.value);
            snprintf(next->water_lbl, sizeof next->water_lbl, "%s", cfg->water_lbl);
            next->water_valid = true;
        } else if (want_water && count > 0 && slots[count - 1].answered) {
            next->water_valid = false;  /* HA answered for water: it is gone */
        }

        /* YouTube: fetch when enabled/changed, then every ~15 min by
         * the clock (not by HA cycle count, which backoff stretches).
         * A changed channel/key drops the old count at once. TLS needs
         * the wall clock, so before SNTP sync retry in a minute. */
        if (!cfg->en_youtube) {
            next->yt_valid = false;
            next->board_last_ok_ms[FW_HA_YOUTUBE] = 0;
        } else {
            if (!prev_en_youtube || strcmp(prev_yt_channel, cfg->yt_channel) ||
                strcmp(prev_yt_key, cfg->yt_key)) {
                next->yt_valid = false;
                next->board_last_ok_ms[FW_HA_YOUTUBE] = 0;
                next_yt_ms = 0;
            }
            if (!next_yt_ms || (int32_t)(now_ms() - next_yt_ms) >= 0) {
                if (time(nullptr) < 1700000000 || !heap_room(24576, 12288)) {
                    next_yt_ms = now_ms() + 60000;   /* no clock yet, or heap short for TLS: retry in a minute */
                } else {
                    fetch_youtube(cfg, next);
                    next_yt_ms = now_ms() + 15 * 60000;
                }
            }
        }
        prev_en_youtube = cfg->en_youtube;
        snprintf(prev_yt_channel, sizeof prev_yt_channel, "%s", cfg->yt_channel);
        snprintf(prev_yt_key, sizeof prev_yt_key, "%s", cfg->yt_key);
        next->board_valid[FW_HA_ENERGY] = cfg->en_energy && any_valid(next->energy);
        next->board_valid[FW_HA_GARDEN] = cfg->en_weather && any_valid(next->weather);
        next->board_valid[FW_HA_MACHINES] = cfg->en_machines && any_valid(next->machines);
        next->board_valid[FW_HA_YOUTUBE] = cfg->en_youtube && next->yt_valid;

        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
            s_snap = *next;
            xSemaphoreGive(s_lock);
        }
        /* Backoff: 20 s healthy, doubling to 5 min while HA fails
         * (auth failure goes straight to 5 min: it will not heal). */
        uint32_t delay_ms = 20000;
        if (count && cfg->ha_url[0] && cfg->ha_token[0] && answered == 0 && !squeezed) {
            if (auth_failed) failures = 5;
            else if (failures < 5) failures++;
            delay_ms = 20000u << failures;
            if (delay_ms > 300000) delay_ms = 300000;
        } else {
            failures = 0;
        }
        ESP_LOGD(TAG, "stack high-water %u B, next poll in %u ms",
                 (unsigned)uxTaskGetStackHighWaterMark(NULL) * sizeof(StackType_t),
                 (unsigned)delay_ms);
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

void fw_ha_client_start(void) {
    if (s_started) return;
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    if (!s_lock) { ESP_LOGE(TAG, "no mutex for the HA task"); return; }
    /* 12 KiB: the TLS handshake (YouTube) is the hungry part. */
    if (xTaskCreatePinnedToCore(ha_task, "ha_client", 12288, NULL, 2, NULL, 0) != pdPASS) {
        ESP_LOGE(TAG, "HA task did not start");
        return;
    }
    s_started = true;
    ESP_LOGI(TAG, "HA client started");
}

void fw_ha_get_snapshot(fw_ha_snapshot_t *out) {
    if (!out) return;
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        *out = s_snap;
        xSemaphoreGive(s_lock);
    } else {
        memset(out, 0, sizeof(*out));
    }
}

bool fw_ha_board_ready(const fw_ha_snapshot_t *snap, int board, uint32_t now) {
    if (!snap || board < 0 || board >= FW_HA_BOARDS || !snap->board_valid[board])
        return false;
    /* Per board, and YouTube expires too (1 h): a count from a channel
     * that stopped answering is not shown forever. */
    uint32_t max_age = board == FW_HA_YOUTUBE ? 3600000 : 300000;
    return fw_ha_board_fresh(snap->board_last_ok_ms[board], now, max_age);
}
