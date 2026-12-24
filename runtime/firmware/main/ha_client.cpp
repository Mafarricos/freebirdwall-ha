#include "ha_client.h"
#include "ha_config.h"
#include "owned_settings.h"
#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "ha_client";
static SemaphoreHandle_t s_lock = NULL;
static fw_ha_snapshot_t s_snap;

static void fetch_ha_entity(const char *base_url, const char *token, const char *entity_id,
                            const char *label, fw_ha_item_t *out) {
    if (!base_url || !base_url[0] || !entity_id || !entity_id[0]) {
        out->valid = false;
        return;
    }
    snprintf(out->label, sizeof(out->label), "%s", label ? label : "");

    char url[256];
    snprintf(url, sizeof(url), "%s/api/states/%s", base_url, entity_id);

    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.timeout_ms = 5000;

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return;

    if (token && token[0]) {
        char auth[320];
        snprintf(auth, sizeof(auth), "Bearer %s", token);
        esp_http_client_set_header(client, "Authorization", auth);
    }

    if (esp_http_client_open(client, 0) == ESP_OK) {
        int content_len = esp_http_client_fetch_headers(client);
        int status = esp_http_client_get_status_code(client);
        if (status == 200 && content_len >= 0 && content_len < 8192) {
            char buf[2048];
            int total = 0, r = 0;
            while (total < (int)sizeof(buf) - 1 &&
                   (r = esp_http_client_read(client, buf + total, sizeof(buf) - 1 - total)) > 0) {
                total += r;
            }
            buf[total] = '\0';
            cJSON *root = cJSON_Parse(buf);
            if (root) {
                cJSON *st = cJSON_GetObjectItem(root, "state");
                cJSON *attrs = cJSON_GetObjectItem(root, "attributes");
                cJSON *unit = attrs ? cJSON_GetObjectItem(attrs, "unit_of_measurement") : NULL;
                if (cJSON_IsString(st) && st->valuestring) {
                    if (cJSON_IsString(unit) && unit->valuestring && unit->valuestring[0]) {
                        snprintf(out->value, sizeof(out->value), "%s%s", st->valuestring, unit->valuestring);
                    } else {
                        snprintf(out->value, sizeof(out->value), "%s", st->valuestring);
                    }
                    out->valid = true;
                }
                cJSON_Delete(root);
            }
        }
        esp_http_client_close(client);
    }
    esp_http_client_cleanup(client);
}

static void fetch_youtube_subs(const char *channel_id, const char *api_key, char *out, size_t out_sz, bool *valid) {
    *valid = false;
    if (!channel_id || !channel_id[0] || !api_key || !api_key[0]) return;
    char url[320];
    snprintf(url, sizeof(url),
             "https://www.googleapis.com/youtube/v3/channels?part=statistics&id=%s&key=%s",
             channel_id, api_key);

    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.timeout_ms = 6000;
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return;

    if (esp_http_client_open(client, 0) == ESP_OK) {
        esp_http_client_fetch_headers(client);
        if (esp_http_client_get_status_code(client) == 200) {
            char buf[2048];
            int total = 0, r = 0;
            while (total < (int)sizeof(buf) - 1 &&
                   (r = esp_http_client_read(client, buf + total, sizeof(buf) - 1 - total)) > 0) {
                total += r;
            }
            buf[total] = '\0';
            cJSON *root = cJSON_Parse(buf);
            if (root) {
                cJSON *items = cJSON_GetObjectItem(root, "items");
                cJSON *first = cJSON_IsArray(items) ? cJSON_GetArrayItem(items, 0) : NULL;
                cJSON *stats = first ? cJSON_GetObjectItem(first, "statistics") : NULL;
                cJSON *subs = stats ? cJSON_GetObjectItem(stats, "subscriberCount") : NULL;
                if (cJSON_IsString(subs) && subs->valuestring) {
                    snprintf(out, out_sz, "%s", subs->valuestring);
                    *valid = true;
                }
                cJSON_Delete(root);
            }
        }
        esp_http_client_close(client);
    }
    esp_http_client_cleanup(client);
}

static void ha_task(void *arg) {
    (void)arg;
    for (;;) {
        fw_ha_config_t cfg;
        fw_ha_config_load(&cfg);
        fw_ha_snapshot_t next = {};
        if (cfg.en_energy) {
            for (int i = 0; i < 6; ++i)
                fetch_ha_entity(cfg.ha_url, cfg.ha_token, cfg.e_id[i], cfg.e_lbl[i], &next.energy[i]);
            fw_ha_item_t wt = {};
            fetch_ha_entity(cfg.ha_url, cfg.ha_token, "sensor.shellyplus1pm_a8032abe48d8_temperatura_2", "Agua", &wt);
            if (wt.valid) {
                float v = 0.0f;
                if (sscanf(wt.value, "%f", &v) == 1) {
                    snprintf(next.water_temp, sizeof(next.water_temp), "%.1f", v);
                    next.water_valid = true;
                }
            }
        }
        if (cfg.en_weather) {
            for (int i = 0; i < 6; ++i)
                fetch_ha_entity(cfg.ha_url, cfg.ha_token, cfg.w_id[i], cfg.w_lbl[i], &next.weather[i]);
        }
        if (cfg.en_machines) {
            for (int i = 0; i < 6; ++i) {
                fetch_ha_entity(cfg.ha_url, cfg.ha_token, cfg.m_id[i], cfg.m_lbl[i], &next.machines[i]);
                if (i >= 3 && next.machines[i].valid) {
                    int mins = -1;
                    if (sscanf(next.machines[i].value, "%d", &mins) == 1) {
                        if (mins <= 0) {
                            snprintf(next.machines[i].value, sizeof(next.machines[i].value), "--");
                        } else {
                            snprintf(next.machines[i].value, sizeof(next.machines[i].value), "%dh%02d", mins / 60, mins % 60);
                        }
                    }
                }
            }
        }
        if (cfg.en_youtube) {
            fetch_youtube_subs(cfg.yt_channel, cfg.yt_key, next.yt_subs, sizeof(next.yt_subs), &next.yt_valid);
        }
        next.last_ok_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);

        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
            s_snap = next;
            xSemaphoreGive(s_lock);
        }
        vTaskDelay(pdMS_TO_TICKS(20000));
    }
}

void fw_ha_client_start(void) {
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(ha_task, "ha_client", 6144, NULL, 2, NULL, 0);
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
