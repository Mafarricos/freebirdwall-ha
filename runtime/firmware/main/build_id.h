#ifndef FLIGHTWALL_BUILD_ID_H
#define FLIGHTWALL_BUILD_ID_H
/* The firmware build id: "2026.12.27-1035·c28e2f0" -- build date and
 * minute, a middle dot (UTF-8 c2 b7), and the short commit the image was
 * compiled from. CMake stamps it as PROJECT_VER (runtime/firmware/
 * CMakeLists.txt), so it sits in the app description inside the image: the
 * dashboard reads it from the running image (web_update.cpp) and the signed
 * latest.json carries the same string as its "version"
 * (installer/tools/release_update.py reads it back out of the image).
 *
 * It names a build; it does not order builds. Two builds in one minute share
 * the date part and differ only by commit, so OTA newer/rollback keep
 * comparing the description's build time to the second ("built" in the
 * manifest), never this string. fw_build_id_compare therefore compares the
 * build minute only and calls same-minute ids equal.
 *
 * A legacy image (built before this, or without git) has version "1", which
 * is not a build id: callers fall back to showing version + build day. */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define FW_BUILD_ID_BYTES 24   /* 15 + the 2-byte dot + 7 hex, no NUL */

typedef struct {
    int year, month, day, hour, minute;
    char commit[8];            /* 7 lowercase hex + NUL */
} FwBuildId;

static inline bool fw_build_id_digits(const char *id, int at, int count, int *out) {
    int v = 0;
    for (int i = 0; i < count; ++i) {
        char c = id[at + i];
        if (c < '0' || c > '9') return false;
        v = v * 10 + (c - '0');
    }
    *out = v;
    return true;
}

/* Parse and range-check; out may be NULL for a validity check only. */
static inline bool fw_build_id_parse(const char *id, FwBuildId *out) {
    FwBuildId p;
    if (!id || strlen(id) != FW_BUILD_ID_BYTES) return false;
    if (id[4] != '.' || id[7] != '.' || id[10] != '-') return false;
    if ((unsigned char)id[15] != 0xc2 || (unsigned char)id[16] != 0xb7) return false;
    if (!fw_build_id_digits(id, 0, 4, &p.year) || !fw_build_id_digits(id, 5, 2, &p.month) ||
        !fw_build_id_digits(id, 8, 2, &p.day) || !fw_build_id_digits(id, 11, 2, &p.hour) ||
        !fw_build_id_digits(id, 13, 2, &p.minute)) return false;
    if (p.year < 2000 || p.month < 1 || p.month > 12 || p.day < 1 || p.day > 31 ||
        p.hour > 23 || p.minute > 59) return false;
    for (int i = 0; i < 7; ++i) {
        char c = id[17 + i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
        p.commit[i] = c;
    }
    p.commit[7] = '\0';
    if (out) *out = p;
    return true;
}

static inline bool fw_build_id_valid(const char *id) { return fw_build_id_parse(id, NULL); }

/* -1/0/1 by build minute; the commit never orders. An id that does not parse
 * (a legacy "1") sorts before one that does; two unparseable ids are equal. */
static inline int fw_build_id_compare(const char *a, const char *b) {
    FwBuildId pa, pb;
    bool va = fw_build_id_parse(a, &pa), vb = fw_build_id_parse(b, &pb);
    if (!va || !vb) return va == vb ? 0 : va ? 1 : -1;
    const int fa[5] = {pa.year, pa.month, pa.day, pa.hour, pa.minute};
    const int fb[5] = {pb.year, pb.month, pb.day, pb.hour, pb.minute};
    for (int i = 0; i < 5; ++i)
        if (fa[i] != fb[i]) return fa[i] < fb[i] ? -1 : 1;
    return 0;
}

/* Format one id; false (and out untouched beyond a NUL) on bad parts. */
static inline bool fw_build_id_format(char *out, size_t cap, int year, int month, int day,
                                      int hour, int minute, const char *commit) {
    if (!out || cap < FW_BUILD_ID_BYTES + 1 || !commit) return false;
    int n = snprintf(out, cap, "%04d.%02d.%02d-%02d%02d" "·" "%s",
                     year, month, day, hour, minute, commit);
    if (n != FW_BUILD_ID_BYTES || !fw_build_id_valid(out)) {
        out[0] = '\0';
        return false;
    }
    return true;
}
#endif
