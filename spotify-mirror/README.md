# Spotify mirror

A 1.8" screen on the desk showing a live music-taste visualisation of what you're
listening to, cycling to the song title and then the account name it belongs to.
The visual is a web page — [spotify-music-map.netlify.app](https://spotify-music-map.netlify.app)
— mirrored onto the screen a few times a second over USB.

**Credit:** the browser app is **Luis and Veronika's** work — I contributed
feedback and ideas rather than the build. What's mine is the Arduino side in this
folder: the sketch and the mirroring script that get the visual onto the screen.

Putting it on a tiny low-resolution screen was the point: the same data, stripped
of the gloss it has in a browser.

**Sketch:** [`spotify_v3`](spotify_v3/) · **Laptop side:** [`laptop/tft_mirror.py`](laptop/tft_mirror.py)

## Hardware

- Elegoo UNO R3 (the Uno previously used for this is no longer available —
  any Uno-compatible board works)
- Adafruit 1.8" TFT Shield (ST7735, 160×128, the v2 "seesaw" shield)
- USB cable to the laptop
- 3D-printed case exposing only the silver USB port

## Wiring

None — the shield plugs straight onto the Uno headers. The shield's seesaw chip
handles the backlight and reset over I2C, so `TFT_RST` is `-1` in the sketch.

## Libraries

`Adafruit GFX`, `Adafruit ST7735 and ST7789`, `Adafruit seesaw`, `SPI`.

## Running it

```
pip install playwright pyserial pillow numpy
python laptop/tft_mirror.py
```

The script opens the page in its own Chrome window, takes a live video feed of
it, crops to the visual, shrinks it to 80×64 and streams it to the Uno, which
draws each block at double size to fill the 160×128 screen. Song and account
screens are drawn full size as text.

Pressing the **joystick on the shield** skips to the next screen — the Arduino
reports the press back up the wire and the laptop changes what it sends.

Stop with Ctrl+C, or by closing the Chrome window.

Two things to watch: the sketch and the script agree on a version byte
(`VERSION '4'`), which the script checks before it starts streaming, so they have
to be updated together. And the link runs at **1,000,000 baud** — if you change
`BAUD` in one, change it in both.

## What didn't work

- The first version mirrored the whole page and sent only changed regions
  ([`earlier-versions/spotify`](earlier-versions/spotify/)). Fine for a static
  page, too slow once the visual animated.
- Screenshotting the page a few times a second couldn't keep up either; taking a
  continuous video feed from Chrome is what made it feel live.
- Earlier versions showed only the visual. Cycling through visual → song →
  account was added because the visual alone didn't tell you whose taste it was.

## A note on data

No Spotify API keys are involved anywhere — the song and account are read off the
rendered page, and nothing is stored.
