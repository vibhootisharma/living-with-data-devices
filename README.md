# Living with Data — devices

Six Arduino devices from an MA UX group project about what it feels like to live
inside your own data. Rather than visualising screen time in a dashboard you can
close, each device puts a number somewhere in the room — on your shoulder, on the
bathroom wall, over your eyes — where you can't look away from it.

They are design probes, not products. Several of them are deliberately annoying.

Some were built with teammates; [Credit](#credit) sets out who did what.

> **Framing note:** edit this paragraph — it's a first pass written from the build
> notes, not from the project write-up.

## The devices

| | What it is | Hardware |
|---|---|---|
| [toilet-tracker](toilet-tracker/) | Counts sheets of toilet paper pulled and how long you were in there. Wall-mounted, works on its own. | Uno + 1.3" OLED + copper strips + HC-SR04 |
| [shoulder-display](shoulder-display/) | A 16×2 LCD worn on the shoulder showing which app you're in and for how long. | Uno + LCD1602, USB to laptop |
| [spotify-mirror](spotify-mirror/) | Mirrors a live Spotify music-taste visualisation onto a tiny screen, cycling to the song and account name. | Uno + Adafruit 1.8" TFT shield |
| [ad-break-display](ad-break-display/) | Shows your activity, then interrupts itself with ad breaks. | Uno + Adafruit 1.8" TFT shield |
| [obscuring-glasses](obscuring-glasses/) | Two servos on a pair of glasses that lower to block your view when the app you're in isn't work. | Uno + PCA9685 servo driver + 2 servos |
| [laptop-blind](laptop-blind/) | A light sensor and servo driving a kinetic origami blind across a laptop screen. | Uno + servo + photoresistor |
| [experiments](experiments/) | Component tests kept for reference — sensors, screens, speakers. | various |

Each device folder has its own README with the wiring, how to run it, and what
didn't work. Earlier versions of the sketches are kept in `earlier-versions/`
inside each folder, because the iteration is part of the work.

## Credit

Built inside a group project with Luis, Veronika and André.

| Device | Who |
|---|---|
| Toilet tracker | Built with **Luis**. I did most of the build, including the troubleshooting. |
| Shoulder display | Mine, built on the interaction tracker Luis wrote. |
| Spotify mirror | The browser app is **Luis and Veronika's** — I contributed feedback and ideas, not the build. The Arduino side in this repo, the sketch and the mirroring script, is mine. |
| Ad break display | Mine. |
| Obscuring glasses | Mine. |
| Laptop blind | Mine. |

Four of these read from **interaction-tracker**, a macOS activity tracker written
by Luis — [WbrandtL/interaction-tracker](https://github.com/WbrandtL/interaction-tracker).
That tracker is his work, not mine. This repo holds the physical displays built
on top of it, plus the small laptop-side scripts that bridge it to the Arduinos.
None of his code is copied here.

### Other devices in the project, not in this repo

- **Activity printer** — a receipt printer by **Veronika**, built on the same
  interaction tracker.

## Running any of this

Sketches are written for the **older Arduino IDE (1.8.x)** — the newer version
doesn't work on this machine, so the sketches avoid anything that needs it.
Install the libraries each README lists through *Sketch → Include Library →
Manage Libraries*.

The USB-connected devices need a laptop-side Python script running at the same
time, in the device's `laptop/` folder. Close the Arduino Serial Monitor first —
only one program can hold the serial port.

## Licence

MIT, see [LICENSE](LICENSE). The sketches are free to take and adapt.
