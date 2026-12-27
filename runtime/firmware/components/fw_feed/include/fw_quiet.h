/* Quiet-sky rotation (owned_config.quiet_*): which groups show when no
 * flights are nearby. Pure logic, host-tested in tests/test_quiet.c. */
#ifndef FW_QUIET_H
#define FW_QUIET_H
#include <stdbool.h>
#include <stddef.h>

enum {
    FW_QUIET_HA = 0, FW_QUIET_YOUTUBE, FW_QUIET_MATRIX, FW_QUIET_CLOCK,
    FW_QUIET_WEATHER, FW_QUIET_TEXT, FW_QUIET_DOTS, FW_QUIET_RICKROLL,
    FW_QUIET_COUNT
};

typedef struct {
    bool on[FW_QUIET_COUNT];
    char text[64];              /* owned_config.quiet_text; "" = default */
} FwQuiet;

/* Migration default: settings stored before quiet_* existed keep the
 * behaviour the wall had — HA boards and YouTube rotate, no big clock. */
static inline void fw_quiet_defaults(FwQuiet *q){
    for (int i = 0; i < FW_QUIET_COUNT; ++i) q->on[i] = false;
    q->on[FW_QUIET_HA] = true;
    q->on[FW_QUIET_YOUTUBE] = true;
    q->text[0] = '\0';
}

static inline bool fw_quiet_any(const FwQuiet *q){
    for (int i = 0; i < FW_QUIET_COUNT; ++i) if (q->on[i]) return true;
    return false;
}

/* Next group after `after` (-1 to start) that is switched on and ready
 * (ready[i] false skips, e.g. HA with no fresh data); -1 = Blank. */
static inline int fw_quiet_next(const FwQuiet *q, const bool ready[FW_QUIET_COUNT], int after){
    for (int k = 1; k <= FW_QUIET_COUNT; ++k) {
        int i = (after + k) % FW_QUIET_COUNT;
        if (i < 0) i += FW_QUIET_COUNT;
        if (q->on[i] && ready[i]) return i;
    }
    return -1;
}

static inline const char *fw_quiet_text(const FwQuiet *q){
    return q->text[0] ? q->text : "No flights nearby";
}

#endif
