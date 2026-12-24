#pragma once
/* Pure formatting for the Home Assistant boards: no ESP-IDF, so the host
 * tests (tests/test_ha_format.c) cover exactly what the panel shows.
 * A board column fits about 10 characters at scale 1 (6 px per glyph in a
 * 64 px half), so values are formatted short: "85%", "1235W", "12.3kWh". */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline bool fw_ha_state_unavailable(const char *state) {
    return !state || !state[0] || !strcmp(state, "unavailable") ||
           !strcmp(state, "unknown") || !strcmp(state, "None") ||
           !strcmp(state, "none") || !strcmp(state, "null");
}

/* Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm). */
static inline int64_t fw_ha_days_from_civil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (int64_t)era * 146097 + (int64_t)doe - 719468;
}

/* "2026-12-24T01:23:45+00:00" (or ...Z, or a space instead of T) to epoch
 * seconds. Returns false when the text is not an ISO timestamp. */
static inline bool fw_ha_parse_iso8601(const char *s, int64_t *epoch_out) {
    int y, mo, d, h, mi, sec = 0, n = 0;
    if (!s || sscanf(s, "%4d-%2d-%2d%*1[T ]%2d:%2d:%2d%n", &y, &mo, &d, &h, &mi, &sec, &n) != 6)
        return false;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || sec > 60) return false;
    int64_t epoch = fw_ha_days_from_civil(y, (unsigned)mo, (unsigned)d) * 86400 +
                    h * 3600 + mi * 60 + sec;
    const char *tz = s + n;
    if (*tz == '.' ) {                       /* fractional seconds */
        while (*tz >= '0' && *tz <= '9') tz++;
        if (*tz == '.') tz++;
        while (*tz >= '0' && *tz <= '9') tz++;
    }
    if (*tz == '+' || *tz == '-') {
        int th = 0, tm = 0;
        if (sscanf(tz + 1, "%2d:%2d", &th, &tm) >= 1)
            epoch -= (*tz == '+' ? 1 : -1) * (th * 3600 + tm * 60);
    }
    *epoch_out = epoch;
    return true;
}

/* Remaining time until an ISO timestamp, as "1h23" / "45m" / "FIM".
 * Needs the wall clock (now_epoch); without it there is nothing honest
 * to show, so it returns false. */
static inline bool fw_ha_format_remaining(const char *state, int64_t now_epoch,
                                          char *out, size_t out_sz) {
    int64_t when;
    if (now_epoch < 1700000000 || !fw_ha_parse_iso8601(state, &when)) return false;
    int64_t left = when - now_epoch;
    if (left <= 0) snprintf(out, out_sz, "FIM");
    else if (left >= 3600) snprintf(out, out_sz, "%lldh%02lld",
                                    (long long)(left / 3600),
                                    (long long)((left % 3600) / 60));
    else snprintf(out, out_sz, "%lldm", (long long)((left + 59) / 60));
    return true;
}

/* One HA state (+ unit) as the panel shows it. False when unavailable. */
static inline bool fw_ha_format_value(const char *state, const char *unit,
                                      int64_t now_epoch, char *out, size_t out_sz) {
    if (fw_ha_state_unavailable(state)) return false;
    /* Samsung machine_state and friends, in Portuguese and short. */
    static const struct { const char *from, *to; } words[] = {
        {"run", "LAVAR"}, {"running", "LAVAR"}, {"washing", "LAVAR"},
        {"drying", "SECAR"}, {"pause", "PAUSA"}, {"paused", "PAUSA"},
        {"stop", "PARADA"}, {"stopped", "PARADA"}, {"idle", "PARADA"},
        {"finished", "FIM"}, {"complete", "FIM"}, {"completed", "FIM"},
        {"on", "LIG"}, {"off", "DESL"},
    };
    for (size_t i = 0; i < sizeof words / sizeof words[0]; ++i)
        if (!strcmp(state, words[i].from)) {
            snprintf(out, out_sz, "%s", words[i].to);
            return true;
        }
    /* A completion timestamp counts down; a plain number falls through. */
    if (strchr(state, 'T') && fw_ha_format_remaining(state, now_epoch, out, out_sz))
        return true;
    char *end = NULL;
    double v = strtod(state, &end);
    if (end != state && (!*end || !strcmp(end, " "))) {
        const char *u = unit ? unit : "";
        if (!strcmp(u, "\xc2\xb0" "C")) u = "C";        /* degree sign is a glyph too */
        if (!strcmp(u, "\xc2\xb0" "F")) u = "F";
        double a = v < 0 ? -v : v;
        int decimals;
        if (a >= 100.0) decimals = 0;
        else if (a >= 10.0) decimals = (!strcmp(u, "%") || !strcmp(u, "W")) ? 0 : 1;
        else decimals = 1;
        snprintf(out, out_sz, "%.*f%s", decimals, v, u);
        return true;
    }
    snprintf(out, out_sz, "%s", state);                 /* text as HA sent it */
    return true;
}

/* "85412" -> "85,4 mil", "1234567" -> "1,23 M". */
static inline bool fw_ha_format_subs(const char *subs, char *out, size_t out_sz) {
    if (!subs || !subs[0]) return false;
    char *end = NULL;
    double v = strtod(subs, &end);
    if (end == subs) return false;
    if (v >= 1000000.0) snprintf(out, out_sz, "%.2f M", v / 1000000.0);
    else if (v >= 1000.0) snprintf(out, out_sz, "%.1f mil", v / 1000.0);
    else snprintf(out, out_sz, "%.0f", v);
    for (char *p = out; *p; ++p) if (*p == '.') *p = ',';
    return true;
}

#ifdef __cplusplus
}
#endif
