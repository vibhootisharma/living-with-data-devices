# Ad break display

Shows the app you're currently in and how long you've been there — then
interrupts itself with an ad, every ten seconds, like a free streaming tier.

The data is yours and the interruption is the price of seeing it. That's the
whole argument of the piece.

**Credit:** mine.

**Sketch:** [`tracker_tft_ads_new`](tracker_tft_ads_new/)

## Hardware

- Arduino Uno + Adafruit 1.8" TFT Shield (ST7735, 160×128), USB to the laptop

## Libraries

`Adafruit GFX`, `Adafruit ST7735 and ST7789`, `Adafruit seesaw`, `SPI`.

## Running it

Serial at **9600**, one line per update from the laptop:

```
AppName|seconds
```

e.g. `Figma|92`

Use `live_app_display.py` from
[`../shoulder-display/laptop/`](../shoulder-display/laptop/) to produce it.

Timing lives at the top of the sketch: `ACTIVITY_MS = 10000` on the activity
screen, then `AD_MS = 4000` of ad break, then repeat. Ten seconds was chosen to
be just long enough to start reading and not long enough to finish.

## Also here

- [`screen_ads`](screen_ads/) — the standalone ad-rendering version
- [`head_screen_proto`](head_screen_proto/) — an earlier prototype for a
  head-mounted screen
