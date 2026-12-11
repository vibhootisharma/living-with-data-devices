"""
live_app_display.py - show the frontmost Mac app (or website) and time spent on it.
When that app/site is Spotify, Amazon Music or YouTube Music, show the song and its lyrics instead.

Put this file next to arduino_bridge.py and music.py.

Check detection first (no Arduino needed):
    python live_app_display.py --test

Run:
    python live_app_display.py --port /dev/cu.usbmodem101

Options:
    --mode session|total   usage = time since you switched (default) or total since start
    --apps-only            show the browser name instead of the website
    --no-music             never switch to the music view
    --lyric-offset 0.0     seconds; positive = lyrics earlier, negative = later (fixes sync drift)
"""
import argparse
import re
import subprocess
import time
from urllib.parse import urlparse


def _run(cmd):
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=3)
        return (r.stdout or "").strip(), (r.stderr or "").strip()
    except Exception as e:
        return "", str(e)


# ---------------------------------------------------------------- frontmost app
def app_via_appkit():
    """Needs: pip install pyobjc-framework-Cocoa. No permissions needed."""
    from AppKit import NSWorkspace
    from Foundation import NSDate, NSRunLoop

    NSRunLoop.currentRunLoop().runUntilDate_(NSDate.dateWithTimeIntervalSinceNow_(0.05))
    app = NSWorkspace.sharedWorkspace().frontmostApplication()
    return str(app.localizedName()) if app else None


def app_via_lsappinfo():
    asn, _ = _run(["lsappinfo", "front"])
    if not asn:
        return None
    out, _ = _run(["lsappinfo", "info", "-only", "name", asn])
    m = re.search(r'=\s*"([^"]+)"', out)
    return m.group(1) if m else None


def app_via_osascript():
    out, _ = _run([
        "osascript", "-e",
        'tell application "System Events" to get name of first application process whose frontmost is true',
    ])
    return out or None


METHODS = [
    ("appkit", app_via_appkit),
    ("lsappinfo", app_via_lsappinfo),
    ("osascript", app_via_osascript),
]


def frontmost_app():
    for _, fn in METHODS:
        try:
            name = fn()
        except Exception:
            name = None
        if name:
            return name
    return None


# ---------------------------------------------------------------- browser tab -> site name
# First time, macOS asks "Terminal wants to control Google Chrome" - click OK.
BROWSER_SCRIPTS = {
    "Google Chrome": 'tell application "Google Chrome" to get URL of active tab of front window',
    "Brave Browser": 'tell application "Brave Browser" to get URL of active tab of front window',
    "Microsoft Edge": 'tell application "Microsoft Edge" to get URL of active tab of front window',
    "Arc": 'tell application "Arc" to get URL of active tab of front window',
    "Safari": 'tell application "Safari" to get URL of front document',
}

SITE_NAMES = {
    "docs.google.com": "Google Docs",
    "mail.google.com": "Gmail",
    "drive.google.com": "Google Drive",
    "youtube.com": "YouTube",
    "music.youtube.com": "YouTube Music",
    "open.spotify.com": "Spotify",
    "spotify.com": "Spotify",
    "music.amazon.com": "Amazon Music",
    "music.amazon.co.uk": "Amazon Music",
    "music.amazon.de": "Amazon Music",
    "music.amazon.fr": "Amazon Music",
    "github.com": "GitHub",
    "linkedin.com": "LinkedIn",
    "chatgpt.com": "ChatGPT",
    "claude.ai": "Claude",
    "figma.com": "Figma",
    "notion.so": "Notion",
    "x.com": "X",
    "tiktok.com": "TikTok",
    "whatsapp.com": "WhatsApp",
    "web.whatsapp.com": "WhatsApp",
}

# When the frontmost app/site has one of these names, the LCD switches to song + lyrics
MUSIC_LABELS = {"Spotify", "Amazon Music", "YouTube Music"}

TWO_PART_TLD_FIRST = {"co", "com", "org", "net", "gov", "ac"}


def site_from_url(url):
    """'https://www.instagram.com/reels/' -> 'Instagram'. Only the domain is used, never the path."""
    if not url:
        return None
    parsed = urlparse(url if "://" in url else "https://" + url)
    if parsed.scheme not in ("http", "https"):
        return "New tab" if parsed.scheme in ("chrome", "about", "edge", "brave", "arc") else None
    host = (parsed.hostname or "").lower()
    if host.startswith("www."):
        host = host[4:]
    if not host:
        return None
    if host in SITE_NAMES:
        return SITE_NAMES[host]
    parts = host.split(".")
    if len(parts) >= 3 and len(parts[-1]) == 2 and parts[-2] in TWO_PART_TLD_FIRST:
        name = parts[-3]
    elif len(parts) >= 2:
        name = parts[-2]
    else:
        name = parts[0]
    base = ".".join(parts[-2:]) if len(parts) >= 2 else host
    return SITE_NAMES.get(base, name.capitalize())


def browser_url(app):
    script = BROWSER_SCRIPTS.get(app)
    if not script:
        return None
    out, _ = _run(["osascript", "-e", script])
    return out or None


def detect(use_sites=True):
    """(app name, label). Label is the website name when a supported browser is in front."""
    app = frontmost_app()
    if app and use_sites and app in BROWSER_SCRIPTS:
        return app, (site_from_url(browser_url(app)) or app)
    return app, app


# ---------------------------------------------------------------- test mode
def run_test():
    import music

    print("Switch between apps, browser tabs and music while this runs (6 checks, 2 seconds apart).\n")
    tracker = music.PositionTracker()
    lyrics = music.LyricsCache()
    for _ in range(6):
        for label, fn in METHODS:
            try:
                result = fn()
            except Exception as e:
                result = f"ERROR: {e}"
            print(f"  {label:10s} -> {result}")
        app, label = detect()
        print(f"  {'label':10s} -> {label}")
        if label in MUSIC_LABELS:
            info = music.now_playing(app, tracker)
            print(f"  {'music':10s} -> {info}")
            if info:
                lines = lyrics.get(info["title"], info["artist"], info["duration"])
                print(f"  {'lyrics':10s} -> " + ("loading..." if lines is None else f"{len(lines)} synced lines"))
                if lines:
                    print(f"  {'line now':10s} -> {music.current_line(lines, info['position'])!r}")
        print()
        time.sleep(2)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--mode", choices=["session", "total"], default="session")
    ap.add_argument("--apps-only", action="store_true")
    ap.add_argument("--no-music", action="store_true")
    ap.add_argument("--lyric-offset", type=float, default=0.0)
    ap.add_argument("--test", action="store_true")
    args = ap.parse_args()

    if args.test:
        run_test()
        return

    from arduino_bridge import ArduinoLink

    music = None
    if not args.no_music:
        import music as music_module
        music = music_module
        tracker = music.PositionTracker()
        lyrics = music.LyricsCache()

    link = ArduinoLink(args.port)
    totals = {}
    current = None
    session_start = time.time()
    last_whole_second = 0

    print("Running. Ctrl+C to stop.")
    try:
        while True:
            app, label = detect(use_sites=not args.apps_only)
            label = label or current or "Unknown"
            now = time.time()

            if label != current:
                current = label
                session_start = now

            # count usage once per second even though the loop runs faster
            if int(now) != last_whole_second:
                last_whole_second = int(now)
                totals[label] = totals.get(label, 0) + 1
            seconds = int(now - session_start) if args.mode == "session" else totals.get(label, 0)

            shown = False
            if music and label in MUSIC_LABELS:
                info = music.now_playing(app, tracker)
                if info:
                    title_line = f"{info['title']} - {info['artist']}" if info["artist"] else info["title"]
                    lines = lyrics.get(info["title"], info["artist"], info["duration"])
                    if not info["playing"]:
                        lyric = "(paused)"
                    elif lines is None:
                        lyric = ""
                    elif not lines:
                        lyric = "(no lyrics)"
                    else:
                        pos = None if info["position"] is None else info["position"] + args.lyric_offset
                        lyric = music.current_line(lines, pos)
                    link.send_music(title_line, lyric)
                    print(f"[music] {title_line} | {lyric}")
                    shown = True

            if not shown:
                link.send(label, seconds, force=True)
                print(f"{label} | {seconds}s")

            time.sleep(0.5)
    except KeyboardInterrupt:
        print("Stopped.")
    finally:
        link.close()


if __name__ == "__main__":
    main()
