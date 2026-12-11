# Shoulder display

A 16×2 character LCD worn on the shoulder, in a 3D-printed piece styled after
Braun/Dieter Rams hardware. It cycles through your screen-time summary for the
day — active time, time away, app switches, top apps — so the number is sitting
next to your face while you work, visible to everyone except you.

**Sketch:** [`lcd_shoulder_bowtie`](lcd_shoulder_bowtie/) (the name is left over
from an earlier bow-tie version of the enclosure)

**Credit:** the display and its enclosure are mine, built on the interaction
tracker Luis wrote.

## Hardware

- Arduino Uno, connected to the laptop by USB
- Adafruit LCD1602 (16×2 character LCD)
- 3D-printed shoulder piece: screen upright on the front, front and back parts
  joined by a thin bridge over the shoulder that carries the cables

## Wiring

Standard `LiquidCrystal` 4-bit wiring: `lcd(12, 11, 5, 4, 3, 2)`.

Contrast is driven by **PWM on D9** at a fixed value rather than a potentiometer
— one less component on the body, and nothing to knock out of adjustment while
wearing it.

## Libraries

`LiquidCrystal` (built in).

## Running it

The sketch listens on serial at **9600** for one line per update:

```
S,active,away,switches,app,min,app,min,app,min
```

e.g. `S,92,14,37,Figma,41,Chrome,28,Slack,12`

That packet is built by the dashboard server in the tracker project — see
*Where the data comes from* below. The display pages between the time summary
and the top-apps list every 4 seconds, and shows a waiting state until the first
packet arrives.

Close the Arduino Serial Monitor before running anything that opens the port.

## Where the data comes from

The screen-time summary comes from **interaction-tracker**, written by Luis
([@WbrandtL](https://github.com/WbrandtL)) —
[WbrandtL/interaction-tracker](https://github.com/WbrandtL/interaction-tracker).
Its dashboard server builds the `S,...` packet and writes it to the serial port
(`python3 tools/dashboard/server.py --lcd /dev/cu.usbmodem101`). That tracker and
its server are his work; this repo only contains the display end.

The scripts in [`laptop/`](laptop/) are mine and feed the **earlier** per-app
versions of this display, which showed one app at a time rather than a daily
summary:

- `live_app_display.py` — reads the frontmost macOS app, or the site in the
  front browser tab, and the seconds spent on it. Run `--test` to check
  detection without an Arduino attached.
- `music.py` — what's playing, via AppleScript for the Spotify app and
  `nowplaying-cli` for everything else, with time-synced lyrics from
  [LRCLIB](https://lrclib.net).
- `arduino_bridge.py` — finds the serial port and sends `AppName|seconds`.

Those need `pip install pyserial` and, for non-Spotify sources,
`brew install nowplaying-cli`.

## What didn't work

- **Two Unos talking over RFM69HCW radio modules** was the original design — one
  sender at the laptop, one receiver on the body, no cable. It worked, but added
  two radios and a second board to a thing meant to be worn, for a link that a
  single USB cable already provided. Dropped in favour of one Uno on a wire.
  The radio sketches are kept in
  [`earlier-versions/`](earlier-versions/) (`tracker_sender`,
  `radio_communication_*`, `receiver_new`).
- **Long app names** don't fit in 16 characters. Chrome tabs are reduced to the
  site name (`Instagram` rather than the full title) instead of scrolling text,
  which turned out to read better at a glance.
