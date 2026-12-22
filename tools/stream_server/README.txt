Streams for WiiFlow's Stream button
===================================

The Wii can't open YouTube itself. This runs on a computer in the same network,
gets the live streams listed in channels.txt with yt-dlp and turns them into what
WiiFlow can play: MPEG-2, 640x480, 30 frames a second, no sound.

Needs Python 3, and on a Mac: brew install ffmpeg yt-dlp deno
YouTube changes often: when nothing opens any more, "brew upgrade yt-dlp" first.

Start it, and leave it running:

    python3 stream_server.py

macOS may ask whether Python may accept connections: allow it. The Mac doesn't go
to sleep while a stream plays, but it has to be awake when one is opened.

WiiFlow brings its network up when it starts and tells this server once a minute
that it is on, so the streams are looked up beforehand. Opening its Home menu
already starts the stream, for half a minute, to have it there for the button.

Streams: one per line in channels.txt, read again each time one is opened.

On the Wii, in wiiflow_lite.ini, with the computer's address (give it a fixed one
in the router):

    [STREAM]
    server=192.168.0.10

Options: --port (8480; on the Wii then server=address:port), --bitrate (2500
kbit/s; less if the Wii's network is too slow), --channels FILE.
