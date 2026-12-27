/* Host tests for the build id (main/build_id.h): format, parse, compare.
 * Also included by test_ha_format.c, the one host binary CI runs, so these
 * checks run there without a workflow change. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/build_id.h"

static int fw_test_build_id(void) {
    char id[33];
    FwBuildId p;

    /* Format: the exact shape the dashboard and latest.json show. */
    assert(fw_build_id_format(id, sizeof id, 2026, 12, 27, 10, 35, "c28e2f0"));
    assert(!strcmp(id, "2026.12.27-1035·c28e2f0"));
    assert(strlen(id) == FW_BUILD_ID_BYTES);
    assert(!fw_build_id_format(id, sizeof id, 2026, 13, 27, 10, 35, "c28e2f0"));
    assert(!fw_build_id_format(id, sizeof id, 2026, 12, 27, 24, 35, "c28e2f0"));
    assert(!fw_build_id_format(id, sizeof id, 2026, 12, 27, 10, 35, "C28E2F0"));
    assert(!fw_build_id_format(id, sizeof id, 2026, 12, 27, 10, 35, "c28e2f"));
    assert(!fw_build_id_format(id, 10, 2026, 12, 27, 10, 35, "c28e2f0"));

    /* Parse: fields back out; legacy and malformed versions refused. */
    assert(fw_build_id_parse("2026.12.27-1035·c28e2f0", &p));
    assert(p.year == 2026 && p.month == 12 && p.day == 27 && p.hour == 10 && p.minute == 35);
    assert(!strcmp(p.commit, "c28e2f0"));
    assert(fw_build_id_valid("2027.01.01-0000·0000000"));
    assert(!fw_build_id_valid("1"));                              /* legacy */
    assert(!fw_build_id_valid(""));
    assert(!fw_build_id_valid(NULL));
    assert(!fw_build_id_valid("2026.12.27-1035-c28e2f0"));        /* ASCII dash, not the dot */
    assert(!fw_build_id_valid("2026.12.27-1035·c28e2f"));   /* short commit */
    assert(!fw_build_id_valid("2026.12.27-1035·c28e2f00")); /* long commit */
    assert(!fw_build_id_valid("2026.00.27-1035·c28e2f0"));
    assert(!fw_build_id_valid("2026.12.32-1035·c28e2f0"));
    assert(!fw_build_id_valid("2026.12.27-1060·c28e2f0"));
    assert(!fw_build_id_valid("1999.12.27-1035·c28e2f0"));

    /* Compare: build minute only; the commit never orders, so two builds in
     * one minute are equal here and OTA decides by "built" seconds. */
    assert(fw_build_id_compare("2026.12.27-1035·c28e2f0", "2026.12.27-1036·aaaaaaa") < 0);
    assert(fw_build_id_compare("2026.12.28-0000·aaaaaaa", "2026.12.27-2359·fffffff") > 0);
    assert(fw_build_id_compare("2027.01.01-0000·aaaaaaa", "2026.12.31-2359·aaaaaaa") > 0);
    assert(fw_build_id_compare("2026.12.27-1035·c28e2f0", "2026.12.27-1035·aaaaaaa") == 0);
    assert(fw_build_id_compare("2026.12.27-1035·c28e2f0", "2026.12.27-1035·c28e2f0") == 0);
    assert(fw_build_id_compare("1", "2026.12.27-1035·c28e2f0") < 0);
    assert(fw_build_id_compare("2026.12.27-1035·c28e2f0", "1") > 0);
    assert(fw_build_id_compare("1", "1") == 0);
    return 0;
}

#ifndef FW_TEST_BUILD_ID_NO_MAIN
int main(void) {
    int rc = fw_test_build_id();
    if (!rc) puts("test_build_id ok");
    return rc;
}
#endif
