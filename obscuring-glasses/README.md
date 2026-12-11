# Obscuring glasses

Two servos mounted on a pair of glasses. When the app you're in counts as work,
they stay up and out of the way. When it doesn't, they lower and block your
view until you go back.

A productivity tool taken literally.

**Credit:** mine.

**Sketch:** [`glasses_combined_test`](glasses_combined_test/)

## Hardware

- Arduino Uno
- PCA9685 16-channel servo driver at I2C address `0x7F`, channels 8 and 10
  (labelled 9 and 11 on the header)
- 2 micro servos, mounted on the frames
- Servos and driver were borrowed, so the mount is non-destructive

## Libraries

`Wire` (built in), `Adafruit PWM Servo Driver`.

## Running it

Serial at **9600**, one character per update:

- `W` — current app is work → servos up
- `N` — not work → servos down

Work was defined as Figma, Gmail, Notion, Slack and Framer. Feed it from
`live_app_display.py` in
[`../shoulder-display/laptop/`](../shoulder-display/laptop/).

**Failsafe:** if nothing arrives for 5 seconds the servos return to up, so a
crashed script or an unplugged cable can't leave you unable to see.

The two servos are mirrored — left travels 5° → 90°, right 90° → 5° — and move
in step from a single position value. `TRAVEL` sets how far they go; lower it if
a servo strains at the end of its range.

## What didn't work

Driving the servos straight from the Uno's own pins
([`earlier-versions/servo_driver_test`](earlier-versions/servo_driver_test/))
was noisy and jittery on the face, where you feel every twitch. The PCA9685
driver smoothed it out.
