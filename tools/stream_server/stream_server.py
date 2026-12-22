#!/usr/bin/env python3
"""Streams for WiiFlow's Stream button.

Takes the live streams in channels.txt (YouTube links, through yt-dlp) and sends
them to the Wii as MPEG-2 video, 640x480: what WiiFlow can decode.

    /             the list
    /stream/<n>   entry n, from 0 (past the end it starts over); ?wide=1 for a
                  Wii set to 16:9. Only entries of the list can be played.
    /ready        WiiFlow is on: look the streams up, so that they start fast;
                  answers with their titles, one per line

For the home network: other addresses are refused. See README.txt.
"""

import argparse
import collections
import ipaddress
import os
import re
import select
import shutil
import signal
import socketserver
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

HERE = os.path.dirname(os.path.abspath(__file__))
FPS = 30
CHUNK = 32 * 1024
FIRST_DATA_TIMEOUT = 30     # seconds until ffmpeg's first output
DATA_TIMEOUT = 20           # without any output: start it again
RESTARTS = 5                # in a row, each without a minute of playing
MAX_STREAMS = 2             # at once: the Wii's old one may still be closing
STORE = 3 * 1024 * 1024     # bytes kept of each stream: about 9 seconds, as much as the Wii keeps
NEIGHBOURS_AFTER = 1.5      # seconds a stream plays before those next to it are started too
IDLE_AFTER = 15             # seconds without a Wii until everything stops
SEQUENCE = b"\x00\x00\x01\xb3"  # a full picture follows: where a player can begin

# Video only where there is one (231), as the sound isn't used
FORMATS = "231/94/bv*[height<=480][vcodec^=avc1]/b[height<=480]/bv*[height<=480]"

slots = threading.BoundedSemaphore(MAX_STREAMS)
addresses = {}              # link: (stream address, when it was looked up)
addresses_lock = threading.Lock()
ADDRESS_AGE = 3600          # seconds an address is used; YouTube's last for hours
getting_ready = threading.Lock()


def log(text):
    print(time.strftime("%H:%M:%S"), text, flush=True)


def read_channels(path):
    """Read for every request, so the list can be edited while this runs."""
    channels = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            name, bar, link = (part.strip() for part in line.partition("|"))
            if bar and (link == "test" or re.match(r"https?://", link)):
                channels.append((name, link))
            else:
                log(f"channels.txt: not understood: {line}")
    return channels


def look_up(link, fresh):
    """The address of a live stream's video. Kept for an hour: it takes seconds."""
    with addresses_lock:
        known = addresses.get(link)
    if known and not fresh and time.time() - known[1] < ADDRESS_AGE:
        return known[0]
    result = subprocess.run(
        ["yt-dlp", "--no-warnings", "--no-playlist", "-f", FORMATS, "-g", "--", link],
        capture_output=True, text=True, timeout=60)
    lines = result.stdout.split()
    if result.returncode or not lines:
        raise RuntimeError(result.stderr.strip() or "yt-dlp found no stream")
    with addresses_lock:
        addresses[link] = (lines[0], time.time())
    return lines[0]


def get_ready(channels):
    """Looks up what is unknown, or will soon be too old. In a thread of its own."""
    def prepare(channel):
        name, link = channel
        with addresses_lock:
            known = addresses.get(link)
        if link == "test" or known and time.time() - known[1] < ADDRESS_AGE - 600:
            return
        try:
            look_up(link, fresh=True)
            log(f"{name}: ready")
        except (RuntimeError, OSError, subprocess.TimeoutExpired) as e:
            log(f"{name}: not ready: {e}")

    if not getting_ready.acquire(blocking=False):
        return
    try:
        with ThreadPoolExecutor(max_workers=3) as pool:
            list(pool.map(prepare, channels))
    finally:
        getting_ready.release()


def ffmpeg_command(source, wide, bitrate):
    if source == "test":
        inputs = ["-re", "-f", "lavfi", "-i", f"testsrc2=size=854x480:rate={FPS}"]
    else:
        inputs = ["-rw_timeout", "15000000", "-i", source]
    # The picture in square pixels with black bars where it doesn't fill the
    # screen, then to the 640x480 the Wii shows either way
    width = 854 if wide else 640
    filters = (f"fps={FPS},"
               f"scale={width}:480:force_original_aspect_ratio=decrease:force_divisible_by=2"
               ":out_color_matrix=bt601:out_range=tv,"
               f"pad={width}:480:-1:-1:black,scale=640:480,setsar={'4/3' if wide else '1'},"
               "format=yuv420p")
    return (["ffmpeg", "-hide_banner", "-loglevel", "error", "-nostdin"] + inputs +
            ["-map", "0:v:0", "-an", "-sn", "-dn", "-vf", filters,
             # no B frames: less for the Wii to do. A full picture twice a second
             "-c:v", "mpeg2video", "-bf", "0", "-g", str(FPS // 2),
             "-b:v", f"{bitrate}k", "-maxrate", f"{bitrate * 5 // 4}k", "-bufsize", "1835k",
             "-aspect", "16:9" if wide else "4:3",
             "-f", "mpeg2video", "-flush_packets", "1", "pipe:1"])


class Source:
    """ffmpeg at work on one entry, started again when the stream drops."""

    def __init__(self, link, wide, bitrate):
        self.link, self.wide, self.bitrate = link, wide, bitrate
        self.wanted = True      # turned off by another thread
        self.process = None
        self.failures = 0
        self.started = 0

    def start(self):
        source = self.link
        if source != "test":
            source = look_up(source, fresh=self.failures > 0)
        self.process = subprocess.Popen(ffmpeg_command(source, self.wide, self.bitrate),
                                        stdout=subprocess.PIPE, bufsize=0)
        if not self.wanted:             # turned off meanwhile: nobody else saw this process
            self.process.kill()
        self.started = time.time()
        if shutil.which("caffeinate"):  # the Mac stays awake as long as this plays
            subprocess.Popen(["caffeinate", "-i", "-w", str(self.process.pid)])

    def stop(self):
        if self.process:
            self.process.kill()
            self.process.wait()
            self.process.stdout.close()
            self.process = None

    def read(self):
        """The next piece of the stream, or None when it can't be had any more."""
        while self.wanted and self.failures < RESTARTS:
            try:
                if not self.process:
                    self.start()
                    timeout = FIRST_DATA_TIMEOUT
                else:
                    timeout = DATA_TIMEOUT
                out = self.process.stdout
                if select.select([out], [], [], timeout)[0]:
                    data = os.read(out.fileno(), CHUNK)
                    if data:
                        return data
                    reason = "ended"
                else:
                    reason = "no data"
            except (RuntimeError, OSError, subprocess.TimeoutExpired) as e:
                reason = str(e)
            if not self.wanted:
                break
            if self.started and time.time() - self.started > 60:
                self.failures = 0
            self.failures += 1
            log(f"{self.link}: {reason} (try {self.failures} of {RESTARTS})")
            self.stop()
            time.sleep(1)
        return None


class Feed:
    """A stream kept at hand: what comes from its Source, read in a thread of its own.

    While a Wii plays it, everything is passed on. While none does, only the last
    seconds are kept, so that it can start at once when it is chosen."""

    def __init__(self, name, source):
        self.name, self.source = name, source
        self.pieces, self.size = collections.deque(), 0
        self.playing = False
        self.ended = False
        self.changed = threading.Condition()
        threading.Thread(target=self.fill, daemon=True).start()

    def fill(self):
        while True:
            data = self.source.read()
            with self.changed:
                if data:
                    self.pieces.append(data)
                    self.size += len(data)
                    while not self.playing and self.size > STORE:
                        self.size -= len(self.pieces.popleft())
                    self.changed.notify_all()
                    # the Wii takes no more for now: ffmpeg waits too
                    while self.playing and self.size > STORE and self.source.wanted:
                        self.changed.wait()
                if not data or not self.source.wanted:
                    self.ended = True
                    self.changed.notify_all()
                    break
        self.source.stop()

    def play(self):
        with self.changed:
            self.playing = True
            self.begin = True

    def leave(self):
        with self.changed:
            self.playing = False
            self.changed.notify_all()

    def stop(self):
        with self.changed:
            self.source.wanted = False
            process = self.source.process
            if process:
                process.kill()  # ends a read; the thread clears up
            self.changed.notify_all()

    def next(self, client):
        """The next piece for the Wii, or None: the stream has ended or the Wii is gone."""
        while True:
            with self.changed:
                if self.begin and self.pieces:
                    # the first piece has to begin with a full picture
                    data = b"".join(self.pieces)
                    start = data.find(SEQUENCE)
                    if start >= 0:
                        self.begin = False
                        data = data[start:]
                    self.pieces, self.size = collections.deque([data]), len(data)
                if self.pieces and not self.begin:
                    data = self.pieces.popleft()
                    self.size -= len(data)
                    self.changed.notify_all()
                    return data
                if self.ended:
                    return None
                self.changed.wait(0.25)
            # it has nothing more to say: when there's something to read, it is gone
            if select.select([client], [], [], 0)[0]:
                return None


class Feeds:
    """The streams at work: the one a Wii plays, those next to it, and the one it just left."""

    def __init__(self, bitrate):
        self.bitrate = bitrate
        self.idle = {}          # (link, wide): Feed
        self.playing = set()
        self.lock = threading.Lock()
        self.last = 0           # when the last Wii left
        threading.Thread(target=self.tidy, daemon=True).start()

    def make(self, name, link, wide):
        return Feed(name, Source(link, wide, self.bitrate))

    def take(self, name, link, wide):
        with self.lock:
            feed = self.idle.pop((link, wide), None)
        if feed and feed.ended:
            feed = None
        ready = bool(feed and feed.pieces)
        feed = feed or self.make(name, link, wide)
        feed.play()
        with self.lock:
            self.playing.add(feed)
        return feed, ready

    def give_back(self, feed):
        feed.leave()
        key = (feed.source.link, feed.source.wide)
        with self.lock:
            self.playing.discard(feed)
            self.last = time.time()
            old = self.idle.pop(key, None)
            if not feed.ended:
                self.idle[key] = feed
        if old:
            old.stop()

    def neighbours(self, channels, index, wide):
        """Starts the entries before and after index, and stops all others not played."""
        near = {}
        for i in (index + 1, index - 1):
            name, link = channels[i % len(channels)]
            if link != channels[index][1]:
                near[link, wide] = name
        with self.lock:
            old = [self.idle.pop(key) for key in list(self.idle)
                   if key not in near or self.idle[key].ended]
            for key, name in near.items():
                if key not in self.idle:
                    self.idle[key] = self.make(name, *key)
        for feed in old:
            feed.stop()

    def tidy(self):
        while True:
            time.sleep(1)
            with self.lock:
                if self.playing or not self.idle or time.time() - self.last < IDLE_AFTER:
                    continue
                old = list(self.idle.values())
                self.idle.clear()
            for feed in old:
                feed.stop()
            log("no Wii: all streams stopped")

    def stop(self):
        with self.lock:
            for feed in [*self.idle.values(), *self.playing]:
                feed.stop()


class Handler(BaseHTTPRequestHandler):
    timeout = 60    # a Wii that is gone without a word

    def do_GET(self):
        if not ipaddress.ip_address(self.client_address[0]).is_private:
            self.send_error(403)
            return
        url = urlsplit(self.path)
        channels = read_channels(self.server.channels)
        stream = re.fullmatch(r"/stream/(\d{1,6})", url.path)
        if url.path == "/":
            self.send_list(channels)
        elif url.path == "/ready":
            threading.Thread(target=get_ready, args=(channels,), daemon=True).start()
            self.send_response(200)
            self.send_header("X-Stream-Count", str(len(channels)))
            self.end_headers()
            self.wfile.write("".join(f"{name}\n" for name, link in channels).encode())
        elif stream and channels:
            index = int(stream.group(1)) % len(channels)
            wide = parse_qs(url.query).get("wide") == ["1"]
            if not slots.acquire(timeout=5):
                self.send_error(503, "Too many streams")
                return
            try:
                self.send_stream(channels, index, wide)
            finally:
                slots.release()
        else:
            self.send_error(404)

    def send_list(self, channels):
        body = "".join(f"{i}  {name}  {link}\n" for i, (name, link) in enumerate(channels)).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def send_stream(self, channels, index, wide):
        name, link = channels[index]
        feeds = self.server.feeds
        feed, ready = feeds.take(name, link, wide)
        begin, sent, near = time.time(), 0, False
        log(f"{name}: starting for {self.client_address[0]}, {'16:9' if wide else '4:3'}")
        try:
            # the answer waits for the stream: an error can still be told
            data = feed.next(self.connection)
            if not data:
                self.send_error(503, "The stream did not start")
                return
            log(f"{name}: first data after {time.time() - begin:.1f} s{' (was ready)' if ready else ''}")
            self.send_response(200)
            self.send_header("Content-Type", "video/mpeg")
            self.send_header("X-Stream-Count", str(len(channels)))
            self.send_header("X-Stream-Index", str(index))
            self.send_header("X-Stream-Name", name.encode().decode("latin-1"))
            self.end_headers()
            while data:
                self.wfile.write(data)
                sent += len(data)
                if not near and self.server.neighbours and time.time() - begin > NEIGHBOURS_AFTER:
                    near = True
                    feeds.neighbours(channels, index, wide)
                data = feed.next(self.connection)
        except OSError:
            pass    # the Wii has closed the stream
        finally:
            feeds.give_back(feed)
            log(f"{name}: closed after {time.time() - begin:.0f} s, {sent / 1e6:.1f} MB")

    def log_message(self, format, *args):
        pass


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def server_bind(self):
        # HTTPServer's own looks up this computer's name: 10 seconds on a Mac
        socketserver.TCPServer.server_bind(self)
        self.server_name, self.server_port = self.server_address[:2]


def main():
    parser = argparse.ArgumentParser(description="Streams for WiiFlow's Stream button")
    parser.add_argument("--port", type=int, default=8480)
    parser.add_argument("--bitrate", type=int, default=2500, help="kbit/s (default 2500)")
    parser.add_argument("--channels", default=os.path.join(HERE, "channels.txt"))
    parser.add_argument("--only-played", action="store_true",
                        help="don't keep the streams before and after the played one ready")
    args = parser.parse_args()
    missing = [tool for tool in ("ffmpeg", "yt-dlp", "deno") if not shutil.which(tool)]
    if missing:
        sys.exit(f"Not installed: {', '.join(missing)} (brew install {' '.join(missing)})")

    server = Server(("", args.port), Handler)
    server.channels, server.neighbours = args.channels, not args.only_played
    server.feeds = Feeds(args.bitrate)
    log(f"{len(read_channels(args.channels))} stream(s) on port {args.port}; Ctrl+C stops")
    signal.signal(signal.SIGTERM, signal.default_int_handler)   # as Ctrl+C: ends the ffmpegs
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.feeds.stop()


if __name__ == "__main__":
    main()
