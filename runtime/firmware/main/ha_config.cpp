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
    snprintf(c->e_id[3], sizeof(c->e_id[3]), "sensor.solplanet_pb40006012320160_power");
    snprintf(c->e_lbl[3], sizeof(c->e_lbl[3]), "CAS");
    c->e_id[4][0] = '\0'; c->e_lbl[4][0] = '\0';
    c->e_id[5][0] = '\0'; c->e_lbl[5][0] = '\0';

    snprintf(c->w_id[0], sizeof(c->w_id[0]), "sensor.ecowitt_outdoor_temp_1817d");
    snprintf(c->w_lbl[0], sizeof(c->w_lbl[0]), "EXT");
    snprintf(c->w_id[1], sizeof(c->w_id[1]), "sensor.ecowitt_outdoor_humidity_1817d");
    snprintf(c->w_lbl[1], sizeof(c->w_lbl[1]), "HUM");
    snprintf(c->w_id[2], sizeof(c->w_id[2]), "sensor.ecowitt_24h_rain_1817d");
    snprintf(c->w_lbl[2], sizeof(c->w_lbl[2]), "CHU");
    snprintf(c->w_id[3], sizeof(c->w_id[3]), "sensor.ecowitt_wind_speed_1817d");
    snprintf(c->w_lbl[3], sizeof(c->w_lbl[3]), "VEN");
    c->w_id[4][0] = '\0'; c->w_lbl[4][0] = '\0';
    c->w_id[5][0] = '\0'; c->w_lbl[5][0] = '\0';

    snprintf(c->m_id[0], sizeof(c->m_id[0]), "sensor.cozinha_samsung_dishwasher_da_dw_tp1_21_common_machine_state");
    snprintf(c->m_lbl[0], sizeof(c->m_lbl[0]), "LOI");
    snprintf(c->m_id[1], sizeof(c->m_id[1]), "sensor.lavandaria_samsung_washer_da_wm_tp1_21_common_machine_state");
    snprintf(c->m_lbl[1], sizeof(c->m_lbl[1]), "ROU");
    snprintf(c->m_id[2], sizeof(c->m_id[2]), "sensor.lavandaria_samsung_dryer_da_wm_tp1_21_common_machine_state");
    snprintf(c->m_lbl[2], sizeof(c->m_lbl[2]), "SEC");
    snprintf(c->m_id[3], sizeof(c->m_id[3]), "sensor.cozinha_samsung_oven_tp1x_da_ks_oven_0107x_main_oven_machine_state");
    snprintf(c->m_lbl[3], sizeof(c->m_lbl[3]), "FOR");
    snprintf(c->m_id[4], sizeof(c->m_id[4]), "sensor.shellyplus1pm_a8032abe48d8_temperatura_2");
    snprintf(c->m_lbl[4], sizeof(c->m_lbl[4]), "AGU");
    c->m_id[5][0] = '\0'; c->m_lbl[5][0] = '\0';

    snprintf(c->water_id, sizeof(c->water_id), "sensor.shellyplus1pm_a8032abe48d8_temperatura_2");
    snprintf(c->water_lbl, sizeof(c->water_lbl), "Agua");

    c->en_energy = true;
    c->en_weather = true;
    c->en_machines = true;
    c->en_youtube = false;
    c->en_flights = true;
    c->dwell_s = 10;

    snprintf(c->e_id2[0], sizeof(c->e_id2[0]), "sensor.consumo_total_casa_hoje");
    snprintf(c->e_lbl2[0], sizeof(c->e_lbl2[0]), "HOJ");
    snprintf(c->e_id2[1], sizeof(c->e_id2[1]), "sensor.solplanet_battery_pb40006012320160_pv_energy_today");
    snprintf(c->e_lbl2[1], sizeof(c->e_lbl2[1]), "PVH");
    snprintf(c->e_id2[2], sizeof(c->e_id2[2]), "sensor.solplanet_meter_eastronb3240h320088_grid_energy_in_today");
    snprintf(c->e_lbl2[2], sizeof(c->e_lbl2[2]), "IMP");
    snprintf(c->e_id2[3], sizeof(c->e_id2[3]), "sensor.solplanet_meter_eastronb3240h320088_grid_energy_in_today_cost");
    snprintf(c->e_lbl2[3], sizeof(c->e_lbl2[3]), "CUS");
    c->e_id2[4][0] = '\0'; c->e_lbl2[4][0] = '\0';
    c->e_id2[5][0] = '\0'; c->e_lbl2[5][0] = '\0';

    snprintf(c->w_id2[0], sizeof(c->w_id2[0]), "sensor.ecowitt_temperature_884b");
    snprintf(c->w_lbl2[0], sizeof(c->w_lbl2[0]), "SOL");
    snprintf(c->w_id2[1], sizeof(c->w_id2[1]), "sensor.ecowitt_soil_moisture_116f9");
    snprintf(c->w_lbl2[1], sizeof(c->w_lbl2[1]), "SLS");
    snprintf(c->w_id2[2], sizeof(c->w_id2[2]), "sensor.ecowitt_soil_moisture_884b");
    snprintf(c->w_lbl2[2], sizeof(c->w_lbl2[2]), "SLB");
    snprintf(c->w_id2[3], sizeof(c->w_id2[3]), "sensor.ecowitt_dewpoint_1817d");
    snprintf(c->w_lbl2[3], sizeof(c->w_lbl2[3]), "ORV");
    c->w_id2[4][0] = '\0'; c->w_lbl2[4][0] = '\0';
    c->w_id2[5][0] = '\0'; c->w_lbl2[5][0] = '\0';

    snprintf(c->m_id2[0], sizeof(c->m_id2[0]), "sensor.cozinha_samsung_dishwasher_da_dw_tp1_21_common_completion_time");
    snprintf(c->m_lbl2[0], sizeof(c->m_lbl2[0]), "FIM");
    snprintf(c->m_id2[1], sizeof(c->m_id2[1]), "sensor.lavandaria_samsung_washer_da_wm_tp1_21_common_completion_time");
    snprintf(c->m_lbl2[1], sizeof(c->m_lbl2[1]), "FIM");
    snprintf(c->m_id2[2], sizeof(c->m_id2[2]), "sensor.lavandaria_samsung_dryer_da_wm_tp1_21_common_completion_time");
    snprintf(c->m_lbl2[2], sizeof(c->m_lbl2[2]), "FIM");
    snprintf(c->m_id2[3], sizeof(c->m_id2[3]), "sensor.placa_estado_da_operacao");
    snprintf(c->m_lbl2[3], sizeof(c->m_lbl2[3]), "PLA");
    c->m_id2[4][0] = '\0'; c->m_lbl2[4][0] = '\0';
    c->m_id2[5][0] = '\0'; c->m_lbl2[5][0] = '\0';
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
        size_t sz2 = sizeof(*out) - offsetof(fw_ha_config_t, e_id2);
        nvs_get_blob(h, "cfg2", &out->e_id2, &sz2);
        nvs_close(h);
    }
    /* Whatever the blobs held, strings are terminated before any use. */
    fw_ha_config_sanitize(out);
    /* Migrate stale defaults from earlier firmware builds without losing token/URL. */
    if (strcmp(out->e_lbl[3], "HOJ") == 0 || strcmp(out->e_lbl[5], "FZV") == 0) {
        snprintf(out->e_id[3], sizeof(out->e_id[3]), "sensor.solplanet_pb40006012320160_power");
        snprintf(out->e_lbl[3], sizeof(out->e_lbl[3]), "CAS");
        snprintf(out->e_id[4], sizeof(out->e_id[4]), "sensor.solplanet_battery_pb40006012320160_battery_power");
        snprintf(out->e_lbl[4], sizeof(out->e_lbl[4]), "POT");
        snprintf(out->e_id[5], sizeof(out->e_id[5]), "sensor.solplanet_battery_pb40006012320160_pv_energy_today");
        snprintf(out->e_lbl[5], sizeof(out->e_lbl[5]), "PVH");
    }
    if (strstr(out->w_id[4], "soil_moisture_1_884b") != NULL) {
        snprintf(out->w_id[4], sizeof(out->w_id[4]), "sensor.ecowitt_soil_moisture_116f9");
        snprintf(out->w_lbl[4], sizeof(out->w_lbl[4]), "SLS");
    }
    if (strstr(out->w_id[5], "soil_moisture_2_884b") != NULL) {
        snprintf(out->w_id[5], sizeof(out->w_id[5]), "sensor.ecowitt_soil_moisture_884b");
        snprintf(out->w_lbl[5], sizeof(out->w_lbl[5]), "SLB");
    }
    if (strcmp(out->m_lbl[3], "FIM") == 0) {
        snprintf(out->m_id[3], sizeof(out->m_id[3]), "sensor.cozinha_samsung_oven_tp1x_da_ks_oven_0107x_main_oven_machine_state");
        snprintf(out->m_lbl[3], sizeof(out->m_lbl[3]), "FOR");
        snprintf(out->m_id[4], sizeof(out->m_id[4]), "sensor.placa_estado_da_operacao");
        snprintf(out->m_lbl[4], sizeof(out->m_lbl[4]), "PLA");
        snprintf(out->m_id[5], sizeof(out->m_id[5]), "sensor.shellyplus1pm_a8032abe48d8_temperatura_2");
        snprintf(out->m_lbl[5], sizeof(out->m_lbl[5]), "AGU");
    }
    if (strcmp(out->e_lbl2[5], "I-T") == 0) {
        snprintf(out->e_id2[3], sizeof(out->e_id2[3]), "sensor.hall_energy_meter_consumo_rede_diario_tarifas_fora_de_vazio");
        snprintf(out->e_lbl2[3], sizeof(out->e_lbl2[3]), "CFV");
        snprintf(out->e_id2[4], sizeof(out->e_id2[4]), "sensor.consumo_casa_diario_tarifas_fora_de_vazio");
        snprintf(out->e_lbl2[4], sizeof(out->e_lbl2[4]), "FZV");
        snprintf(out->e_id2[5], sizeof(out->e_id2[5]), "sensor.consumo_total_casa_hoje");
        snprintf(out->e_lbl2[5], sizeof(out->e_lbl2[5]), "HOJ");
    }
    if (strcmp(out->e_lbl[4], "POT") == 0 || strcmp(out->e_lbl[4], "CHG") == 0 || strcmp(out->e_lbl[5], "PVH") == 0) {
        out->e_id[4][0] = '\0'; out->e_lbl[4][0] = '\0';
        out->e_id[5][0] = '\0'; out->e_lbl[5][0] = '\0';
    }
    if (strcmp(out->w_lbl[4], "SLS") == 0) {
        out->w_id[4][0] = '\0'; out->w_lbl[4][0] = '\0';
        out->w_id[5][0] = '\0'; out->w_lbl[5][0] = '\0';
    }
    if (strcmp(out->m_lbl[4], "PLA") == 0) {
        snprintf(out->m_id[4], sizeof(out->m_id[4]), "sensor.shellyplus1pm_a8032abe48d8_temperatura_2");
        snprintf(out->m_lbl[4], sizeof(out->m_lbl[4]), "AGU");
        out->m_id[5][0] = '\0'; out->m_lbl[5][0] = '\0';
    }
    if (strstr(out->m_id2[5], "shelly1l_98cdac1e2ae1") != NULL) {
        snprintf(out->m_id2[5], sizeof(out->m_id2[5]), "sensor.152832117688918_indoor_temperature");
        snprintf(out->m_lbl2[5], sizeof(out->m_lbl2[5]), "KIK");
    }
    fw_ha_config_sanitize(out);   /* migrations wrote bounded strings; re-check */
}

bool fw_ha_config_erase(void) {
    nvs_handle_t h;
    if (nvs_open("ha_cfg", NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t err = nvs_erase_key(h, "cfg");
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) {
        err = nvs_erase_key(h, "cfg2");
        if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    }
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

bool fw_ha_config_save(const fw_ha_config_t *cfg) {
    if (!cfg) return false;
    nvs_handle_t h;
    if (nvs_open("ha_cfg", NVS_READWRITE, &h) != ESP_OK) return false;
    size_t save_sz = offsetof(fw_ha_config_t, e_id2);
    size_t save_sz2 = sizeof(*cfg) - save_sz;
    esp_err_t err = nvs_set_blob(h, "cfg", cfg, save_sz);
    if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        nvs_erase_key(h, "cfg");
        nvs_commit(h);
        err = nvs_set_blob(h, "cfg", cfg, save_sz);
    }
    if (err == ESP_OK) {
        err = nvs_set_blob(h, "cfg2", &cfg->e_id2, save_sz2);
        if (err == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
            nvs_erase_key(h, "cfg2");
            nvs_commit(h);
            err = nvs_set_blob(h, "cfg2", &cfg->e_id2, save_sz2);
        }
    }
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}
