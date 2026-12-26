#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char label[16];
    char value[24];             /* already formatted for the panel */
    bool valid;
} fw_ha_item_t;

enum { FW_HA_ENERGY = 0, FW_HA_GARDEN, FW_HA_MACHINES, FW_HA_YOUTUBE, FW_HA_BOARDS };

typedef struct {
    fw_ha_item_t energy[12];
    fw_ha_item_t weather[12];    /* the Jardim board */
    fw_ha_item_t machines[12];
    bool board_valid[FW_HA_BOARDS]; /* enabled and at least one value */
    char yt_subs[24];           /* formatted, e.g. "85,4 mil" */
    bool yt_valid;
    char water_temp[24];        /* formatted, e.g. "55.5C" */
    char water_lbl[12];
    bool water_valid;
    uint32_t last_ok_ms;        /* tick ms of the last successful fetch (any board) */
    uint32_t board_last_ok_ms[FW_HA_BOARDS]; /* per board: staleness is per board */
} fw_ha_snapshot_t;

void fw_ha_client_start(void);
void fw_ha_get_snapshot(fw_ha_snapshot_t *out);
/* A board is worth showing when it has values and they are not stale
 * (a failed cycle keeps the last values, but not forever). */
bool fw_ha_board_ready(const fw_ha_snapshot_t *snap, int board, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
