# Toilet tracker

A wall-mounted device that counts how many sheets of toilet paper you pull and
how long you spend in the bathroom, then shows the running totals back to you on
a small OLED. It's the only device here that works entirely on its own — no
laptop, no cable to anything but power.

The point was to take the most private, least quantified room in the house and
meter it like a utility.

**Built with:** Luis ([@WbrandtL](https://github.com/WbrandtL)). I did most of the
build, including the troubleshooting.

**Sketch:** [`toilet_tracker_all_components`](toilet_tracker_all_components/)

## Hardware

- Arduino Uno
- Joy-IT 1.3" 128×64 OLED (SH1106, hardware SPI)
- 4 copper strips taped inside the roll, 90° apart, and a copper band on the holder
- HC-SR04 ultrasonic distance sensor
- 3D-printed wall-mounted case: holes for the Uno's power cable and for the wire
  running out to the paper holder

## Wiring

| Pin | Goes to |
|---|---|
| 3.3V / GND | OLED VCC / GND |
| D13 | OLED SCL/CLK (hardware SPI clock — fixed) |
| D11 | OLED SDA/MOSI (fixed) |
| D4 / D5 / D6 | OLED RST / DC / CS |
| A0 | copper band on the holder |
| D7 / D8 | HC-SR04 Trig / Echo |
| 5V / GND | HC-SR04 VCC / GND |

## Libraries

`U8g2`, `ADCTouch`, `EEPROM` (built in).

## Running it

1. Upload the sketch.
2. **On startup, keep the roll still and stand out of the sensor's view** — it
   calibrates both the capacitive baseline and the empty-room distance at boot.
3. Serial Monitor at 115200: `s` prints a summary, `x` resets all totals.

Totals are written to EEPROM, so they survive being unplugged.

## How the counting works

Each copper strip passing the holder band changes the capacitance on A0. A count
above the rolling floor means a strip is touching; back below means it has left.
Contacts longer than a set window are treated as a hand, not a strip, and
ignored — that filter is most of what makes the count usable.

The ultrasonic sensor handles presence rather than paper: a lasting change in
distance means someone is there, which starts and ends a session.

## What didn't work

- **A vibration sensor on the roll** was the first approach for counting spins.
  It worked, but needed too much hardware on the holder and made the piece
  bulky. Capacitive copper tape does the same job nearly invisibly.
- **A reset button** was planned and then dropped — resetting over serial is
  enough, and the button meant another hole in the case.
- Earlier versions counted paper and ran the screen correctly but not at the
  same time; `toilet_tracker_all_components` is the one that combines the
  working strip detection with the working session timer.

Earlier iterations are in [`earlier-versions/`](earlier-versions/), including
[`toilet_ads`](earlier-versions/toilet_ads/), a variant that interrupts the
readout with ads and a water bill.
