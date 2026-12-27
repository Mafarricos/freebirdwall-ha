#pragma once
/* The wall as a Home Assistant device over MQTT discovery (HA.md "The
 * wall in Home Assistant"). The portable logic is ha_mqtt.h; this is
 * the board half: broker configuration in NVS, the esp-mqtt client,
 * applying HA commands through the same settings path the dashboard
 * uses, and publishing the state document.
 *
 * Off until the owner enables it and fills the broker in on the
 * dashboard's Home Assistant tab (signed in, pairing gate). No broker,
 * user or password is compiled in, and the password is write-only on
 * the dashboard, like the HA token. */
#include <stdbool.h>
#include <stddef.h>
#include "ha_mqtt.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Starts the MQTT task (call once Wi-Fi is online, never in safe mode,
 * as fw_ha_client_start). The task idles while the integration is off
 * or unconfigured, so the default behaviour and heap are unchanged;
 * the esp-mqtt client (buffers + its task, ~10 KiB) exists only while
 * enabled and connecting/connected. */
void fw_ha_mqtt_start(void);

/* Broker configuration (NVS "fw_mqtt"/"cfg"). Load lays a shorter old
 * blob over the defaults; save validates first (fw_mqtt_config_why). */
void fw_ha_mqtt_config_load(FwMqttConfig *out);
bool fw_ha_mqtt_config_save(const FwMqttConfig *cfg);
/* Factory reset: the broker password does not outlive the owner. */
bool fw_ha_mqtt_config_erase(void);
/* The dashboard saved: reconnect with the new configuration. */
void fw_ha_mqtt_config_changed(void);

typedef struct {
    bool enabled;
    bool configured;            /* enabled with a usable broker */
    bool connected;
    char node[24];              /* flightwall_<mac suffix> */
    char detail[64];            /* plain words for the dashboard, pt-PT */
} FwHaMqttStatus;

void fw_ha_mqtt_status(FwHaMqttStatus *out);

#ifdef __cplusplus
}
#endif
