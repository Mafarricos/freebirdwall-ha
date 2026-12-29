/* Host tests for the wall-as-HA-device MQTT logic (main/ha_mqtt.h):
 * configuration validation and defaults, discovery payloads for every
 * entity, the state document, command -> settings edits (including the
 * quiet migration rule), and the reconnect backoff. JSON shape is
 * checked by eye here and parsed for real in the PR notes; the firmware
 * build and a broker run are the integration proof. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/ha_mqtt.h"

static bool contains(const char *s, const char *sub) { return strstr(s, sub) != NULL; }

static void test_config(void) {
    FwMqttConfig c;
    fw_mqtt_config_defaults(&c);
    /* Off until configured: nothing personal compiled in. */
    assert(!c.enabled && !c.host[0] && !c.user[0] && !c.pass[0]);
    assert(c.port == 1883);
    assert(!strcmp(c.prefix, "homeassistant") && !strcmp(c.name, "FlightWall"));
    assert(!fw_mqtt_config_usable(&c));
    assert(!fw_mqtt_config_why(&c));            /* disabled may be incomplete */

    c.enabled = true;
    assert(fw_mqtt_config_why(&c));             /* enabled needs a broker */
    snprintf(c.host, sizeof c.host, "192.168.1.35");
    assert(fw_mqtt_config_usable(&c));
    snprintf(c.host, sizeof c.host, "mqtt://192.168.1.35");
    assert(fw_mqtt_config_why(&c));             /* no scheme: host only */
    snprintf(c.host, sizeof c.host, "broker.local");
    assert(fw_mqtt_config_usable(&c));
    c.port = 0;
    assert(fw_mqtt_config_why(&c));
    c.port = 8883;
    snprintf(c.prefix, sizeof c.prefix, "homeassistant/#");
    assert(fw_mqtt_config_why(&c));             /* no wildcards */
    snprintf(c.prefix, sizeof c.prefix, "/homeassistant");
    assert(fw_mqtt_config_why(&c));
    snprintf(c.prefix, sizeof c.prefix, "ha/discovery");
    assert(fw_mqtt_config_usable(&c));
    snprintf(c.pass, sizeof c.pass, "segredo");
    assert(fw_mqtt_config_why(&c));             /* password needs a user */
    snprintf(c.user, sizeof c.user, "parede");
    assert(fw_mqtt_config_usable(&c));

    assert(fw_mqtt_host_ok("a") && fw_mqtt_host_ok("nas-1.home"));
    assert(!fw_mqtt_host_ok("") && !fw_mqtt_host_ok("-x") && !fw_mqtt_host_ok("x..y"));
    assert(!fw_mqtt_host_ok("ho st") && !fw_mqtt_host_ok("host:1883"));

    /* A corrupt blob is terminated before any use. */
    memset(&c, 0xFF, sizeof c);
    fw_mqtt_config_sanitize(&c);
    assert(c.enabled == true);
    assert(strlen(c.host) == sizeof c.host - 1);
    assert(strlen(c.pass) == sizeof c.pass - 1);
}

static void test_backoff(void) {
    assert(fw_mqtt_backoff_ms(0) == 5000);
    assert(fw_mqtt_backoff_ms(1) == 10000);
    assert(fw_mqtt_backoff_ms(2) == 20000);
    assert(fw_mqtt_backoff_ms(5) == 160000);
    assert(fw_mqtt_backoff_ms(6) == 300000);    /* ceiling */
    assert(fw_mqtt_backoff_ms(1000) == 300000);
    /* Backoff reset is earned only by a stable connection: a
     * connect-then-die loop must keep growing the delay. */
    assert(!fw_mqtt_connection_stable(0, 1000000));
    assert(!fw_mqtt_connection_stable(1000, 1000));
    assert(!fw_mqtt_connection_stable(1000, 1000 + FW_MQTT_STABLE_MS - 1));
    assert(fw_mqtt_connection_stable(1000, 1000 + FW_MQTT_STABLE_MS));
    assert(fw_mqtt_connection_stable(0xfffff000u, 0xfffff000u + FW_MQTT_STABLE_MS)); /* wrap */
}

static void test_discovery(void) {
    char topic[128], payload[1024];
    /* Every entity: unique key, payload fits the MQTT out buffer the
     * board half gives it (1024), device block and availability set. */
    for (size_t i = 0; i < FW_MQTT_ENTITY_COUNT; i++) {
        const FwMqttEntity *e = &FW_MQTT_ENTITIES[i];
        for (size_t k = i + 1; k < FW_MQTT_ENTITY_COUNT; k++)
            assert(strcmp(e->key, FW_MQTT_ENTITIES[k].key));
        int n = fw_mqtt_discovery(e, "flightwall_a1b2c3", "FlightWall", "v1",
                                  "http://192.168.1.50:8080/", payload, sizeof payload);
        assert(n > 0 && n < 1024);
        assert(payload[0] == '{' && payload[n - 1] == '}');
        assert(contains(payload, "\"identifiers\":[\"flightwall_a1b2c3\"]"));
        assert(contains(payload, "\"availability_topic\":\"flightwall/flightwall_a1b2c3/availability\""));
        assert(contains(payload, "\"state_topic\":\"flightwall/flightwall_a1b2c3/state\""));
        char uid[96];
        snprintf(uid, sizeof uid, "\"unique_id\":\"flightwall_a1b2c3_%s\"", e->key);
        assert(contains(payload, uid));
        if (e->command) {
            char cmd[96];
            snprintf(cmd, sizeof cmd, "\"command_topic\":\"flightwall/flightwall_a1b2c3/set/%s\"", e->key);
            assert(contains(payload, cmd));
        } else {
            assert(!contains(payload, "command_topic"));
        }
        assert(fw_mqtt_discovery_topic(topic, sizeof topic, "homeassistant", e,
                                       "flightwall_a1b2c3") > 0);
        char want[128];
        snprintf(want, sizeof want, "homeassistant/%s/flightwall_a1b2c3/%s/config",
                 e->component, e->key);
        assert(!strcmp(topic, want));
    }
    /* The requested controls are all there. */
    const char *want_keys[] = {"brightness", "dwell", "quiet_ha", "quiet_youtube",
                               "quiet_matrix", "quiet_rickroll", "quiet_clock", "quiet_weather",
                               "quiet_text_on", "quiet_dots", "quiet_text", "auto_update",
                               "board_energia", "board_jardim", "board_maquinas",
                               "screen", "nearest_flight", "game", "game_score",
                               "firmware", "uptime", "wifi_rssi", "update_available"};
    for (size_t i = 0; i < sizeof want_keys / sizeof want_keys[0]; i++) {
        bool found = false;
        for (size_t k = 0; k < FW_MQTT_ENTITY_COUNT; k++)
            if (!strcmp(FW_MQTT_ENTITIES[k].key, want_keys[i])) found = true;
        assert(found);
    }
    /* Spot-check the special payloads. */
    for (size_t i = 0; i < FW_MQTT_ENTITY_COUNT; i++) {
        const FwMqttEntity *e = &FW_MQTT_ENTITIES[i];
        fw_mqtt_discovery(e, "flightwall_a1b2c3", "Parede \"sala\"", "", "",
                          payload, sizeof payload);
        assert(contains(payload, "Parede \\\"sala\\\""));   /* name escaped */
        assert(!contains(payload, "configuration_url"));    /* none given */
        if (!strcmp(e->key, "brightness"))
            assert(contains(payload, "\"min\":1,\"max\":100"));
        if (!strcmp(e->key, "dwell"))
            assert(contains(payload, "\"options\":[\"2\",\"3\",\"5\",\"10\",\"20\",\"30\"]"));
        if (!strcmp(e->key, "quiet_text"))
            assert(contains(payload, "\"max\":63"));
        if (!strcmp(e->key, "screen"))
            assert(contains(payload, "\"device_class\":\"enum\"") &&
                   contains(payload, "\"energia\"") && contains(payload, "\"blank\""));
        if (!strcmp(e->key, "nearest_flight"))
            assert(contains(payload, "value_json.nearest_flight or none") &&
                   contains(payload, "nearest_attrs"));
    }
    /* Too small a buffer is refused, never truncated into bad JSON. */
    char tiny[32];
    assert(fw_mqtt_discovery(&FW_MQTT_ENTITIES[0], "flightwall_a1b2c3", "FlightWall",
                             "v1", "", tiny, sizeof tiny) == -1);
}

static void test_state(void) {
    FwMqttState s;
    char json[1024];
    memset(&s, 0, sizeof s);
    s.display_on = true;
    s.brightness = 15;
    s.dwell_s = 10;
    s.quiet[0] = s.quiet[1] = true;             /* migration default */
    snprintf(s.quiet_text, sizeof s.quiet_text, "Volto ja \"cedo\"");
    s.board[0] = s.board[1] = s.board[2] = true;
    snprintf(s.screen, sizeof s.screen, "energia");
    snprintf(s.nearest_flight, sizeof s.nearest_flight, "TAP123");
    snprintf(s.nearest_route, sizeof s.nearest_route, "LIS-OPO");
    snprintf(s.nearest_airline, sizeof s.nearest_airline, "TAP");
    s.nearest_alt_m = 3000;
    s.nearest_speed_kmh = 450;
    s.flights = 3;
    snprintf(s.game, sizeof s.game, "none");
    snprintf(s.firmware, sizeof s.firmware, "freebirdwall-abc");
    s.uptime_min = 61;
    s.wifi_rssi = -55;
    s.free_heap_kib = 30;
    int n = fw_mqtt_state_json(&s, json, sizeof json);
    assert(n > 0 && n < 1024);
    assert(contains(json, "\"display_on\":\"ON\""));
    assert(contains(json, "\"brightness\":15"));
    assert(contains(json, "\"dwell\":\"10\""));
    assert(contains(json, "\"quiet_ha\":\"ON\"") && contains(json, "\"quiet_matrix\":\"OFF\"") &&
           contains(json, "\"quiet_rickroll\":\"OFF\""));
    assert(contains(json, "\"quiet_text\":\"Volto ja \\\"cedo\\\"\""));
    assert(contains(json, "\"board_energia\":\"ON\"") && contains(json, "\"board_youtube\":\"OFF\""));
    assert(contains(json, "\"auto_update\":\"OFF\""));
    assert(contains(json, "\"screen\":\"energia\""));
    assert(contains(json, "\"nearest_flight\":\"TAP123\""));
    assert(contains(json, "\"nearest_attrs\":{\"route\":\"LIS-OPO\""));
    assert(contains(json, "\"altitude_m\":3000") && contains(json, "\"speed_kmh\":450"));
    assert(contains(json, "\"flights\":3") && contains(json, "\"game\":\"none\""));
    assert(contains(json, "\"uptime\":61") && contains(json, "\"wifi_rssi\":-55"));
    assert(contains(json, "\"update_available\":\"OFF\""));

    /* No flight nearby: empty callsign (unknown in HA), null numbers. */
    s.nearest_flight[0] = s.nearest_route[0] = s.nearest_airline[0] = '\0';
    s.nearest_alt_m = s.nearest_speed_kmh = -1;
    assert(fw_mqtt_state_json(&s, json, sizeof json) > 0);
    assert(contains(json, "\"nearest_flight\":\"\""));
    assert(contains(json, "\"altitude_m\":null"));

    char tiny[64];
    assert(fw_mqtt_state_json(&s, tiny, sizeof tiny) == -1);

    /* Diagnostics jitter alone is not a change: the hash copy zeroes
     * uptime/RSSI/free heap, so two states differing only there hash
     * the same document and do not republish (ha_mqtt.h). */
    FwMqttState a = s, b = s;
    char ja[1024], jb[1024];
    b.uptime_min += 5;
    b.wifi_rssi = -71;
    b.free_heap_kib = 12;
    fw_mqtt_state_for_hash(&a);
    fw_mqtt_state_for_hash(&b);
    assert(fw_mqtt_state_json(&a, ja, sizeof ja) > 0);
    assert(fw_mqtt_state_json(&b, jb, sizeof jb) > 0);
    assert(!strcmp(ja, jb));
    b.brightness = 16;                  /* a real change still differs */
    assert(fw_mqtt_state_json(&b, jb, sizeof jb) > 0);
    assert(strcmp(ja, jb));
}

static void test_commands(void) {
    bool quiet[FW_MQTT_QUIET_COUNT] = {true, true, false, false, false, false, false, false};
    char edit[256];
    int board = -1;
    bool on = false;

    assert(fw_mqtt_command("brightness", "40", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);
    assert(!strcmp(edit, "{\"display_config\":{\"brightness_percent\":40}}"));
    assert(fw_mqtt_command("brightness", "0", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);
    assert(fw_mqtt_command("brightness", "101", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);
    assert(fw_mqtt_command("brightness", "40%", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);

    assert(fw_mqtt_command("dwell", "10", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);
    assert(contains(edit, "\"flight_display_seconds\":10"));
    assert(fw_mqtt_command("dwell", "7", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);                   /* not a value the wall takes */

    assert(fw_mqtt_command("display_on", "OFF", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);
    assert(contains(edit, "\"display_enabled\":false"));
    assert(fw_mqtt_command("auto_update", "ON", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);
    assert(contains(edit, "\"auto_update\":true"));
    assert(fw_mqtt_command("auto_update", "on", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);

    /* Quiet: toggling Matrix on writes all eight keys with the current
     * effective set, so HA + YouTube (the migration default) stay on. */
    assert(fw_mqtt_command("quiet_matrix", "ON", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);
    assert(contains(edit, "\"quiet_ha\":true") && contains(edit, "\"quiet_youtube\":true"));
    assert(contains(edit, "\"quiet_matrix\":true") && contains(edit, "\"quiet_clock\":false"));
    assert(contains(edit, "\"quiet_show_text\":false"));   /* owned key name */
    assert(fw_mqtt_command("quiet_text_on", "ON", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);
    assert(contains(edit, "\"quiet_show_text\":true"));
    assert(fw_mqtt_command("quiet_rickroll", "ON", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);
    assert(contains(edit, "\"quiet_rickroll\":true") && contains(edit, "\"quiet_ha\":true"));

    assert(fw_mqtt_command("quiet_text", "Ola \"parede\"", quiet, edit, sizeof edit,
                           &board, &on) == FW_MQTT_CMD_SETTINGS);
    assert(contains(edit, "\"quiet_text\":\"Ola \\\"parede\\\"\""));
    assert(fw_mqtt_command("quiet_text", "", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_SETTINGS);               /* empty = default message */
    char long_text[80];
    memset(long_text, 'a', sizeof long_text - 1);
    long_text[sizeof long_text - 1] = '\0';
    assert(fw_mqtt_command("quiet_text", long_text, quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);

    assert(fw_mqtt_command("board_jardim", "OFF", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_BOARD);
    assert(board == 1 && on == false);
    assert(fw_mqtt_command("board_energia", "ON", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_BOARD);
    assert(board == 0 && on == true);

    /* Sensors and unknown keys take no commands. */
    assert(fw_mqtt_command("screen", "flights", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);
    assert(fw_mqtt_command("nope", "ON", quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);
    assert(fw_mqtt_command("brightness", NULL, quiet, edit, sizeof edit, &board, &on) ==
           FW_MQTT_CMD_NONE);
}

int main(void) {
    test_config();
    test_backoff();
    test_discovery();
    test_state();
    test_commands();
    printf("test_ha_mqtt PASS (%zu entities)\n", FW_MQTT_ENTITY_COUNT);
    return 0;
}
