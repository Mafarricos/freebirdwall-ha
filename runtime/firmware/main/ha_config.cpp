#include "ha_config.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <string.h>

static void set_defaults(fw_ha_config_t *c) {
    memset(c, 0, sizeof(*c));
    snprintf(c->ha_url, sizeof(c->ha_url), "http://192.168.1.35:8123");
    snprintf(c->e_id[0], sizeof(c->e_id[0]), "sensor.solplanet_battery_pb40006012320160_battery_state_of_charge");
    snprintf(c->e_lbl[0], sizeof(c->e_lbl[0]), "BAT");
    snprintf(c->e_id[1], sizeof(c->e_id[1]), "sensor.solplanet_battery_pb40006012320160_pv_power");
    snprintf(c->e_lbl[1], sizeof(c->e_lbl[1]), "SOL");
    snprintf(c->e_id[2], sizeof(c->e_id[2]), "sensor.solplanet_meter_eastronb3240h320088_grid_power");
    snprintf(c->e_lbl[2], sizeof(c->e_lbl[2]), "RED");
    snprintf(c->e_id[3], sizeof(c->e_id[3]), "sensor.solplanet_meter_eastronb3240h320088_total_consumption_today");
    snprintf(c->e_lbl[3], sizeof(c->e_lbl[3]), "HOJ");
    snprintf(c->e_id[4], sizeof(c->e_id[4]), "sensor.solplanet_pb40006012320160_pv_generation_today");
    snprintf(c->e_lbl[4], sizeof(c->e_lbl[4]), "PVH");
    snprintf(c->e_id[5], sizeof(c->e_id[5]), "sensor.energia_consumida_fora_vazio_hoje");
    snprintf(c->e_lbl[5], sizeof(c->e_lbl[5]), "FZV");

    snprintf(c->w_id[0], sizeof(c->w_id[0]), "sensor.ecowitt_outdoor_temp_1817d");
    snprintf(c->w_lbl[0], sizeof(c->w_lbl[0]), "EXT");
    snprintf(c->w_id[1], sizeof(c->w_id[1]), "sensor.ecowitt_outdoor_humidity_1817d");
    snprintf(c->w_lbl[1], sizeof(c->w_lbl[1]), "HUM");
    snprintf(c->w_id[2], sizeof(c->w_id[2]), "sensor.ecowitt_24h_rain_1817d");
    snprintf(c->w_lbl[2], sizeof(c->w_lbl[2]), "CHU");
    snprintf(c->w_id[3], sizeof(c->w_id[3]), "sensor.ecowitt_wind_speed_1817d");
    snprintf(c->w_lbl[3], sizeof(c->w_lbl[3]), "VEN");
    snprintf(c->w_id[4], sizeof(c->w_id[4]), "sensor.ecowitt_soil_moisture_1_884b");
    snprintf(c->w_lbl[4], sizeof(c->w_lbl[4]), "SLS");
    snprintf(c->w_id[5], sizeof(c->w_id[5]), "sensor.ecowitt_soil_moisture_2_884b");
    snprintf(c->w_lbl[5], sizeof(c->w_lbl[5]), "SLB");

    snprintf(c->m_id[0], sizeof(c->m_id[0]), "sensor.cozinha_samsung_dishwasher_da_dw_tp1_21_common_machine_state");
    snprintf(c->m_lbl[0], sizeof(c->m_lbl[0]), "LOI");
    snprintf(c->m_id[1], sizeof(c->m_id[1]), "sensor.lavandaria_samsung_washer_da_wm_tp1_21_common_machine_state");
    snprintf(c->m_lbl[1], sizeof(c->m_lbl[1]), "ROU");
    snprintf(c->m_id[2], sizeof(c->m_id[2]), "sensor.lavandaria_samsung_dryer_da_wm_tp1_21_common_machine_state");
    snprintf(c->m_lbl[2], sizeof(c->m_lbl[2]), "SEC");
    snprintf(c->m_id[3], sizeof(c->m_id[3]), "sensor.cozinha_samsung_dishwasher_da_dw_tp1_21_common_completion_time");
    snprintf(c->m_lbl[3], sizeof(c->m_lbl[3]), "FIM");
    snprintf(c->m_id[4], sizeof(c->m_id[4]), "sensor.lavandaria_samsung_washer_da_wm_tp1_21_common_completion_time");
    snprintf(c->m_lbl[4], sizeof(c->m_lbl[4]), "FIM");
    snprintf(c->m_id[5], sizeof(c->m_id[5]), "sensor.lavandaria_samsung_dryer_da_wm_tp1_21_common_completion_time");
    snprintf(c->m_lbl[5], sizeof(c->m_lbl[5]), "FIM");

    snprintf(c->water_id, sizeof(c->water_id), "sensor.shellyplus1pm_a8032abe48d8_temperatura_2");
    snprintf(c->water_lbl, sizeof(c->water_lbl), "Agua");

    c->en_energy = true;
    c->en_weather = true;
    c->en_machines = true;
    c->en_youtube = false;
}

void fw_ha_config_load(fw_ha_config_t *out) {
    if (!out) return;
    set_defaults(out);
    nvs_handle_t h;
    if (nvs_open("ha_cfg", NVS_READONLY, &h) == ESP_OK) {
        /* Read over the defaults: a blob from an older firmware is
         * shorter and leaves the newer fields at their defaults; a
         * longer one is refused whole (ESP_ERR_NVS_INVALID_LENGTH). */
        size_t sz = sizeof(*out);
        nvs_get_blob(h, "cfg", out, &sz);
        nvs_close(h);
    }
    /* "http://host:8123/" would make every request path "//api/...". */
    size_t n = strlen(out->ha_url);
    while (n > 0 && out->ha_url[n - 1] == '/') out->ha_url[--n] = '\0';
}

bool fw_ha_config_erase(void) {
    nvs_handle_t h;
    if (nvs_open("ha_cfg", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_erase_key(h, "cfg");
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

bool fw_ha_config_save(const fw_ha_config_t *cfg) {
    if (!cfg) return false;
    nvs_handle_t h;
    if (nvs_open("ha_cfg", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_set_blob(h, "cfg", cfg, sizeof(*cfg));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}
