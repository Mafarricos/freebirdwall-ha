#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char label[16];
    char value[24];
    bool valid;
} fw_ha_item_t;

typedef struct {
    fw_ha_item_t energy[6];
    fw_ha_item_t weather[6];
    fw_ha_item_t machines[6];
    char yt_subs[24];
    bool yt_valid;
    char water_temp[16];
    bool water_valid;
    uint32_t last_ok_ms;
} fw_ha_snapshot_t;

void fw_ha_client_start(void);
void fw_ha_get_snapshot(fw_ha_snapshot_t *out);

#ifdef __cplusplus
}
#endif
