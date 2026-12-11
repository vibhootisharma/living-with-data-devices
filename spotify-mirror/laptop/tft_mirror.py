#!/usr/bin/env python3
"""
Mirror one website's visual onto the Adafruit 1.8" TFT shield on an Arduino Uno,
cycling between the visual, the song that's playing and the Spotify account name.

It opens the website in its own Chrome window, receives a live video feed of
the page from Chrome, crops it to the visual, shrinks it to 80x64 and sends it
to the Arduino over USB. The song and account name are read from the page and
drawn as full-size text screens. Pressing the joystick on the shield skips to the
next screen. Upload tft_mirror.ino (version 4) to the Uno first.

Setup (once):   pip install playwright pyserial pillow numpy
Run:            python tft_mirror.py
Stop:           Ctrl+C, or close the Chrome window
"""

import base64
import functools
import io
import sys
import threading
import time
from pathlib import Path
from urllib.parse import urlparse

import numpy as np
import serial
import serial.tools.list_ports
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter, ImageFont
from playwright.sync_api import Error as PlaywrightError
from playwright.sync_api import sync_playwright

# ---------------- settings you can change ----------------
URL = "https://spotify-music-map.netlify.app/signin"
SITE = "spotify-music-map.netlify.app"  # only pages on this site are mirrored
PORT = None            # None = find the Arduino automatically, or e.g. "/dev/cu.usbmodem1101" or "COM3"
ROTATION = 1           # 1 or 3 = landscape, 0 or 2 = portrait (3 and 2 are upside down)
PAGE_WIDTH = 800       # width of the web page in px. Smaller = everything looks bigger on the TFT
VISUAL_ONLY = True     # True = show just the visual and hide the menu and song card in the
                       # mirrored window. False = mirror the whole page
INTERLACE = True       # True = redraw every other line each update (about twice as smooth)
FULL_COLOUR = False    # False = faster, fewer colours. True = accurate colours, about half the speed
SWAP_RED_BLUE = False  # set True if reds show as blue on the TFT

# What the screen cycles through, and how many seconds each one stays up.
# Delete a line to drop that screen, or reorder the lines to change the order.
CYCLE = [
    ("visual", 20),
    ("song", 6),
    ("account", 6),
]
SONG_LABEL = "Now playing"
ACCOUNT_LABEL = "Listening as"
ACCOUNT_NAME = "Yara"  # fixed name for the account screen. None = read it from the page
# ---------------- must match tft_mirror.ino ----------------
BAUD = 1000000
BUF_SIZE = 640
SKETCH_VERSION = b"4"
# -----------------------------------------------------------

LANDSCAPE = ROTATION in (1, 3)
SCREEN_W, SCREEN_H = (160, 128) if LANDSCAPE else (128, 160)
SRC_W, SRC_H = SCREEN_W // 2, SCREEN_H // 2          # visual sent to the TFT (drawn at 2x)
VIEW_W = PAGE_WIDTH
VIEW_H = round(PAGE_WIDTH * SRC_H / SRC_W)
BYTES_PER_PIXEL = 2 if FULL_COLOUR else 1
ROWS_PER_BLOCK = BUF_SIZE // (SRC_W * BYTES_PER_PIXEL)
CARD_ROWS_PER_BLOCK = BUF_SIZE // (SCREEN_W * 2)
COMMAND = ord("Q") if FULL_COLOUR else ord("P")
STEP = 2 if INTERLACE else 1
PROFILE = Path.home() / ".tft-mirror-chrome"         # keeps you signed in between runs
JOYSTICK = threading.Event()                         # set when the joystick has been pressed

# Fonts for the text screens: the first one found on this computer is used.
FONTS = {
    "bold": [
        "/System/Library/Fonts/HelveticaNeue.ttc:Bold",       # Mac
        "/System/Library/Fonts/Helvetica.ttc:Bold",           # Mac
        "C:/Windows/Fonts/segoeuib.ttf",                      # Windows
        "C:/Windows/Fonts/arialbd.ttf",                       # Windows
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
    ],
    "regular": [
        "/System/Library/Fonts/HelveticaNeue.ttc:Regular",
        "/System/Library/Fonts/Helvetica.ttc:Regular",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    ],
}

# Runs inside the page: finds the biggest canvas or video (the visual), hides
# everything else, and returns where the visual sits in the window.
FIND_VISUAL = """() => {
  let best = null, bestArea = 0;
  for (const el of document.querySelectorAll('canvas, video')) {
    const r = el.getBoundingClientRect();
    const x = Math.max(r.left, 0), y = Math.max(r.top, 0);
    const w = Math.min(r.right, innerWidth) - x, h = Math.min(r.bottom, innerHeight) - y;
    if (w > 0 && h > 0 && w * h > bestArea) { bestArea = w * h; best = {x, y, w, h}; }
  }
  const found = best && bestArea > 0.2 * innerWidth * innerHeight;
  let style = document.getElementById('tft-mirror-style');
  if (found && !style) {
    style = document.createElement('style');
    style.id = 'tft-mirror-style';
    style.textContent = 'body *{visibility:hidden!important} canvas,video{visibility:visible!important}';
    document.head.appendChild(style);
  } else if (style && !found) {
    style.remove();
  }
  return found ? {...best, vw: innerWidth, vh: innerHeight} : null;
}"""

# Runs inside the page: reads the song, artist and account name from what the page
# shows. The account name is the text just left of "Sign out"; the song is the
# biggest line of text next to the album art, and the artist is the line below it.
FIND_INFO = """() => {
  const SIGN_OUT = /^(sign|log)\\s*out$/i;
  const pieces = root => {
    const out = [];
    const walker = document.createTreeWalker(root, NodeFilter.SHOW_TEXT);
    for (let node; (node = walker.nextNode()); ) {
      const el = node.parentElement;
      if (!el || !node.textContent.trim() || el.closest('script, style, noscript, title')) continue;
      const range = document.createRange();
      range.selectNodeContents(node);
      const r = range.getBoundingClientRect();
      if (!r.width || !r.height) continue;
      const style = getComputedStyle(el);
      let text = node.textContent;
      if (style.textTransform === 'uppercase') text = text.toUpperCase();
      out.push({text, el, top: r.top, bottom: r.bottom, left: r.left, right: r.right,
                size: parseFloat(style.fontSize) || 0});
    }
    return out;
  };
  const lines = root => {
    const rows = [];
    for (const p of pieces(root).sort((a, b) => a.top - b.top || a.left - b.left)) {
      const mid = (p.top + p.bottom) / 2;
      const row = rows.find(r => mid > r.top && mid < r.bottom);
      if (row) {
        row.parts.push(p);
        row.top = Math.min(row.top, p.top);
        row.bottom = Math.max(row.bottom, p.bottom);
      } else {
        rows.push({parts: [p], top: p.top, bottom: p.bottom});
      }
    }
    return rows.map(r => {
      const parts = r.parts.sort((a, b) => a.left - b.left);
      let text = '';
      parts.forEach((p, i) => { text += (i && p.left - parts[i - 1].right > 1 ? ' ' : '') + p.text; });
      return {text: text.replace(/\\s+/g, ' ').trim(), size: Math.max(...parts.map(p => p.size)), top: r.top};
    }).filter(l => l.text);
  };

  const all = pieces(document.body);
  let account = null;
  const signOut = all.find(p => SIGN_OUT.test(p.text.trim()));
  if (signOut) {
    const mid = (signOut.top + signOut.bottom) / 2;
    const left = all.filter(p => p !== signOut && p.right <= signOut.left + 1 &&
                                 mid > p.top - 4 && mid < p.bottom + 4)
                    .sort((a, b) => b.right - a.right);
    if (left.length) account = left[0].text.replace(/\\s+/g, ' ').trim() || null;
  }

  const isArt = img => {
    let src = (img.currentSrc || img.src || '') + ' ' + (img.srcset || '');
    try { src = decodeURIComponent(src); } catch (e) {}
    return /scdn\\.co/.test(src);
  };
  const isSquare = img => {
    const r = img.getBoundingClientRect();
    return r.width >= 24 && Math.abs(r.width - r.height) <= 4;
  };
  const art = [...document.images].filter(img => isArt(img) || isSquare(img))
                                  .sort((a, b) => isArt(b) - isArt(a));
  let song = null, artist = null;
  for (const img of art) {
    let box = img.parentElement;
    for (let depth = 0; box && box !== document.body && depth < 6; depth++, box = box.parentElement) {
      if (signOut && box.contains(signOut.el)) break;
      const found = lines(box);
      if (found.length < 2) continue;
      if (found.length > 12) break;
      const title = found.reduce((best, l) => l.size > best.size ? l : best);
      const below = found.filter(l => l.top > title.top).sort((a, b) => a.top - b.top)[0];
      song = title.text;
      artist = below ? below.text : null;
      break;
    }
    if (song) break;
  }
  return {song, artist, account};
}"""


class Feed:
    """The newest picture and text from Chrome, shared between the browser and the Arduino sender."""

    def __init__(self):
        self.changed = threading.Condition()
        self.frame = None        # base64 JPEG of the page
        self.number = 0          # goes up by one with every new frame
        self.visual = None       # where the visual sits on the page (None = use the whole page)
        self.info = {}           # song, artist and account name read from the page
        self.stop = threading.Event()

    def put(self, frame):
        with self.changed:
            self.frame = frame
            self.number += 1
            self.changed.notify_all()


class Cycle:
    """Keeps track of which screen is up, and moves on when its time is over."""

    def __init__(self):
        self.index = 0
        self.since = time.time()

    def current(self, info):
        name, seconds = CYCLE[self.index]
        now = time.time()
        if now - self.since < seconds and has_content(name, info):
            return name
        for step in range(1, len(CYCLE) + 1):        # next screen that has something to show
            index = (self.index + step) % len(CYCLE)
            if has_content(CYCLE[index][0], info):
                self.index, self.since = index, now
                return CYCLE[index][0]
        return "visual"

    def skip(self):
        """Ends the current screen now, so the next one comes up."""
        self.since = 0.0


def has_content(screen, info):
    if screen == "song":
        return bool(info.get("song"))
    if screen == "account":
        return bool(ACCOUNT_NAME or info.get("account"))
    return True


def card_text(screen, info):
    """(label, big text, small text) for a text screen."""
    if screen == "song":
        return SONG_LABEL, info.get("song") or "", info.get("artist") or ""
    return ACCOUNT_LABEL, ACCOUNT_NAME or info.get("account") or "", ""


def find_port():
    """Returns the Arduino's serial port, or exits with a list of what is plugged in."""
    if PORT:
        return PORT
    hints = ("usbmodem", "usbserial", "wchusb", "arduino", "ch340", "ttyacm", "ttyusb", "usb serial")
    ports = list(serial.tools.list_ports.comports())
    likely = [p for p in ports
              if any(h in f"{p.device} {p.description} {p.manufacturer}".lower() for h in hints)]
    if len(likely) == 1:
        return likely[0].device
    print("Couldn't tell which port is the Arduino. Set PORT at the top of this file to one of:")
    for p in ports:
        print(f"   {p.device}   ({p.description})")
    sys.exit(1)


def connect():
    """Opens the USB link, waits for the Uno to restart, and sets the screen rotation."""
    port = find_port()
    try:
        link = serial.Serial(port, BAUD, timeout=1.0)
    except serial.SerialException as err:
        sys.exit(f"Couldn't open {port}. Close the Arduino Serial Monitor and try again.\n({err})")
    # Opening the port restarts the Uno; it sends K once the screen is ready.
    deadline = time.time() + 6
    while time.time() < deadline and link.read(1) != b"K":
        pass
    link.reset_input_buffer()
    link.write(b"V")
    version = link.read(1)
    if not version:
        sys.exit("The Arduino isn't answering. Is tft_mirror.ino uploaded to it?")
    if version != SKETCH_VERSION:
        sys.exit("The Arduino has an older tft_mirror.ino on it. Upload the new one (version 4) and try again.")
    link.write(bytes([ord("O"), ROTATION]))
    if not answered(link):
        sys.exit("The Arduino isn't answering. Is tft_mirror.ino uploaded to it?")
    print(f"Connected to the Arduino on {port}")
    return link


def open_browser(playwright):
    """Opens a Chrome window whose page has the same shape as the TFT."""
    options = dict(
        user_data_dir=str(PROFILE),
        headless=False,
        viewport={"width": VIEW_W, "height": VIEW_H},
        device_scale_factor=1,
        args=[f"--window-size={VIEW_W},{VIEW_H + 90}"],
    )
    try:
        return playwright.chromium.launch_persistent_context(channel="chrome", **options)
    except PlaywrightError:
        pass
    try:  # no Google Chrome installed: use Playwright's own browser
        return playwright.chromium.launch_persistent_context(**options)
    except PlaywrightError:
        sys.exit("Couldn't open a browser. Install Google Chrome, or run:  playwright install chromium")


# ---------------- pictures ----------------

def crop_visual(frame, visual, size):
    """Cuts the visual out of one frame from Chrome and shrinks it to `size`."""
    image = Image.open(io.BytesIO(base64.b64decode(frame["data"]))).convert("RGB")
    width, height = image.size
    left, top, right, bottom = 0.0, 0.0, float(width), float(height)
    if visual:  # crop to the visual
        page_w = frame["metadata"].get("deviceWidth") or visual["vw"]
        page_h = frame["metadata"].get("deviceHeight") or visual["vh"]
        sx, sy = width / page_w, height / page_h
        left, top = visual["x"] * sx, visual["y"] * sy
        right, bottom = min(left + visual["w"] * sx, width), min(top + visual["h"] * sy, height)
    # trim the crop to the TFT's shape, keeping the middle
    w, h, shape = right - left, bottom - top, size[0] / size[1]
    if w / h > shape:
        left, right = left + (w - h * shape) / 2, right - (w - h * shape) / 2
    else:
        top, bottom = top + (h - w / shape) / 2, bottom - (h - w / shape) / 2
    return image.resize(size, Image.BOX, box=(left, top, right, bottom))


def to_565(image):
    """Turns a picture into the TFT's 16-bit colours: RRRRRGGG GGGBBBBB."""
    rgb = np.asarray(image.convert("RGB")).astype(np.uint16)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    if SWAP_RED_BLUE:
        r, b = b, r
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def to_tft(frame, visual):
    """Turns one frame from Chrome into a SRC_H x SRC_W grid of TFT colour values."""
    small = crop_visual(frame, visual, (SRC_W, SRC_H))
    if FULL_COLOUR:
        return to_565(small)
    # 8 bits per pixel: RRRGGGBB, rounded to the nearest available level
    rgb = np.asarray(small).astype(np.uint16)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    if SWAP_RED_BLUE:
        r, b = b, r
    r3, g3, b2 = (r * 7 + 127) // 255, (g * 7 + 127) // 255, (b * 3 + 127) // 255
    return ((r3 << 5) | (g3 << 2) | b2).astype(np.uint8)


@functools.lru_cache(maxsize=None)
def font(kind, size):
    for choice in FONTS[kind]:
        path, _, style = choice.partition(":")
        if not Path(path).exists():
            continue
        try:
            if not style:
                return ImageFont.truetype(path, size)
            for index in range(16):            # font collections: find the right weight
                candidate = ImageFont.truetype(path, size, index=index)
                if candidate.getname()[1] == style:
                    return candidate
        except OSError:
            continue
    return ImageFont.load_default(size)


def wrap(text, typeface, width):
    """Splits text into lines no wider than `width`."""
    lines, line = [], ""
    for word in text.split():
        trial = f"{line} {word}".strip()
        if typeface.getlength(trial) <= width:
            line = trial
            continue
        if line:
            lines.append(line)
        while typeface.getlength(word) > width:      # longer than a whole line: split it
            cut = 1
            while cut < len(word) and typeface.getlength(word[:cut + 1]) <= width:
                cut += 1
            lines.append(word[:cut])
            word = word[cut:]
        line = word
    if line:
        lines.append(line)
    return lines


def shorten(lines, typeface, width, max_lines):
    """Keeps the first max_lines lines, ending with … if anything was cut."""
    if len(lines) <= max_lines:
        return lines
    kept = lines[:max_lines]
    last = kept[-1]
    while last and typeface.getlength(last + "…") > width:
        last = last[:-1].rstrip()
    kept[-1] = last + "…"
    return kept


def backdrop(frame, visual):
    """A blurred, darkened still of the visual to sit behind the text."""
    size = (SCREEN_W, SCREEN_H)
    try:
        still = crop_visual(frame, visual, size)
    except Exception:
        return Image.new("RGB", size, (18, 18, 18))
    still = ImageEnhance.Color(still).enhance(1.5).filter(ImageFilter.GaussianBlur(6))
    shade = Image.linear_gradient("L").resize(size).point(lambda v: 100 + v * 75 // 255)  # darker lower down
    return Image.composite(Image.new("RGB", size, (0, 0, 0)), still, shade)


def make_card(label, title, subtitle, background):
    """Draws a text screen: a small label at the top, big text and small text at the bottom."""
    margin = 10
    width = SCREEN_W - 2 * margin
    layer = Image.new("RGBA", (SCREEN_W, SCREEN_H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)

    label_font = font("bold", 9)
    x = margin
    for letter in label.upper():                     # spaced-out capitals
        draw.text((x, margin), letter, font=label_font, fill=(255, 255, 255, 185))
        x += label_font.getlength(letter) + 1
    room_top = margin + 11 + 8

    sub_font = font("regular", 12)
    sub_lines = shorten(wrap(subtitle, sub_font, width), sub_font, width, 2) if subtitle else []
    sub_gap = 15
    baseline = SCREEN_H - margin - 2                 # baseline of the lowest line
    sub_first = baseline - sub_gap * (len(sub_lines) - 1)

    for size in (30, 26, 23, 20, 18, 16, 14, 12):    # biggest size that fits without splitting words
        title_font = font("bold", size)
        gap = round(size * 1.08)
        lines = wrap(title, title_font, width)
        last = sub_first - sub_gap - 3 if sub_lines else baseline
        cap = -title_font.getbbox("H", anchor="ls")[1]
        first = last - gap * (len(lines) - 1)
        whole_words = all(title_font.getlength(word) <= width for word in title.split())
        if len(lines) <= 3 and first - cap >= room_top and whole_words:
            break
    else:                                            # still too long: cut it short
        fits = max(1, (last - cap - room_top) // gap + 1)
        lines = shorten(lines, title_font, width, fits)
        first = last - gap * (len(lines) - 1)

    for i, line in enumerate(lines):
        draw.text((margin, first + i * gap), line, font=title_font, fill=(255, 255, 255, 255), anchor="ls")
    for i, line in enumerate(sub_lines):
        draw.text((margin, sub_first + i * sub_gap), line, font=sub_font, fill=(255, 255, 255, 205), anchor="ls")
    return Image.alpha_composite(background.convert("RGBA"), layer).convert("RGB")


# ---------------- sending to the Arduino ----------------

def answered(link):
    """Waits for the Arduino's reply: K = done, k = done and the joystick was pressed."""
    reply = link.read(1)
    if reply == b"k":
        JOYSTICK.set()
    return reply in (b"K", b"k")


def poll(link):
    """Asks the Arduino whether the joystick has been pressed (used when nothing needs drawing)."""
    link.write(b"B")
    return answered(link)


def send_changes(link, new, shown, rows, rows_per_block, header, wide):
    """Sends the given rows of `new`, skipping blocks that haven't changed.

    `shown` is what the TFT is displaying (-1 = unknown) and is updated as blocks go out.
    Returns False if the Arduino lost its place.
    """
    for start in range(0, len(rows), rows_per_block):
        block_rows = rows[start:start + rows_per_block]
        changed = new[block_rows] != shown[block_rows]
        if not changed.any():
            continue
        hit_rows = np.flatnonzero(changed.any(axis=1))
        hit_cols = np.flatnonzero(changed.any(axis=0))
        block_rows = block_rows[hit_rows[0]:hit_rows[-1] + 1]
        x0, x1 = int(hit_cols[0]), int(hit_cols[-1])
        block = new[block_rows, x0:x1 + 1]
        pixels = block.astype(">u2").tobytes() if wide else block.astype(np.uint8).tobytes()
        link.write(header(x0, int(block_rows[0]), x1 - x0 + 1, len(block_rows)) + pixels)
        if not answered(link):  # the Arduino draws the block, then answers K
            return False
        shown[block_rows, x0:x1 + 1] = block
    return True


def send_visual(link, new, shown, first_row):
    rows = np.arange(first_row, SRC_H, STEP)
    header = lambda x, y, w, h: bytes([COMMAND, x, y, w, h, STEP])
    return send_changes(link, new, shown, rows, ROWS_PER_BLOCK, header, FULL_COLOUR)


def send_card(link, card, shown):
    rows = np.arange(SCREEN_H)
    header = lambda x, y, w, h: bytes([ord("R"), x, y, w, h])
    return send_changes(link, card, shown, rows, CARD_ROWS_PER_BLOCK, header, True)


def recover(link):
    """After a garbled block: wait for the Arduino to say it is ready again."""
    link.read(1)             # it answers E once its line has gone quiet
    time.sleep(0.05)
    link.reset_input_buffer()


def sender(link, feed):
    """Runs alongside the browser: keeps the TFT showing the right screen."""
    shown_visual = np.full((SRC_H, SRC_W), -1, dtype=np.int32)
    shown_card = np.full((SCREEN_H, SCREEN_W), -1, dtype=np.int32)
    cycle = Cycle()
    screen, new, seen, first_row = None, None, 0, 0
    card, card_for, still = None, None, None
    updates, errors, counting_since = 0, 0, time.time()
    try:
        while not feed.stop.is_set():
            info = feed.info
            if JOYSTICK.is_set():                    # joystick pressed: move on to the next screen
                JOYSTICK.clear()
                cycle.skip()
            showing = cycle.current(info)
            if showing != screen:                    # a new screen: draw it in full
                screen = showing
                shown_visual[:] = -1
                shown_card[:] = -1
                card_for, still = None, None
                updates, counting_since = 0, time.time()

            if screen != "visual":
                text = card_text(screen, info)
                if text != card_for:                 # (re)draw when the song changes
                    if still is None:
                        still = backdrop(feed.frame, feed.visual)
                    card, card_for = to_565(make_card(*text, still)), text
                if (card == shown_card).all():   # nothing to draw: just check the joystick
                    if not poll(link):
                        errors += 1
                        recover(link)
                    feed.stop.wait(0.05)
                    continue
                if not send_card(link, card, shown_card):
                    errors += 1
                    recover(link)
                    shown_card[:] = -1
                continue

            with feed.changed:
                up_to_date = new is not None and bool((new == shown_visual).all())
                if feed.number == seen and (new is None or up_to_date):
                    feed.changed.wait(0.05)  # nothing to do until Chrome sends a new frame
                frame, number, visual = feed.frame, feed.number, feed.visual
            if number != seen:
                seen = number
                try:
                    new = to_tft(frame, visual)
                except Exception:
                    continue                 # a damaged frame: skip it
            if new is None or bool((new == shown_visual).all()):
                if not poll(link):           # nothing to draw: just check the joystick
                    errors += 1
                    recover(link)
                continue
            if send_visual(link, new, shown_visual, first_row):
                updates += 1
            else:
                errors += 1
                recover(link)
                shown_visual[:] = -1         # redraw everything
            first_row = (first_row + 1) % STEP
            elapsed = time.time() - counting_since
            if elapsed >= 3:
                print(f"\r{updates / elapsed:5.1f} updates a second   link errors so far: {errors}   ", end="", flush=True)
                updates, counting_since = 0, time.time()
    except serial.SerialException:
        print("\nLost the connection to the Arduino. Was it unplugged?")
    finally:
        feed.stop.set()


def say(message):
    print(f"\r{message:<60}", flush=True)


def main():
    link = connect()
    feed = Feed()
    with sync_playwright() as playwright:
        browser = open_browser(playwright)
        page = browser.pages[0] if browser.pages else browser.new_page()
        chrome = browser.new_cdp_session(page)
        waiting = []             # frames Chrome wants confirmed before it sends the next one
        state = {"on_site": False, "last_frame": time.time()}

        def check_site():  # True on the site itself, False on e.g. the Spotify sign-in page
            state["on_site"] = urlparse(page.url).hostname == SITE
            return state["on_site"]

        def on_frame(frame):
            waiting.append(frame["sessionId"])
            state["last_frame"] = time.time()
            if state["on_site"]:
                feed.put(frame)

        def start_feed():
            chrome.send("Page.startScreencast", {
                "format": "jpeg", "quality": 80, "everyNthFrame": 1,
                "maxWidth": SCREEN_W * 2, "maxHeight": SCREEN_H * 2,
            })

        chrome.on("Page.screencastFrame", on_frame)
        try:
            page.goto(URL)
        except PlaywrightError as err:
            print(f"Couldn't load the site yet ({err}). Reload it in the window.")
        check_site()
        start_feed()
        print("Mirroring. Sign in to Spotify in the Chrome window if it asks.")
        print("Press Ctrl+C here, or close the Chrome window, to stop.")
        worker = threading.Thread(target=sender, args=(link, feed), daemon=True)
        worker.start()

        next_check, next_info = 0, 0
        reported = {"song": None, "account": None}
        on_site_since, warned = None, False
        try:
            while not feed.stop.is_set() and not page.is_closed():
                page.wait_for_timeout(10)            # frames arrive while this waits
                while waiting:
                    chrome.send("Page.screencastFrameAck", {"sessionId": waiting.pop(0)})
                now = time.time()
                if now < next_check:
                    continue
                next_check = now + 0.5
                if not check_site():
                    on_site_since = None
                    continue
                on_site_since = on_site_since or now
                if VISUAL_ONLY:
                    try:
                        feed.visual = page.evaluate(FIND_VISUAL)
                    except PlaywrightError:          # page is busy loading; try again next time
                        pass
                if now >= next_info:                 # read the song and account name every second
                    next_info = now + 1
                    try:
                        info = page.evaluate(FIND_INFO) or {}
                    except PlaywrightError:
                        info = None
                    if info is not None:
                        feed.info = info
                        song = " - ".join(t for t in (info.get("song"), info.get("artist")) if t)
                        if song and song != reported["song"]:
                            say(f"Song: {song}")
                        if not ACCOUNT_NAME and info.get("account") and info["account"] != reported["account"]:
                            say(f"Account: {info['account']}")
                        reported = {"song": song or None, "account": info.get("account")}
                        account = ACCOUNT_NAME or info.get("account")
                        if not warned and now - on_site_since > 15 and not (song and account):
                            missing = " and ".join(n for n, v in (("song", song), ("account name", account)) if not v)
                            say(f"Couldn't find the {missing} on the page, so that screen is skipped.")
                            warned = True
                if now - state["last_frame"] > 2:    # the feed went quiet: ask Chrome for a fresh frame
                    chrome.send("Page.stopScreencast")
                    start_feed()
                    state["last_frame"] = now
        except KeyboardInterrupt:
            pass
        except PlaywrightError:
            pass  # the window was closed
        finally:
            feed.stop.set()
            worker.join(timeout=3)
            try:
                browser.close()
            except Exception:
                pass
    link.close()
    print("\nStopped.")


if __name__ == "__main__":
    main()
