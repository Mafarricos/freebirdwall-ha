/* Quiet-sky rotation logic (fw_quiet.h): migration defaults, group order,
 * readiness skips, Blank, and the Text message default. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fw_quiet.h"

static void all_ready(bool r[FW_QUIET_COUNT]){ for (int i = 0; i < FW_QUIET_COUNT; ++i) r[i] = true; }

int main(void){
    FwQuiet q;
    bool r[FW_QUIET_COUNT];
    all_ready(r);

    /* Migration: nothing stored -> HA + YouTube, no big clock */
    fw_quiet_defaults(&q);
    assert(q.on[FW_QUIET_HA] && q.on[FW_QUIET_YOUTUBE]);
    assert(!q.on[FW_QUIET_MATRIX] && !q.on[FW_QUIET_CLOCK] && !q.on[FW_QUIET_WEATHER]);
    assert(!q.on[FW_QUIET_TEXT] && !q.on[FW_QUIET_DOTS] && !q.on[FW_QUIET_RICKROLL]);
    assert(fw_quiet_next(&q, r, -1) == FW_QUIET_HA);
    assert(fw_quiet_next(&q, r, FW_QUIET_HA) == FW_QUIET_YOUTUBE);
    assert(fw_quiet_next(&q, r, FW_QUIET_YOUTUBE) == FW_QUIET_HA);

    /* Full set rotates in order and wraps */
    for (int i = 0; i < FW_QUIET_COUNT; ++i) q.on[i] = true;
    int after = -1;
    for (int i = 0; i < FW_QUIET_COUNT; ++i) {
        after = fw_quiet_next(&q, r, after);
        assert(after == i);
    }
    assert(fw_quiet_next(&q, r, after) == FW_QUIET_HA);

    /* Not-ready groups are skipped (HA stale, clock unset, weather absent) */
    r[FW_QUIET_HA] = r[FW_QUIET_CLOCK] = r[FW_QUIET_WEATHER] = false;
    assert(fw_quiet_next(&q, r, -1) == FW_QUIET_YOUTUBE);
    assert(fw_quiet_next(&q, r, FW_QUIET_MATRIX) == FW_QUIET_TEXT);

    /* None on, or none ready: Blank */
    for (int i = 0; i < FW_QUIET_COUNT; ++i) q.on[i] = false;
    assert(!fw_quiet_any(&q));
    all_ready(r);
    assert(fw_quiet_next(&q, r, -1) == -1);
    q.on[FW_QUIET_MATRIX] = true;
    r[FW_QUIET_MATRIX] = false;
    assert(fw_quiet_next(&q, r, -1) == -1);

    /* Rickroll alone rotates to itself; stored-before-rickroll sets (the
     * other keys present, quiet_rickroll absent) keep it off, which the
     * config parser expresses as on[] all set except RICKROLL. */
    fw_quiet_defaults(&q);
    q.on[FW_QUIET_HA] = q.on[FW_QUIET_YOUTUBE] = false;
    q.on[FW_QUIET_RICKROLL] = true;
    all_ready(r);
    assert(fw_quiet_next(&q, r, -1) == FW_QUIET_RICKROLL);
    assert(fw_quiet_next(&q, r, FW_QUIET_RICKROLL) == FW_QUIET_RICKROLL);
    for (int i = 0; i < FW_QUIET_COUNT; ++i) q.on[i] = i != FW_QUIET_RICKROLL;
    assert(fw_quiet_next(&q, r, FW_QUIET_DOTS) == FW_QUIET_HA);

    /* Text: empty = default message, stored message wins */
    fw_quiet_defaults(&q);
    assert(!strcmp(fw_quiet_text(&q), "No flights nearby"));
    snprintf(q.text, sizeof q.text, "Volto ja");
    assert(!strcmp(fw_quiet_text(&q), "Volto ja"));

    printf("test_quiet PASS\n");
    return 0;
}
