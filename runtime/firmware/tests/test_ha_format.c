/* Host tests for the Home Assistant board formatting (main/ha_format.h). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/ha_format.h"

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
    puts("test_ha_format ok");
    return 0;
}
