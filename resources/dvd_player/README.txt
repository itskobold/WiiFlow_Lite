WiiFlow's DVD player
====================

Plays the DVD-Video in the drive. It is MPlayer CE
(https://github.com/itskobold/mplayer-ce, commit 4dd12f19) cut down to that: the
MPEG-1/2 video, AC-3, DTS, MPEG and LPCM audio, DVD menus (libdvdnav), CSS
(libdvdcss) and subtitle parts, without the other formats and protocols, USB drive
browsing and background video. GNU GPL version 2 or later, see LICENSE.

It is a program of its own, apps/wiiflow/bins/dvd_player.dol, because its code
and buffers don't fit in memory beside WiiFlow's. WiiFlow starts it when the disc
button finds a DVD-Video (_launchDiscTray, source/menu/menu_startup.cpp), and it
returns to WiiFlow.

What makes it start faster than MPlayer CE does:
 - a third of the size to load from the card
 - it takes over the disc WiiFlow has just spun up, instead of resetting the
   drive (DI_MountWarm, osdep/di.c); it does reset it if that fails
 - only the device with the data folder is mounted, no USB, GameCube card or
   IOS 202 search
 - the button map, menu and font are inside it (res/, osdep/resfs.c)
 - the log is kept in memory and written when it leaves

Arguments: see osdep/plat_gekko.c. WiiFlow's settings for it (wiiflow_lite.ini):

  [DVD]
  audio_language=en
  subtitle_language=en
  [DEBUG]
  dvd_log_sync=no      write the log line by line, to find a hang

The keys of the discs played and the log (dvdplayer.log, with the time each step
of the start took) are in <cache folder>/dvd.

Streams: with stream=ADDRESS[:PORT] it plays the streams of the server in
tools/stream_server instead of the disc (stream/stream_http.c), without their
sound. WiiFlow's rain and music go on meanwhile (osdep/ambience.c). B returns to
WiiFlow, HOME to its Home menu; left and right change the stream when there is
more than one. Its log is <cache folder>/stream/stream.log.

  [STREAM]
  server=192.168.0.10  the computer the server runs on; the Home menu has its
                       Stream button once this is set

Building: "make dvd_player" in the top folder, which copies it to out/bins. It
needs a current devkitPPC (built with r51-1, gcc 16.2.0) and libogc (3.2.1), and
devkitPro's ppc-freetype, ppc-libpng, ppc-brotli, ppc-bzip2 and ppc-zlib, not the
older ones the rest of WiiFlow is built with.
