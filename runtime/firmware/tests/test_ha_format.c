/* Host tests for the Home Assistant board formatting (main/ha_format.h). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/ha_format.h"
#include "../main/ha_config.h"
#include "../components/fw_feed/include/fw_quiet.h"
/* CI runs this binary (ci.yml host-tests); the build-id checks ride along
 * until the workflow can name test_build_id itself. */
#define FW_TEST_BUILD_ID_NO_MAIN
#include "test_build_id.c"

static void value(const char *state, const char *unit, const char *want) {
    char out[24];
    assert(fw_ha_format_value(state, unit, 1798000000, out, sizeof out));
    if (strcmp(out, want)) fprintf(stderr, "%s (%s) -> %s, want %s\n", state, unit, out, want);
    assert(!strcmp(out, want));
}

int main(void) {
    /* Numbers, sized for a 10-character column. */
    value("85", "%", "85%");
    value("85.4", "%", "85%");
    value("1234.56", "W", "1235W");
    value("-850.2", "W", "-850W");
    value("12.34", "kWh", "12.3kWh");
    value("123.4", "kWh", "123kWh");
    value("21.56", "\xc2\xb0" "C", "21.6C");
    value("0.0", "mm", "0.0mm");
    /* Money: two decimals, € symbol with space, cents always visible.
     * Reported as "0.0EUR" with no room for the cents. */
    value("0", "EUR", "0.00 \xe2\x82\xac");
    value("0.0", "EUR", "0.00 \xe2\x82\xac");
    value("1.23", "EUR", "1.23 \xe2\x82\xac");
    value("12.34", "EUR", "12.34 \xe2\x82\xac");
    value("99.99", "\xe2\x82\xac", "99.99 \xe2\x82\xac");
    value("-1.23", "EUR", "-1.23 \xe2\x82\xac");
    /* Three digits: cents stay, the space goes, so it fits the column. */
    value("123.45", "EUR", "123.45\xe2\x82\xac");
    value("1234.56", "EUR", "1235 \xe2\x82\xac");
    value("12345.6", "EUR", "12.3k \xe2\x82\xac");
    value("12.3", "km/h", "12.3km/h");
    /* Machine states in Portuguese. */
    value("run", "", "LAVAR");
    value("pause", "", "PAUSA");
    value("stop", "", "PARADA");
    /* Unavailable is not a value. */
    char out[24];
    assert(!fw_ha_format_value("unavailable", "%", 1798000000, out, sizeof out));
    assert(!fw_ha_format_value("unknown", "", 1798000000, out, sizeof out));
    assert(!fw_ha_format_value("", "", 1798000000, out, sizeof out));
    /* Completion timestamps count down (2026-12-24T01:23:45+00:00 is
     * epoch 1798075425; one hour before, 1h00 is left). */
    int64_t epoch;
    assert(fw_ha_parse_iso8601("2026-12-24T01:23:45+00:00", &epoch));
    assert(epoch == 1798075425);
    assert(fw_ha_parse_iso8601("2026-12-24T02:23:45+01:00", &epoch));
    assert(epoch == 1798075425);
    assert(fw_ha_parse_iso8601("2026-12-24T01:23:45.123Z", &epoch));
    assert(epoch == 1798075425);
    assert(!fw_ha_parse_iso8601("45", &epoch));
    assert(fw_ha_format_remaining("2026-12-24T01:23:45+00:00", 1798075425 - 3600,
                                  out, sizeof out));
    assert(!strcmp(out, "1h00"));
    assert(fw_ha_format_remaining("2026-12-24T01:23:45+00:00", 1798075425 - 600,
                                  out, sizeof out));
    assert(!strcmp(out, "10m"));
    assert(fw_ha_format_remaining("2026-12-24T01:23:45+00:00", 1798075425 + 60,
                                  out, sizeof out));
    assert(!strcmp(out, "FIM"));
    /* No wall clock, no countdown. */
    assert(!fw_ha_format_remaining("2026-12-24T01:23:45+00:00", 0, out, sizeof out));
    /* Subscriber counts. */
    assert(fw_ha_format_subs("85412", out, sizeof out) && !strcmp(out, "85,4 mil"));
    assert(fw_ha_format_subs("1234567", out, sizeof out) && !strcmp(out, "1,23 M"));
    assert(fw_ha_format_subs("999", out, sizeof out) && !strcmp(out, "999"));
    assert(!fw_ha_format_subs("", out, sizeof out));
    /* Broken sensors are unavailable, not numbers. */
    assert(!fw_ha_format_value("nan", "W", 1798000000, out, sizeof out));
    assert(!fw_ha_format_value("inf", "W", 1798000000, out, sizeof out));
    value("0x10", "W", "0x10");
    value("123456789", "W", "123MW");
    value("12345", "W", "12kW");
    value("Running", "", "LAVAR");
    value("rinse", "", "ENXAG");
    /* JSON depth guard (cJSON recurses per level). */
    assert(fw_ha_json_depth_ok("[{\"s\":\"x\"}]", 32));
    assert(fw_ha_json_depth_ok("{\"s\":\"[[[[\"}", 32));   /* in a string */
    char deep[128];
    memset(deep, '[', 64); memset(deep + 64, ']', 64); deep[128 - 1] = '\0';
    deep[127] = ']';
    assert(!fw_ha_json_depth_ok(deep, 32));
    assert(!fw_ha_json_depth_ok("[}", 32));
    assert(!fw_ha_json_depth_ok("\"unterminated", 32));
    /* URL encoding: no query injection through the channel id. */
    char enc[64];
    assert(fw_ha_url_encode("UCabc-123_~", enc, sizeof enc) && !strcmp(enc, "UCabc-123_~"));
    assert(fw_ha_url_encode("a&part=snippet b", enc, sizeof enc) &&
           !strcmp(enc, "a%26part%3Dsnippet%20b"));
    assert(!fw_ha_url_encode("abcdef", enc, 4));
    /* Per-board freshness, including tick wrap. */
    assert(fw_ha_board_fresh(1000, 2000, 300000));
    assert(!fw_ha_board_fresh(1000, 1000 + 300000, 300000));
    assert(!fw_ha_board_fresh(0, 2000, 300000));
    assert(fw_ha_board_fresh(0xFFFFFF00u, 0x100u, 300000));
    /* ISO: real calendar dates and a mandatory offset. */
    assert(!fw_ha_parse_iso8601("2026-02-31T01:00:00Z", &epoch));
    assert(!fw_ha_parse_iso8601("2026-12-24T01:23:45", &epoch));
    assert(!fw_ha_parse_iso8601("2026-12-24T01:23:45+99:99", &epoch));
    /* Config sanitize: a blob full of 0xFF cannot walk out of the struct. */
    fw_ha_config_t cfg;
    memset(&cfg, 0xFF, sizeof cfg);
    fw_ha_config_sanitize(&cfg);
    assert(strlen(cfg.ha_url) == sizeof cfg.ha_url - 1);
    assert(strlen(cfg.ha_token) == sizeof cfg.ha_token - 1);
    assert(strlen(cfg.e_id[5]) == sizeof cfg.e_id[5] - 1);
    assert(strlen(cfg.e_id2[5]) == sizeof cfg.e_id2[5] - 1);
    assert(strlen(cfg.m_lbl2[5]) == sizeof cfg.m_lbl2[5] - 1);
    assert(cfg.en_energy == true && cfg.en_youtube == true && cfg.en_flights == true);
    memset(&cfg, 0, sizeof cfg);
    strcpy(cfg.ha_url, "http://192.168.1.35:8123///");
    fw_ha_config_sanitize(&cfg);
    assert(!strcmp(cfg.ha_url, "http://192.168.1.35:8123"));
    /* UTF-8 is not split at the cut. */
    char small[5];
    fw_ha_copy_text(small, sizeof small, "abc\xc3\xa9x");
    assert(strlen(small) == 3 && !strcmp(small, "abc"));
    /* Quiet-sky migration/rotation, incl. Rickroll (default off): settings
     * stored before quiet_* keep HA + YouTube; a set stored before
     * quiet_rickroll existed keeps Rickroll off; ticking only Rickroll
     * rotates to itself. Frame rendering is in tests/test_rickroll.c. */
    {
        FwQuiet q; bool ready[FW_QUIET_COUNT];
        for (int i = 0; i < FW_QUIET_COUNT; ++i) ready[i] = true;
        fw_quiet_defaults(&q);
        assert(q.on[FW_QUIET_HA] && q.on[FW_QUIET_YOUTUBE] && !q.on[FW_QUIET_RICKROLL]);
        assert(fw_quiet_next(&q, ready, -1) == FW_QUIET_HA);
        for (int i = 0; i < FW_QUIET_COUNT; ++i) q.on[i] = i != FW_QUIET_RICKROLL;
        assert(fw_quiet_next(&q, ready, FW_QUIET_DOTS) == FW_QUIET_HA);
        for (int i = 0; i < FW_QUIET_COUNT; ++i) q.on[i] = i == FW_QUIET_RICKROLL;
        assert(fw_quiet_next(&q, ready, -1) == FW_QUIET_RICKROLL);
        assert(fw_quiet_next(&q, ready, FW_QUIET_RICKROLL) == FW_QUIET_RICKROLL);
    }
    /* Board header clock: month and day, never the year, same width. */
    {
        char hb[20];
        fw_ha_header_clock(hb, sizeof hb, 11, 29, 18, 11);
        assert(!strcmp(hb, "DEZ 29 18:11") && strlen(hb) == 12);
        fw_ha_header_clock(hb, sizeof hb, 0, 1, 0, 0);
        assert(!strcmp(hb, "JAN 01 00:00"));
        fw_ha_header_clock(hb, sizeof hb, 11, 31, 23, 59);
        assert(!strcmp(hb, "DEZ 31 23:59"));
        fw_ha_header_clock(hb, sizeof hb, 1, 9, 9, 5);
        assert(!strcmp(hb, "FEV 09 09:05"));
        fw_ha_header_clock(hb, sizeof hb, 12, 32, 24, 60);
        assert(!strcmp(hb, "JAN 31 23:59"));
    }
    assert(!fw_test_build_id());
    puts("test_ha_format ok");
    return 0;
}
