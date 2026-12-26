#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Stored as two NVS blobs ("ha_cfg"/"cfg" up to e_id2, "cfg2" for the
 * extra 12-slot fields and after). New fields go at the end:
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

/* Force every string NUL-terminated and the booleans to 0/1, and strip
 * trailing '/' from ha_url (bounded). A corrupt or layout-shifted NVS
 * blob must never make a later strlen/snprintf walk out of the struct.
 * Pure: host tests cover it (tests/test_ha_format.c). */
static inline void fw_ha_config_sanitize(fw_ha_config_t *c) {
    if (!c) return;
#define FW_HA_TERM(f) (c->f[sizeof(c->f) - 1] = '\0')
    FW_HA_TERM(ha_url); FW_HA_TERM(ha_token);
    FW_HA_TERM(yt_channel); FW_HA_TERM(yt_key);
    FW_HA_TERM(water_id); FW_HA_TERM(water_lbl);
    for (int i = 0; i < 6; i++) {
        FW_HA_TERM(e_id[i]); FW_HA_TERM(e_lbl[i]);
        FW_HA_TERM(w_id[i]); FW_HA_TERM(w_lbl[i]);
        FW_HA_TERM(m_id[i]); FW_HA_TERM(m_lbl[i]);
        FW_HA_TERM(e_id2[i]); FW_HA_TERM(e_lbl2[i]);
        FW_HA_TERM(w_id2[i]); FW_HA_TERM(w_lbl2[i]);
        FW_HA_TERM(m_id2[i]); FW_HA_TERM(m_lbl2[i]);
    }
#undef FW_HA_TERM
    c->en_energy = !!c->en_energy;
    c->en_weather = !!c->en_weather;
    c->en_machines = !!c->en_machines;
    c->en_youtube = !!c->en_youtube;
    c->en_flights = !!c->en_flights;
    size_t n = strlen(c->ha_url);   /* terminated above: bounded */
    while (n > 0 && c->ha_url[n - 1] == '/') c->ha_url[--n] = '\0';
}

void fw_ha_config_load(fw_ha_config_t *out);
bool fw_ha_config_save(const fw_ha_config_t *cfg);
/* Factory reset: the HA token and YouTube key do not outlive the owner. */
bool fw_ha_config_erase(void);

#ifdef __cplusplus
}
#endif
