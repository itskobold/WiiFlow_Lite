/****************************************************************************
 * The Stream button's player: live streams from tools/stream_server (MPEG-2
 * video over HTTP), decoded and drawn inside WiiFlow, so its music, soundscape and
 * network connection go on.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 ****************************************************************************/
#ifndef _STREAMPLAYER_HPP_
#define _STREAMPLAYER_HPP_

#include <gctypes.h>
#include <stddef.h>
#include <ogc/lwp.h>
#include <ogc/mutex.h>

enum StreamError
{
	STREAM_OK = 0,
	STREAM_NO_NETWORK,	// the Wii's own connection
	STREAM_NO_SERVER,	// nothing answers at the server's address
	STREAM_NO_STREAM,	// the server answers, but has no stream
	STREAM_BAD_VIDEO,	// not what this can show
	STREAM_NO_MEMORY
};

class StreamPlayer_
{
public:
	/* Starts the thread that brings the network up and then keeps the server ready. netUp is called
	   in that thread until it returns true. Does nothing when already started. */
	void Start(const char *server, bool wide, bool (*netUp)(void *), void *netUpData);
	/* Ends everything; before the network or IOS goes away. */
	void Shutdown(void);

	/* Connects and decodes the first pictures, ready to be shown. false: no memory */
	bool Open(int entry);
	/* To another entry, without waiting: Draw starts it once the threads have let go of the old one */
	void Switch(int entry);
	void Close(void);
	bool IsOpen(void) const { return open; }
	bool IsReady(void) const { return open && !switching && written - shown >= START_FRAMES; }
	u32 IdleFor(void) const;	// ms since it was opened or last drawn

	/* Once per frame drawn. false: nothing to show (yet) */
	bool Draw(int hz);

	int Entry(void) const { return switching ? nextEntry : entry; }
	int Count(void) const { return count; }
	/* a stream's title, from the server; empty while not known */
	const char *Name(int which) const { return which >= 0 && which < MAX_NAMES ? names[which] : ""; }
	/* tries in a row that failed, and why the last one did */
	int Failures(void) const { return failures; }
	StreamError Error(void) const { return error; }
	void ClearFailures(void) { failures = 0; }

	/* The threads' messages go to WiiFlow's log here, in the main thread: gprintf isn't made for
	   several threads at once */
	void FlushLog(void);

private:
	static const u32 WIDTH = 640;
	static const u32 HEIGHT = 480;
	static const u32 FPS = 30;
	/* the memory is taken in pieces: after a while in the menus there's enough free, but not in one */
	static const u32 RING_PIECE = 256 * 1024;
	static const u32 RING_PIECES = 12;
	static const u32 RING_SIZE = RING_PIECES * RING_PIECE;	// about 9 seconds
	static const u32 RING_REFILL = 256 * 1024;		// after running dry
	static const int MAX_NAMES = 32;
	static const u32 NAME_SIZE = 64;
	static const u32 FRAMES = 6;
	static const u32 START_FRAMES = FRAMES;	// decoded before the first is shown
	static const u32 FRAME_SIZE = WIDTH * HEIGHT * 3 / 2;

	static void *NetThread(void *obj);
	static void *DecodeThread(void *obj);
	void NetLoop(void);
	void DecodeLoop(void);
	void Session(void);
	void KeepReady(void);
	int Connect(void);
	int Request(int sock, const char *path);
	int Receive(int sock, void *buf, int len, u32 timeout, const volatile bool &go);
	void Failed(StreamError reason);
	void PutFrame(u8 *const *planes);
	bool Reserve(void);
	void Release(void);
	bool Begin(int newEntry);
	void LogClosed(void);
	void WriteLog(void);
	void SetName(int which, const char *name, size_t len);
	void Log(const char *format, ...) __attribute__((format(printf, 2, 3)));
	void DrawFrame(const u8 *frame);

	char host[64];
	u16 port;
	bool wide;
	bool (*netUp)(void *);
	void *netUpData;

	lwp_t netThread, decodeThread;
	volatile bool running;		// the net thread is to go on
	volatile bool netStarting;	// it is inside netUp
	volatile bool open;			// a stream is wanted, and has the memory
	volatile bool go;			// the threads are to work on it
	volatile bool decodeDone;	// the decode thread is at its end
	bool switching;				// waiting for the threads, for nextEntry
	int nextEntry;
	volatile bool inSession;	// the net thread uses the buffers
	bool decoding;				// the decode thread exists

	volatile int entry, count;
	volatile int failures;
	volatile StreamError error;
	char names[MAX_NAMES][NAME_SIZE];

	mutex_t logMutex;
	bool logReady;
	char logText[1024];
	volatile u32 logLength;
	u64 openTime;

	/* the compressed stream: written by the net thread, read by the decode thread. The counters
	   only grow (they wrap around together) */
	u8 *ring[RING_PIECES];
	volatile u32 ringIn, ringOut;

	/* pictures as textures: written by the decode thread, shown by the main thread */
	u8 *frames[FRAMES];
	volatile u32 written, shown;

	u64 lastDraw;
	u64 lastCall, writeTime;
	u32 longestPause;			// between two calls of Draw, ms
	u32 ticks;
	bool refilling;
	u32 heldFrames, drawnFrames;
	u64 statTime;
	u32 statFrames;
};

extern StreamPlayer_ StreamPlayer;

#endif
