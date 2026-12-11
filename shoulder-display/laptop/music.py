"""
music.py - what's playing right now, plus time-synced lyrics for the LCD.

Sources of "now playing":
  * Spotify desktop app  -> AppleScript (exact position). First run: allow Terminal to control Spotify.
  * Amazon Music app, and music in a browser (Spotify / Amazon Music / YouTube Music web)
                         -> `nowplaying-cli`   (install once:  brew install nowplaying-cli)

Lyrics come from LRCLIB (https://lrclib.net), a free community database of time-synced lyrics.
They are fetched at run time for display only; nothing is stored. Not every song has them.
"""
import bisect
import json
import os
import re
import shutil
import subprocess
import threading
import time
import urllib.parse
import urllib.request

LRCLIB = "https://lrclib.net/api"
USER_AGENT = "interaction-tracker-lcd/0.1 (personal project)"


def _run(cmd, timeout=3):
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        return (r.stdout or "").strip()
    except Exception:
        return ""


# ---------------------------------------------------------------- now playing
SPOTIFY_SCRIPT = '''
tell application "Spotify"
    if player state is stopped then return ""
    set t to current track
    set st to "playing"
    if player state is paused then set st to "paused"
    return (name of t) & "\\t" & (artist of t) & "\\t" & (player position as string) & "\\t" & ((duration of t) as string) & "\\t" & st
end tell
'''


def _num(text):
    try:
        return float(str(text).replace(",", "."))
    except (TypeError, ValueError):
        return None


def spotify_now_playing():
    """Only call while Spotify is already running (asking a closed app would launch it)."""
    out = _run(["osascript", "-e", SPOTIFY_SCRIPT])
    parts = out.split("\t")
    if len(parts) < 5:
        return None
    duration_ms = _num(parts[3])
    return {
        "title": parts[0],
        "artist": parts[1],
        "position": _num(parts[2]),
        "duration": duration_ms / 1000 if duration_ms else None,
        "playing": parts[4] == "playing",
        "rate": 1.0 if parts[4] == "playing" else 0.0,
    }


def _nowplaying_bin():
    for p in (shutil.which("nowplaying-cli"), "/opt/homebrew/bin/nowplaying-cli", "/usr/local/bin/nowplaying-cli"):
        if p and os.path.exists(p):
            return p
    return None


def nowplaying_cli_info():
    """Works for Amazon Music and browsers. Returns None if nothing is playing or the tool is missing."""
    binary = _nowplaying_bin()
    if not binary:
        return None
    out = _run([binary, "get", "title", "artist", "duration", "elapsedTime", "playbackRate"])
    vals = [None if v.strip() in ("", "(null)", "null") else v.strip() for v in out.split("\n")]
    vals += [None] * (5 - len(vals))
    title, artist, duration, elapsed, rate = vals[:5]
    if not title:
        return None
    rate_f = _num(rate)
    return {
        "title": title,
        "artist": artist or "",
        "position": _num(elapsed),
        "duration": _num(duration),
        "playing": rate_f is None or rate_f > 0,
        "rate": 1.0 if rate_f is None else rate_f,
    }


class PositionTracker:
    """Smooths the song position. Some players report elapsed time only occasionally,
    so between reports we advance it with the wall clock."""

    def __init__(self):
        self.key = None
        self.last_reported = None
        self.base_pos = None
        self.base_wall = 0.0

    def update(self, key, reported, rate):
        now = time.time()
        if key != self.key:
            self.key = key
            self.last_reported = None
            self.base_pos = None
        if reported is not None and reported != self.last_reported:
            self.last_reported = reported
            self.base_pos = reported
            self.base_wall = now
        if self.base_pos is None:
            return None
        return self.base_pos + (now - self.base_wall) * (rate if rate is not None else 1.0)


def now_playing(app, tracker):
    """Info dict (title, artist, duration, position, playing) or None."""
    info = spotify_now_playing() if app == "Spotify" else nowplaying_cli_info()
    if not info:
        return None
    key = (info["title"], info["artist"])
    info["position"] = tracker.update(key, info["position"], info["rate"])
    return info


# ---------------------------------------------------------------- lyrics
def _get_json(url):
    req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=6) as r:
        return json.loads(r.read().decode("utf-8"))


def parse_lrc(text):
    """'[00:12.50] some line' -> [(12.5, 'some line'), ...] sorted by time."""
    lines = []
    for raw in text.splitlines():
        stamps = re.findall(r"\[(\d+):(\d+(?:\.\d+)?)\]", raw)
        if not stamps:
            continue
        lyric = re.sub(r"\[[^\]]*\]", "", raw).strip()
        for m, s in stamps:
            lines.append((int(m) * 60 + float(s), lyric))
    lines.sort(key=lambda x: x[0])
    return lines


def fetch_synced(title, artist, duration):
    params = {"track_name": title, "artist_name": artist}
    if duration:
        params["duration"] = int(round(duration))
    data = None
    try:
        data = _get_json(f"{LRCLIB}/get?{urllib.parse.urlencode(params)}")
    except Exception:
        pass
    if not data or not data.get("syncedLyrics"):
        try:
            results = _get_json(f"{LRCLIB}/search?{urllib.parse.urlencode({'track_name': title, 'artist_name': artist})}")
            data = next((r for r in results if r.get("syncedLyrics")), None)
        except Exception:
            data = None
    return parse_lrc(data["syncedLyrics"]) if data and data.get("syncedLyrics") else []


class LyricsCache:
    """Fetches lyrics in a background thread so the display never stalls."""

    def __init__(self):
        self._data = {}
        self._pending = set()
        self._lock = threading.Lock()

    def get(self, title, artist, duration):
        """None = still loading, [] = none found, else list of (seconds, text)."""
        key = (title.lower(), artist.lower())
        with self._lock:
            if key in self._data:
                return self._data[key]
            if key in self._pending:
                return None
            self._pending.add(key)
        threading.Thread(target=self._load, args=(key, title, artist, duration), daemon=True).start()
        return None

    def _load(self, key, title, artist, duration):
        lines = fetch_synced(title, artist, duration)
        with self._lock:
            self._data[key] = lines
            self._pending.discard(key)


def current_line(lines, position):
    if not lines or position is None:
        return ""
    times = [t for t, _ in lines]
    i = bisect.bisect_right(times, position) - 1
    return lines[i][1] if i >= 0 else ""
