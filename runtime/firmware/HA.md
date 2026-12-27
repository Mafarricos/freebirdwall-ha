# Home Assistant boards and the YouTube counter

Four extra boards on the panel — **Energia**, **Jardim**, **Máquinas**
(12 entities each, 2 columns × 6 rows; amber labels, white values) and a **YouTube** subscriber
counter — fed from Home Assistant and the YouTube Data API. This is a
personal addition on top of [FreeBirdWall](https://github.com/MrSco/freebirdwall)
by MrSco (see the README for credits); the entity defaults in
`main/ha_config.cpp` are one house's, not a product default.

Status: compiled, host-tested and built in CI, but **not yet validated
on a real panel**.

## How they show

- Between flights, a break shows the weather (when on), then the clock
  (when on), then **one** HA board, rotating Energia → Jardim →
  Máquinas → YouTube, each for a flight's time (at least 6 s). The
  flights keep most of the wall.
- With no flights, enabled HA boards rotate continuously, each for the
  configured dwell (at least 3 s, default 10 s).
- A board shows only when it is enabled, has at least one value, and
  HA answered *for that board* within the last five minutes (staleness
  is per board). A failed poll keeps the last values; an entity HA
  reports `unavailable`/`unknown` is cleared at once. The subscriber
  count expires after an hour without a successful fetch.

## Data

`main/ha_client.cpp` polls every 20 s, backing off to 5 min while HA
keeps failing (auth failure goes straight there; the per-entity fallback
is skipped for unreachable/auth/rate-limited answers). Answers are
capped (4 KiB template/YouTube, 8 KiB single state), grown on demand,
bounded by an 8 s total deadline, and depth-checked before `cJSON`
parses them. One `POST /api/template`
renders every entity's state and `unit_of_measurement` (up to 37 entities:
12 per board plus the water temperature); if that
request fails, it falls back to per-entity `GET /api/states/<id>`.
Values are formatted for a 10-glyph column in `main/ha_format.h`
(host-tested by `tests/test_ha_format.c`): `85%`, `1235W`, `-850W`
(green, injecting), `12.3kWh`, machine states in Portuguese
(`LAVAR`/`PAUSA`/`PARADA`, oven/plate as `LIGADA`/`PARADA`), and Samsung `completion_time` timestamps
counted down (`1h23`, `45m`, `FIM`) once the wall clock is synced.

YouTube is polled every ~15 minutes by the clock (immediately when
enabled or the channel/key changes, which also drops the old count;
retried in a minute until the wall clock syncs for TLS) (`channels?part=statistics`, the
key in an `X-goog-api-key` header, TLS verified against the ESP-IDF
certificate bundle) and shown as `85,4 mil`.

## Configuration and secrets

The dashboard's **Home Assistant** and **YouTube** tabs (signed in
only) edit the HA URL, the boards' entities and labels, the water
entity, and the YouTube channel.
`GET /api/ha` is behind the same pairing gate as every settings route
and never returns the HA token or the YouTube key — only whether they
are set and their last four characters. Saving with an empty secret
field keeps the saved secret; `null` clears it. Config lives in the
`ha_cfg` NVS namespace (`cfg` blob for the first fields, `cfg2` for the
extra six slots per board), written only when the owner saves, and the
factory reset erases it with the rest of the owner's data.

The HA token is a long-lived access token: it grants whatever its HA
user can do, and over plain `http://` on the LAN it travels in clear.
A dedicated HA user for the wall keeps the blast radius small.

## Limits

- The HA task starts only once Wi-Fi is online, never in safe mode or
  on a board mismatch, so a crash loop in this code cannot block
  recovery.
- Upstream updates are not taken: the OTA identity points at this
  fork's own site with its own key and `auto_update` off by default
  (UPDATES.md "This fork's own OTA").
- No live preview of the HA boards in the dashboard; the panel is the
  preview.
- Not yet proven on real hardware: heap/stack figures and the live
  HA/YouTube integration still need a panel run.

## The wall in Home Assistant (MQTT discovery)

The other direction: the wall itself as a Home Assistant **device**, so
the monitor can be parameterised and watched from HA (automations,
dashboards) instead of only from the wall's own dashboard. It speaks
MQTT discovery (`main/ha_mqtt.h` portable logic, host-tested;
`main/ha_mqtt.c` the esp-mqtt client) — no custom HA integration to
install, and nothing to configure in HA beyond having the MQTT
integration and a broker.

**Off by default.** Nothing changes — behaviour, heap, network — until
the owner enables it and fills the broker in on the dashboard's
**Home Assistant** tab ("Parede no Home Assistant (MQTT)", signed in
only, behind the pairing gate). No broker, user or password is compiled
in. The password is write-only there, like the HA token (empty keeps
the saved one, `null` clears it), lives in the `fw_mqtt` NVS namespace,
and the factory reset erases it.

### Setup

1. In Home Assistant, have a broker reachable on the LAN — typically
   the **Mosquitto broker** add-on — and the **MQTT integration**
   configured against it (discovery on, the default prefix
   `homeassistant`).
2. Give the wall its own broker user if the broker asks for one (a
   dedicated user, as with the HA token, keeps the blast radius small;
   it only needs the `flightwall/#` and `<prefix>/#` topics).
3. On the wall dashboard (Home Assistant tab), tick **Ativar
   integração MQTT**, fill broker host/IP (no `mqtt://`), port
   (1883), user/password if any, and save. The card shows the state
   (`ligado ao broker`, `broker inacessível`, …) and the node id.
4. The device **FlightWall** (`flightwall_<mac suffix>`) appears in
   HA under the MQTT integration with the entities below. Renaming it
   in HA is fine; the "Nome no HA" field only seeds the first name.

Plain MQTT on the LAN: the broker password and commands travel in
clear, like the HA token over `http://`. TLS brokers are not
supported yet. Anyone who can publish to the broker can change these
settings — the same trust as the broker itself, so keep it LAN-only
with a password.

### Entities

Controls (HA → wall). Commands are applied through the same settings
path as the dashboard (`fw_settings_apply` + revision save + feed
reload), so validation and defaults are identical, and the state is
republished with the values as actually applied:

| entity | what it sets |
|---|---|
| `switch.flightwall_display_on` | `display_config.display_enabled` |
| `number.flightwall_brightness` | brightness 1–100 % (`brightness_percent`) |
| `select.flightwall_dwell` | time on each screen: 2/3/5/10/20/30 s (`flight_display_seconds`; also the quiet rotation dwell) |
| `switch.flightwall_quiet_ha` / `_quiet_youtube` / `_quiet_matrix` / `_quiet_rickroll` / `_quiet_clock` / `_quiet_weather` / `_quiet_text_on` / `_quiet_dots` | the "When the sky is quiet" checkboxes (`owned_config.quiet_*`). The first quiet command writes all eight keys, so the migration default (HA + YouTube) is preserved, never silently switched off |
| `text.flightwall_quiet_text` | the quiet message (`owned_config.quiet_text`, ≤63; empty = "No flights nearby") |
| `switch.flightwall_board_energia` / `_board_jardim` / `_board_maquinas` / `_board_youtube` | which boards may show (`en_energy`/`en_weather`/`en_machines`/`en_youtube`); takes effect within one HA poll cycle (~20 s). **The boards' contents — entities and labels — stay on the wall dashboard and are never configured in HA** |
| `switch.flightwall_auto_update` | `owned_config.auto_update` (absent = off, as the updater reads it) |

Sensors (wall → HA):

| entity | value |
|---|---|
| `sensor.flightwall_screen` | what the panel shows now: `flights`, `tracked`, `energia`, `jardim`, `maquinas`, `youtube`, `matrix`, `rickroll`, `clock`, `weather`, `text`, `dots`, `blank`, `game`, `qr`, `pair_code`, `wifi`, `setup`, `sync`, `configure`, `demo`, `starting` |
| `sensor.flightwall_nearest_flight` | callsign of the first flight in the feed answer (the nearest the wall knows), unknown when none; attributes `route`, `airline`, `altitude_m`, `speed_kmh` |
| `sensor.flightwall_flights` | flights nearby (shown + overflow) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`invaders`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`frogger`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`asteroids`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`bomberman`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`sokoban`/`2048`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`lode`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`centipede`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`minesweeper`/`boulder`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_game` / `sensor.flightwall_game_score` | game on (`pong`/`breakout`/`tetris`/`snake`/`masmorra`/`missile`/`galaga`/`none`) and its score (`3-5`, points) |
| `sensor.flightwall_firmware`, `sensor.flightwall_uptime` (min), `sensor.flightwall_wifi_rssi` (dBm), `sensor.flightwall_free_heap` (KiB) | diagnostics |
| `binary_sensor.flightwall_update_available` | a newer signed OTA was found; attribute `available` is its version |

### Topics and behaviour

- Discovery: `<prefix>/<component>/flightwall_<mac>/<key>/config`,
  retained, republished on connect and on HA's birth message
  (`homeassistant/status` = `online`).
- One retained state document, `flightwall/flightwall_<mac>/state`;
  every entity reads its value from it with a `value_template`, so one
  publish updates the whole device. Published on change (checked every
  500 ms, so screen/game/flight changes show promptly; the jittery
  diagnostics — uptime, RSSI, free heap — do not count as a change),
  after every command, and at least every minute.
- Commands: `flightwall/flightwall_<mac>/set/<key>` (`ON`/`OFF`, a
  number, the dwell seconds, or the message). Invalid commands change
  nothing.
- Availability: `flightwall/flightwall_<mac>/availability`
  (`online`/`offline`, retained, LWT), so HA marks the device
  unavailable when the wall is off or unreachable.
- Reconnect: exponential backoff, 5 s doubling to 5 min, and the
  esp-mqtt client (1 KiB buffers, 4 KiB task) is destroyed between
  attempts, so a dead broker or a wrong password costs almost no heap
  and never spins. It also refuses to start the client when free heap
  is under 24 KiB and retries later. Boards, games and OTA do not
  depend on it: with the broker down the wall is exactly as before.
- The MQTT task starts only once Wi-Fi is online, never in safe mode
  or on a board mismatch, like the HA boards task.

Not yet proven on real hardware: the broker round-trip, discovery in a
real HA, and the heap figures still need a panel run.
