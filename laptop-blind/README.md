# Laptop blind

A kinetic origami blind that pulls across a laptop screen, driven by a servo and
triggered by ambient light. Instead of a blind coming down, the folded paper
opens and closes across the display.

The earliest piece here, and still unfinished — it's the mechanism that's the
problem, not the code.

**Credit:** mine.

**Sketch:** [`kintetic_origami`](kintetic_origami/)

## Hardware

- Arduino Uno
- 1 servo on D9
- Photoresistor on A1
- Folded paper blind, and a frame on the laptop lid

## Libraries

`Servo` (built in).

## Running it

Upload and point it at a light source. Above an analog reading of 900 the servo
opens to 80°; below, it closes to 5°. The threshold is the one value worth
retuning for a different room.

## Still open

- **The frame.** Either a U-shaped frame sitting on the laptop lid, or parts
  stuck directly to the lid. Undecided — the U-frame is removable but bulky.
- **The fold.** Which origami pattern gives a clean pull across the screen
  without bunching at the ends is still being tested on paper.
