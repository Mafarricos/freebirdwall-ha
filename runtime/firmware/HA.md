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
