#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char ha_url[96];
    char ha_token[256];
    char yt_channel[48];
    char yt_key[64];
    char e_id[6][80];
    char e_lbl[6][12];
    char w_id[6][80];
    char w_lbl[6][12];
    char m_id[6][80];
    char m_lbl[6][12];
    bool en_energy;
    bool en_weather;
    bool en_machines;
    bool en_youtube;
} fw_ha_config_t;

void fw_ha_config_load(fw_ha_config_t *out);
bool fw_ha_config_save(const fw_ha_config_t *cfg);

#ifdef __cplusplus
}
#endif
