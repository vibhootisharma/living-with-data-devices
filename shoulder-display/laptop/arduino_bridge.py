"""
arduino_bridge.py - send updates to the SENDER Arduino over USB serial.

Install:  pip install pyserial

    from arduino_bridge import ArduinoLink
    link = ArduinoLink()                      # auto-detects port, or ArduinoLink("/dev/cu.usbmodem101")
    link.send("Figma", 92)                    # app + usage seconds
    link.send_music("Song - Artist", "lyric line")

Command line:
    python arduino_bridge.py --list
    python arduino_bridge.py --port /dev/cu.usbmodem101 --demo
    python arduino_bridge.py --port /dev/cu.usbmodem101 --app Figma --seconds 92
"""
import argparse
import time
import unicodedata

import serial
import serial.tools.list_ports

_REPLACEMENTS = {
    "\u2018": "'", "\u2019": "'", "\u201c": '"', "\u201d": '"',
    "\u2013": "-", "\u2014": "-", "\u2026": "...", "\u00a0": " ",
}


def list_ports():
    return list(serial.tools.list_ports.comports())


def find_arduino_port():
    for p in list_ports():
        desc = f"{p.device} {p.description} {p.manufacturer or ''}".lower()
        if "usbmodem" in desc or "arduino" in desc or "wch" in desc or "ch340" in desc:
            return p.device
    return None


def _clean(text, limit):
    """LCD-safe text: accents folded (como, not cmo), no '|' or newlines, cut to `limit`."""
    text = "".join(_REPLACEMENTS.get(c, c) for c in text)
    text = unicodedata.normalize("NFKD", text)
    text = text.encode("ascii", "ignore").decode("ascii")
    text = text.replace("|", " ").replace("\n", " ").replace("\r", " ")
    return " ".join(text.split())[:limit].rstrip()


class ArduinoLink:
    def __init__(self, port=None, baud=115200, min_interval=0.5):
        port = port or find_arduino_port()
        if not port:
            raise RuntimeError("No Arduino found. Run with --list and pass the port explicitly.")
        self.ser = serial.Serial(port, baud, timeout=1)
        self.min_interval = min_interval
        self._last_sent = 0.0
        self._last_payload = None
        time.sleep(2)  # Uno resets when the serial port opens; wait for it to boot
        self.ser.reset_input_buffer()

    def _write(self, payload):
        self.ser.write((payload + "\n").encode("ascii"))
        self._last_sent = time.time()
        self._last_payload = payload

    def send(self, app, seconds, force=False):
        """App + usage update. Throttled, and skips duplicates unless force=True."""
        payload = f"{_clean(app, 24)}|{int(seconds)}"
        if not force and (time.time() - self._last_sent < self.min_interval or payload == self._last_payload):
            return False
        self._write(payload)
        return True

    def send_music(self, title_line, lyric):
        """Music update: top row = title_line (<=24 chars), bottom row = lyric (<=31 chars).
        Both scroll on the receiver if they are longer than the 16-character screen."""
        self._write(f"M|{_clean(title_line, 24)}|{_clean(lyric, 31)}")
        return True

    def read_replies(self):
        """Optional: read debug lines (READY / SENT: ...) from the Arduino."""
        lines = []
        while self.ser.in_waiting:
            lines.append(self.ser.readline().decode(errors="ignore").strip())
        return lines

    def close(self):
        self.ser.close()


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--port")
    ap.add_argument("--demo", action="store_true")
    ap.add_argument("--app", default="Figma")
    ap.add_argument("--seconds", type=int, default=92)
    args = ap.parse_args()

    if args.list:
        for p in list_ports():
            print(p.device, "-", p.description)
        raise SystemExit

    link = ArduinoLink(args.port)
    if args.demo:
        apps = ["Figma", "Chrome", "Slack", "Notion"]
        t = 0
        while True:
            link.send(apps[(t // 10) % len(apps)], t % 10 + (t // 10) * 10, force=True)
            print(link.read_replies())
            t += 1
            time.sleep(1)
    else:
        link.send(args.app, args.seconds, force=True)
        time.sleep(0.3)
        print(link.read_replies())
