# Home Assistant boards and the YouTube counter

Four extra boards on the panel — **Energia**, **Jardim**, **Máquinas**
(6 entities each, 2 columns × 3 rows) and a **YouTube** subscriber
counter — fed from Home Assistant and the YouTube Data API. This is a
personal addition on top of FreeBirdWall, kept in a private repo; the
entity defaults in `main/ha_config.cpp` are one house's, not a product
default.

## How they show

- Between flights, a break shows the weather (when on), then the clock
  (when on), then **one** HA board, rotating Energia → Jardim →
  Máquinas → YouTube, each for a flight's time (at least 6 s). The
  flights keep most of the wall.
- With no flights, an HA board takes a 6 s slot every 18 s, alternating
  with the clock/weather/text the wall already showed.
- A board shows only when it is enabled, has at least one value, and
  HA answered within the last five minutes. A failed poll keeps the
  last values; an entity HA reports `unavailable`/`unknown` is cleared
  at once. The subscriber count does not expire.

## Data

`main/ha_client.cpp` polls every 20 s. One `POST /api/template`
renders every entity's state and `unit_of_measurement` (19 entities,
including the water temperature on the Energia title line); if that
request fails, it falls back to per-entity `GET /api/states/<id>`.
Values are formatted for a 10-glyph column in `main/ha_format.h`
(host-tested by `tests/test_ha_format.c`): `85%`, `1235W`, `-850W`
(green, injecting), `12.3kWh`, machine states in Portuguese
(`LAVAR`/`PAUSA`/`PARADA`), and Samsung `completion_time` timestamps
counted down (`1h23`, `45m`, `FIM`) once the wall clock is synced.

YouTube is polled every ~15 minutes (`channels?part=statistics`, the
key in an `X-goog-api-key` header, TLS verified against the ESP-IDF
certificate bundle) and shown as `85,4 mil`.

## Configuration and secrets

The dashboard card (signed in only) edits the HA URL, the boards'
entities and labels, the water entity, and the YouTube channel.
`GET /api/ha` is behind the same pairing gate as every settings route
and never returns the HA token or the YouTube key — only whether they
are set and their last four characters. Saving with an empty secret
field keeps the saved secret; `null` clears it. Config lives in the
`ha_cfg` NVS namespace, written only when the owner saves, and the
factory reset erases it with the rest of the owner's data.

The HA token is a long-lived access token: it grants whatever its HA
user can do, and over plain `http://` on the LAN it travels in clear.
A dedicated HA user for the wall keeps the blast radius small.

## Limits

- The HA task starts only once Wi-Fi is online, never in safe mode or
  on a board mismatch, so a crash loop in this code cannot block
  recovery.
- A signed upstream update replaces the firmware and removes these
  boards; the change is one commit over upstream so it can be
  reapplied.
- No live preview of the HA boards in the dashboard; the panel is the
  preview.
