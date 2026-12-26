#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Stored as one NVS blob ("ha_cfg"/"cfg"). New fields go at the end:
 * fw_ha_config_load() lays a shorter old blob over the defaults, so a
 * saved token survives a firmware that knows more fields. */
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
    char water_id[80];          /* shown on the Energia board's title line */
    char water_lbl[12];
    char e_id2[6][80];          /* extra 6 slots for 6x2 layout */
    char e_lbl2[6][12];
    char w_id2[6][80];
    char w_lbl2[6][12];
    char m_id2[6][80];
    char m_lbl2[6][12];
    bool en_flights;
    uint16_t dwell_s;
} fw_ha_config_t;

void fw_ha_config_load(fw_ha_config_t *out);
bool fw_ha_config_save(const fw_ha_config_t *cfg);
/* Factory reset: the HA token and YouTube key do not outlive the owner. */
bool fw_ha_config_erase(void);

#ifdef __cplusplus
}
#endif
