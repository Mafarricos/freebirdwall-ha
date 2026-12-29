#pragma once
/* Pure formatting for the Home Assistant boards: no ESP-IDF, so the host
 * tests (tests/test_ha_format.c) cover exactly what the panel shows.
 * A board column fits about 10 characters at scale 1 (6 px per glyph in a
 * 64 px half), so values are formatted short: "85%", "1235W", "12.3kWh". */
#include <stdbool.h>
#include <stddef.h>
#include <math.h>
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
           !strcmp(state, "none") || !strcmp(state, "null") ||
           !strcmp(state, "nan") || !strcmp(state, "NaN") ||
           !strcmp(state, "inf") || !strcmp(state, "-inf") ||
           !strcmp(state, "Infinity") || !strcmp(state, "-Infinity");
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
    static const unsigned mdays[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (y < 1970 || y > 9999 || mo < 1 || mo > 12 || h < 0 || h > 23 ||
        mi < 0 || mi > 59 || sec < 0 || sec > 60) return false;
    unsigned dim = mdays[mo - 1] + (mo == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 1u : 0u);
    if (d < 1 || (unsigned)d > dim) return false;
    int64_t epoch = fw_ha_days_from_civil(y, (unsigned)mo, (unsigned)d) * 86400 +
                    h * 3600 + mi * 60 + sec;
    const char *tz = s + n;
    if (*tz == '.') {                        /* fractional seconds */
        tz++;
        if (!(*tz >= '0' && *tz <= '9')) return false;
        while (*tz >= '0' && *tz <= '9') tz++;
    }
    if (*tz == 'Z' || *tz == 'z') {
        tz++;
    } else if (*tz == '+' || *tz == '-') {
        int th = 0, tm = 0, tn = 0;
        if (sscanf(tz + 1, "%2d:%2d%n", &th, &tm, &tn) != 2 || tn != 5 ||
            th < 0 || th > 14 || tm < 0 || tm > 59 || (th == 14 && tm != 0))
            return false;
        epoch -= (*tz == '+' ? 1 : -1) * (th * 3600 + tm * 60);
        tz += 6;
    } else {
        return false;   /* no offset: a naive local time is not an epoch */
    }
    if (*tz) return false;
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


/* True when JSON nesting stays within max_depth. cJSON_Parse recurses per
 * level, so an unbounded body ("[[[[...") overflows the HA task stack;
 * callers check this first. Brackets inside strings do not count. */
static inline bool fw_ha_json_depth_ok(const char *s, int max_depth) {
    if (!s || max_depth < 1) return false;
    int depth = 0;
    char stack[128];
    if (max_depth > (int)sizeof stack) max_depth = (int)sizeof stack;
    bool in_str = false, esc = false;
    for (const char *p = s; *p; ++p) {
        char c = *p;
        if (in_str) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') in_str = false;
            continue;
        }
        if (c == '"') in_str = true;
        else if (c == '[' || c == '{') {
            if (depth >= max_depth) return false;
            stack[depth++] = c;
        } else if (c == ']' || c == '}') {
            if (depth == 0) return false;
            char open = stack[--depth];
            if ((c == ']') != (open == '[')) return false;
        }
    }
    return !in_str && depth == 0;
}

/* Percent-encode a query value (RFC 3986 unreserved pass through). */
static inline bool fw_ha_url_encode(const char *in, char *out, size_t out_sz) {
    static const char hex[] = "0123456789ABCDEF";
    if (!in || !out || !out_sz) return false;
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p; ++p) {
        unsigned char c = *p;
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~';
        if (ok) {
            if (n + 1 >= out_sz) return false;
            out[n++] = (char)c;
        } else {
            if (n + 3 >= out_sz) return false;
            out[n++] = '%'; out[n++] = hex[c >> 4]; out[n++] = hex[c & 15];
        }
    }
    out[n] = '\0';
    return true;
}

/* Freshness for one board, wrap-safe on the 32-bit tick. */
static inline bool fw_ha_board_fresh(uint32_t last_ok_ms, uint32_t now_ms,
                                     uint32_t max_age_ms) {
    return last_ok_ms != 0 && (int32_t)(now_ms - last_ok_ms) >= 0 &&
           (uint32_t)(now_ms - last_ok_ms) < max_age_ms;
}

/* Copy text without splitting a UTF-8 sequence at the cut. */
static inline void fw_ha_copy_text(char *out, size_t out_sz, const char *in) {
    if (!out || !out_sz) return;
    if (!in) { out[0] = '\0'; return; }
    size_t n = strlen(in);
    if (n >= out_sz) {
        n = out_sz - 1;
        while (n > 0 && ((unsigned char)in[n] & 0xC0) == 0x80) n--;
        /* in[n] is now a lead byte whose sequence was cut, or ASCII */
        if (n > 0 && (unsigned char)in[n] >= 0xC0) {
            /* keep it only if the whole sequence fits (it cannot: cut) */
        }
        if ((unsigned char)in[n] >= 0xC0) { /* drop the partial sequence */ }
        else n = out_sz - 1;
        if ((unsigned char)in[n] >= 0x80 && (unsigned char)in[n] < 0xC0) n = 0;
    }
    memcpy(out, in, n);
    out[n] = '\0';
}

/* One HA state (+ unit) as the panel shows it. False when unavailable. */
static inline bool fw_ha_format_value(const char *state, const char *unit,
                                      int64_t now_epoch, char *out, size_t out_sz) {
    if (fw_ha_state_unavailable(state)) return false;
    /* Samsung machine_state and friends, in Portuguese and short. */
    static const struct { const char *from, *to; } words[] = {
        {"run", "LAVAR"}, {"running", "LAVAR"}, {"washing", "LAVAR"},
        {"rinsing", "ENXAG"}, {"rinse", "ENXAG"}, {"spin", "CENTR"},
        {"drying", "SECAR"}, {"pause", "PAUSA"}, {"paused", "PAUSA"},
        {"stop", "PARADA"}, {"stopped", "PARADA"}, {"idle", "PARADA"},
        {"finished", "FIM"}, {"complete", "FIM"}, {"completed", "FIM"},
        {"on", "LIG"}, {"off", "DESL"},
    };
    for (size_t i = 0; i < sizeof words / sizeof words[0]; ++i) {
        const char *a = state, *b = words[i].from;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
            if (ca != cb) break;
            a++; b++;
        }
        if (!*a && !*b) {
            snprintf(out, out_sz, "%s", words[i].to);
            return true;
        }
    }
    /* A completion timestamp counts down; a plain number falls through. */
    if (strchr(state, 'T') && fw_ha_format_remaining(state, now_epoch, out, out_sz))
        return true;
    char *end = NULL;
    /* strtod would also take "nan", "inf" and hex floats ("0x10"): a
     * sensor publishing those is broken, not a number to show. */
    const char *num = state;
    while (*num == ' ' || *num == '\t') num++;
    if (num[0] == '0' && (num[1] == 'x' || num[1] == 'X')) {
        fw_ha_copy_text(out, out_sz, state);
        return true;
    }
    double v = strtod(state, &end);
    while (end && (*end == ' ' || *end == '\t')) end++;
    if (end != state && end && !*end && isfinite(v)) {
        const char *u = unit ? unit : "";
        if (!strcmp(u, "\xc2\xb0" "C")) u = "C";        /* degree sign is a glyph too */
        if (!strcmp(u, "\xc2\xb0" "F")) u = "F";
        double a = v < 0 ? -v : v;
        /* Money keeps its cents: "0.00 €", not "0.0EUR". The € glyph is in
         * the vendor extra table (U+20AC). The ~10-glyph column (label
         * included) leaves about 7 glyphs for the value, so the space
         * before € drops at three digits and cents drop at four. */
        if (!strcmp(u, "EUR") || !strcmp(u, "\xe2\x82\xac")) {
            if (a < 100.0) snprintf(out, out_sz, "%.2f \xe2\x82\xac", v);
            else if (a < 1000.0) snprintf(out, out_sz, "%.2f\xe2\x82\xac", v);
            else if (a < 10000.0) snprintf(out, out_sz, "%.0f \xe2\x82\xac", v);
            else snprintf(out, out_sz, "%.1fk \xe2\x82\xac", v / 1000.0);
            return true;
        }
        /* Keep to the ~10-glyph column: 123456789W -> 123457kW -> 123MW. */
        char scaled[24];
        const char *prefix = "";
        if (a >= 10000000.0) { v /= 1000000.0; a /= 1000000.0; prefix = "M"; }
        else if (a >= 10000.0) { v /= 1000.0; a /= 1000.0; prefix = "k"; }
        int decimals;
        if (a >= 100.0) decimals = 0;
        else if (a >= 10.0) decimals = (!strcmp(u, "%") || !strcmp(u, "W")) ? 0 : 1;
        else decimals = 1;
        snprintf(scaled, sizeof scaled, "%.*f%s%s", decimals, v, prefix, u);
        fw_ha_copy_text(out, out_sz, scaled);
        return true;
    }
    fw_ha_copy_text(out, out_sz, state);                /* text as HA sent it */
    return true;
}

/* "85412" -> "85,4 mil", "1234567" -> "1,23 M". */
static inline bool fw_ha_format_subs(const char *subs, char *out, size_t out_sz) {
    if (!subs || !subs[0]) return false;
    char *end = NULL;
    double v = strtod(subs, &end);
    if (end == subs || (end && *end) || !isfinite(v) || v < 0) return false;
    if (v >= 1000000.0) snprintf(out, out_sz, "%.2f M", v / 1000000.0);
    else if (v >= 1000.0) snprintf(out, out_sz, "%.1f mil", v / 1000.0);
    else snprintf(out, out_sz, "%.0f", v);
    for (char *p = out; *p; ++p) if (*p == '.') *p = ',';
    return true;
}

/* Board header clock, top-right: Portuguese month, day of month and
 * HH:MM (e.g. "DEZ 29 18:11") -- month and day, never the year, at the
 * same 12-glyph width the header always had, so it cannot clip. mon is
 * 0-based as in FwTime; out-of-range values clamp instead of printing
 * garbage. */
static inline void fw_ha_header_clock(char *out, size_t out_sz, int mon,
                                      int mday, int hour, int min) {
    static const char *pt_mon[12] = {"JAN","FEV","MAR","ABR","MAI","JUN",
                                     "JUL","AGO","SET","OUT","NOV","DEZ"};
    int m = (mon >= 0 && mon < 12) ? mon : 0;
    int d = mday < 1 ? 1 : mday > 31 ? 31 : mday;
    int h = hour < 0 ? 0 : hour > 23 ? 23 : hour;
    int mi = min < 0 ? 0 : min > 59 ? 59 : min;
    snprintf(out, out_sz, "%s %02d %02d:%02d", pt_mon[m], d, h, mi);
}

#ifdef __cplusplus
}
#endif
