/****************************************************************************
 * The Stream button's player, see StreamPlayer.hpp
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 ****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <errno.h>
#include <network.h>
#include <gccore.h>
#include <ogc/lwp_watchdog.h>

#include "StreamPlayer.hpp"
#include "gecko/gecko.hpp"
#include "memory/mem2.hpp"

extern "C"
{
#include "libmpeg2/mpeg2.h"
void mpeg2_malloc_hooks(void *alloc_func(unsigned, mpeg2_alloc_t), int free_func(void *));
}

#define DEFAULT_PORT		8480
#define CONNECT_TIMEOUT		4000	// ms
#define CONNECT_ATTEMPT		800		// a lost packet costs 3 s: a new socket is faster
#define LOG_INTERVAL		5000	// between two writes to the SD card while a stream plays
#define HEADER_TIMEOUT		45000	// the server has to find and start the stream
#define DATA_TIMEOUT		15000
/* At first the server has seconds of video to send at once: a pause means the connection is stuck
   (seen on the Wii's first one after its start), and a new one is faster than waiting */
#define START_TIMEOUT		3000
#define START_SIZE			(64 * 1024)
#define READY_INTERVAL		60000	// between two reminders to the server
#define RETRY_DELAY			1000
#define READ_CHUNK			(16 * 1024)
/* plain numbers: libogc's network.h and newlib's fcntl.h disagree on O_NONBLOCK */
#define IOS_F_SETFL			4
#define IOS_NONBLOCK		4

StreamPlayer_ StreamPlayer;

static u8 netStack[16 * 1024] ATTRIBUTE_ALIGN(32);
static u8 decodeStack[32 * 1024] ATTRIBUTE_ALIGN(32);

static u32 msSince(u64 start)
{
	return ticks_to_millisecs(gettime() - start);
}

/* The decoder's memory. libmpeg2 doesn't check whether it gets any, and crashes without: so it is
   all taken before the stream starts (Reserve), and handed out here. For 640x480 it asks for its
   state and a buffer (1.2 MB) and for three pictures (450 KB each, in three parts) */
static struct
{
	u8 *start;
	u32 size, used;
} decoderMem[4] =
{
	{ NULL, 1300 * 1024, 0 }, { NULL, 480 * 1024, 0 }, { NULL, 480 * 1024, 0 }, { NULL, 480 * 1024, 0 }
};

/* left free in MEM1 for everything else */
#define MEM1_SPARE			(3 * 1024 * 1024)

static void *decoderAlloc(unsigned size, mpeg2_alloc_t)
{
	size = (size + 63) & ~63u;
	for(auto &mem : decoderMem)
	{
		if(size > mem.size - mem.used)
			continue;
		void *p = mem.start + mem.used;
		mem.used += size;
		return p;
	}
	return NULL;
}

static int decoderFree(void *)
{
	return 1;// goes with the rest, in Close
}

/************************************* used by the main thread *************************************/

void StreamPlayer_::Start(const char *server, bool wideScreen, bool (*up)(void *), void *upData)
{
	if(running)
		return;
	const char *colon = strchr(server, ':');
	size_t len = colon != NULL ? (size_t)(colon - server) : strlen(server);
	if(len >= sizeof(host))
		len = sizeof(host) - 1;
	memcpy(host, server, len);
	host[len] = '\0';
	port = colon != NULL && atoi(colon + 1) > 0 ? atoi(colon + 1) : DEFAULT_PORT;
	wide = wideScreen;
	netUp = up;
	netUpData = upData;
	if(count < 1)
		count = 1;
	if(!logReady)
		logReady = LWP_MutexInit(&logMutex, false) == 0;
	netStarting = false;
	inSession = false;
	running = true;
	if(LWP_CreateThread(&netThread, NetThread, this, netStack, sizeof(netStack), 62) < 0)
		running = false;
}

void StreamPlayer_::Shutdown(void)
{
	Close();
	if(!running)
		return;
	FlushLog();
	running = false;
	while(netStarting)
	{
		net_deinit();// gives up what the thread waits for
		usleep(1000);
	}
	LWP_JoinThread(netThread, NULL);
}

bool StreamPlayer_::Open(int newEntry)
{
	Close();
	if(!running)
		return false;
	if(!Reserve())
	{
		gprintf("Stream: not enough memory, MEM1 %u and MEM2 %u free (%u in one piece)\n", MEM1_freesize(),
			MEM2_freesize(), MEM2_largestFree());
		Release();
		error = STREAM_NO_MEMORY;
		return false;
	}
	LogToSD_Hold(true);// from here the net thread writes it
	longestPause = 0;
	lastCall = 0;
	return Begin(newEntry);
}

/* the memory is there, and no thread uses it */
bool StreamPlayer_::Begin(int newEntry)
{
	gprintf("Stream: opening entry %i, MEM1 %u and MEM2 %u free\n", newEntry + 1, MEM1_freesize(), MEM2_freesize());
	for(auto &mem : decoderMem)
		mem.used = 0;
	switching = false;
	ringIn = 0;
	ringOut = 0;
	written = 0;
	shown = 0;
	ticks = 0;
	heldFrames = drawnFrames = 0;
	refilling = false;
	entry = newEntry > 0 ? newEntry : 0;
	failures = 0;
	error = STREAM_OK;
	openTime = gettime();
	lastDraw = openTime;
	writeTime = openTime;
	decodeDone = false;
	open = true;
	go = true;
	decoding = LWP_CreateThread(&decodeThread, DecodeThread, this, decodeStack, sizeof(decodeStack), 45) >= 0;
	if(!decoding)
	{
		Close();
		return false;
	}
	return true;
}

void StreamPlayer_::Switch(int newEntry)
{
	if(!open)
	{
		Open(newEntry);
		return;
	}
	nextEntry = newEntry > 0 ? newEntry : 0;
	switching = true;
	go = false;
}

void StreamPlayer_::LogClosed(void)
{
	FlushLog();
	gprintf("Stream: closed after %u ms, %u pictures shown, %u times held, longest pause %u ms\n", msSince(openTime),
		drawnFrames, heldFrames, longestPause);
	longestPause = 0;
}

void StreamPlayer_::Close(void)
{
	if(!open)
		return;
	go = false;
	if(decoding)
		LWP_JoinThread(decodeThread, NULL);
	decoding = false;
	while(inSession)
		usleep(1000);
	open = false;
	switching = false;
	LogClosed();
	LogToSD_Hold(false);
	Release();
}

/* the largest first. false: not all of it could be had (Release gives back the rest) */
bool StreamPlayer_::Reserve(void)
{
	bool ok = true;
	for(auto &mem : decoderMem)
	{
		mem.start = (u8 *)MEM2_or_MEM1_alloc(mem.size, MEM1_SPARE);
		mem.used = 0;
		ok = ok && mem.start != NULL;
	}
	for(u32 i = 0; i < FRAMES; ++i)
	{
		frames[i] = ok ? (u8 *)MEM2_or_MEM1_alloc(FRAME_SIZE, MEM1_SPARE) : NULL;
		ok = ok && frames[i] != NULL;
	}
	for(u32 i = 0; i < RING_PIECES; ++i)
	{
		ring[i] = ok ? (u8 *)MEM2_or_MEM1_alloc(RING_PIECE, MEM1_SPARE) : NULL;
		ok = ok && ring[i] != NULL;
	}
	return ok;
}

void StreamPlayer_::Release(void)
{
	for(auto &mem : decoderMem)
	{
		MEM2_or_MEM1_free(mem.start);
		mem.start = NULL;
	}
	for(u32 i = 0; i < FRAMES; ++i)
	{
		MEM2_or_MEM1_free(frames[i]);
		frames[i] = NULL;
	}
	for(u32 i = 0; i < RING_PIECES; ++i)
	{
		MEM2_or_MEM1_free(ring[i]);
		ring[i] = NULL;
	}
}

u32 StreamPlayer_::IdleFor(void) const
{
	return open ? msSince(lastDraw) : 0;
}

void StreamPlayer_::Log(const char *format, ...)
{
	if(!logReady)
		return;
	va_list args;
	va_start(args, format);
	LWP_MutexLock(logMutex);
	u32 room = sizeof(logText) - logLength;
	int len = vsnprintf(logText + logLength, room, format, args);
	if(len > 0)// too long: cut off
		logLength = logLength + ((u32)len < room ? (u32)len : room - 1);
	LWP_MutexUnlock(logMutex);
	va_end(args);
}

void StreamPlayer_::FlushLog(void)
{
	static char text[sizeof(logText)];
	if(logLength == 0)
		return;
	LWP_MutexLock(logMutex);
	memcpy(text, logText, logLength);
	text[logLength] = '\0';
	logLength = 0;
	LWP_MutexUnlock(logMutex);
	gprintf("%s", text);
}

bool StreamPlayer_::Draw(int hz)
{
	FlushLog();
	u64 now = gettime();
	if(lastCall != 0 && msSince(lastCall) < 2000 && msSince(lastCall) > longestPause)// longer: it wasn't on screen
		longestPause = msSince(lastCall);
	lastCall = now;
	if(switching)
	{
		if(inSession || (decoding && !decodeDone))
			return false;
		if(decoding)
			LWP_JoinThread(decodeThread, NULL);
		decoding = false;
		LogClosed();
		Begin(nextEntry);
		return false;
	}
	if(!open || written == shown || (drawnFrames == 0 && !IsReady()))
		return false;
	if(drawnFrames == 0)// the first picture's time starts now
	{
		drawnFrames = 1;
		lastDraw = now;
		statTime = now;
		statFrames = 1;
		gprintf("Stream: first picture %u ms after opening\n", msSince(openTime));
	}
	/* the screen's refreshes since the last call: this is called right after one */
	u32 passed = (ticks_to_microsecs(now - lastDraw) * hz + 500000) / 1000000;
	lastDraw = now;
	if(passed > (u32)hz / 4)// something held WiiFlow up: go on from here
		passed = hz / 4;
	ticks += passed * FPS;
	if(refilling && (ringIn - ringOut >= RING_REFILL || written - shown >= FRAMES))
		refilling = false;
	while(ticks >= (u32)hz)
	{
		if(refilling || written - shown < 2)
		{
			if(!refilling)
				heldFrames++;
			/* no next picture. With nothing left to decode either, wait for a little store of it */
			if(ringIn - ringOut < READ_CHUNK)
				refilling = true;
			ticks = 0;
			break;
		}
		ticks -= hz;
		shown = shown + 1;// the graphics chip is done with it: CVideo::render waits
		drawnFrames++;
	}
	if(msSince(statTime) >= 10000)
	{
		gprintf("Stream: %u pictures in %u ms, %u%% stored, %u decoded ahead, %u times held\n", drawnFrames - statFrames,
			msSince(statTime), (ringIn - ringOut) / (RING_SIZE / 100), written - shown - 1, heldFrames);
		statTime = gettime();
		statFrames = drawnFrames;
	}
	DrawFrame(frames[shown % FRAMES]);
	return true;
}

/************************************* the net thread *************************************/

void *StreamPlayer_::NetThread(void *obj)
{
	((StreamPlayer_ *)obj)->NetLoop();
	return NULL;
}

void StreamPlayer_::Failed(StreamError reason)
{
	error = reason;
	failures = failures + 1;
	Log("Stream: try %i failed (reason %i)\n", failures, reason);
}

void StreamPlayer_::NetLoop(void)
{
	bool up = false, told = false;
	u64 readyTime = 0;

	while(running)
	{
		bool failed = false;
		if(!up)
		{
			u64 start = gettime();
			netStarting = true;
			up = netUp(netUpData);
			netStarting = false;
			if(!running)
				break;
			Log("Stream: network %s after %u ms\n", up ? "up" : "not up", msSince(start));
			if(!up)
			{
				Failed(STREAM_NO_NETWORK);
				failed = true;
			}
		}
		else
		{
			/* inSession before the look at go: Close clears go first, then waits for inSession */
			inSession = true;
			if(go)
			{
				int before = failures;
				Session();
				failed = go && failures != before;
			}
			else if(!open && (!told || msSince(readyTime) >= READY_INTERVAL))
			{
				inSession = false;
				KeepReady();
				told = true;
				readyTime = gettime();
			}
			inSession = false;
		}
		for(u32 waited = 0; running && waited < (failed ? RETRY_DELAY : 20); waited += 20)
			usleep(20 * 1000);
	}
}

/* Has the server look the streams up beforehand, so that one starts at once later */
void StreamPlayer_::KeepReady(void)
{
	int sock = Connect();
	if(sock < 0)
		return;
	/* the answer: a title per line, in the order of the entries */
	static char text[MAX_NAMES * NAME_SIZE];
	int got = 0, ret = 0;
	if(Request(sock, "/ready") == 0)
		while(got < (int)sizeof(text) - 1 && (ret = Receive(sock, text + got, sizeof(text) - 1 - got, CONNECT_TIMEOUT, running)) > 0)
			got += ret;
	net_close(sock);
	if(ret < 0)
		return;
	text[got] = '\0';
	int which = 0;
	for(const char *line = text; *line != '\0' && which < MAX_NAMES; which++)
	{
		size_t len = strcspn(line, "\n");
		SetName(which, line, len);
		line += len;
		if(*line == '\n')
			line++;
	}
}

void StreamPlayer_::SetName(int which, const char *name, size_t len)
{
	if(which < 0 || which >= MAX_NAMES)
		return;
	if(len >= NAME_SIZE)
		for(len = NAME_SIZE - 1; len > 0 && (name[len] & 0xC0) == 0x80; len--);// whole UTF-8 letters
	if(strncmp(names[which], name, len) == 0 && names[which][len] == '\0')
		return;// the main thread may be reading it
	names[which][len] = '\0';
	memcpy(names[which], name, len);
}

int StreamPlayer_::Connect(void)
{
	struct sockaddr_in addr;
	u64 start = gettime();

	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	if(!inet_aton(host, &addr.sin_addr))
	{
		struct hostent *found = net_gethostbyname(host);
		if(found == NULL || found->h_addr_list == NULL || found->h_addr_list[0] == NULL)
			return -1;
		memcpy(&addr.sin_addr, found->h_addr_list[0], sizeof(addr.sin_addr));
	}
	bool wanted = go;
	while(running && go == wanted && msSince(start) < CONNECT_TIMEOUT)
	{
		u64 attempt = gettime();
		s32 sock = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
		if(sock < 0)
		{
			Log("Stream: no socket (%i)\n", sock);
			return -1;
		}
		net_fcntl(sock, IOS_F_SETFL, IOS_NONBLOCK);
		while(running && go == wanted && msSince(attempt) < CONNECT_ATTEMPT)
		{
			s32 ret = net_connect(sock, (struct sockaddr *)&addr, sizeof(addr));
			if(ret >= 0 || ret == -EISCONN)
				return sock;
			if(ret != -EINPROGRESS && ret != -EALREADY)
			{
				Log("Stream: connect %i\n", ret);
				net_close(sock);
				return -1;
			}
			usleep(5 * 1000);
		}
		net_close(sock);
	}
	return -1;
}

/* >0: bytes read, 0: closed by the server, <0: error, too late, or go turned false */
int StreamPlayer_::Receive(int sock, void *buf, int len, u32 timeout, const volatile bool &go)
{
	u64 start = gettime();
	while(running && go)
	{
		s32 ret = net_recv(sock, buf, len, 0);
		if(ret != -EAGAIN)
			return ret;
		if(msSince(start) > timeout)
			return -ETIMEDOUT;
		usleep(3 * 1000);
	}
	return -EINTR;
}

static bool headerValue(const char *headers, const char *key, int &value)
{
	const char *p = strstr(headers, key);
	if(p == NULL)
		return false;
	value = atoi(p + strlen(key));
	return true;
}

/* 0: what follows on the socket is the answer's contents */
int StreamPlayer_::Request(int sock, const char *path)
{
	char buf[1024];
	bool stream = go;
	int got = 0, value;

	int len = snprintf(buf, sizeof(buf), "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path, host);
	if(net_send(sock, buf, len, 0) != len)
		return -1;
	/* one byte at a time: what comes after the headers is the stream */
	buf[0] = '\0';
	while(got < (int)sizeof(buf) - 1)
	{
		if(Receive(sock, buf + got, 1, stream ? HEADER_TIMEOUT : CONNECT_TIMEOUT, stream ? go : running) != 1)
			return -1;
		buf[++got] = '\0';
		if(got >= 4 && memcmp(buf + got - 4, "\r\n\r\n", 4) == 0)
			break;
	}
	if(strncmp(buf, "HTTP/1.", 7) != 0 || atoi(buf + 9) != 200)
	{
		buf[strcspn(buf, "\r\n")] = '\0';
		Log("Stream: the server answered: %s\n", buf);
		return -1;
	}
	if(headerValue(buf, "X-Stream-Count: ", value) && value > 0)
		count = value;
	if(stream && headerValue(buf, "X-Stream-Index: ", value))
	{
		entry = value;
		const char *name = strstr(buf, "X-Stream-Name: ");
		if(name != NULL)
			SetName(value, name + 15, strcspn(name + 15, "\r\n"));
	}
	return 0;
}

/* The log goes to the SD card here, when there's enough of the stream in store for the delay, and not
   while it starts: the main thread's pictures and the music go on */
void StreamPlayer_::WriteLog(void)
{
	if(LogToSD_Held() == 0 || msSince(writeTime) < LOG_INTERVAL || ringIn - ringOut < RING_SIZE / 4)
		return;
	LogToSD_Write();
	writeTime = gettime();
}

/* One connection to the stream, until it isn't wanted any more or breaks off */
void StreamPlayer_::Session(void)
{
	char path[48];
	u64 start = gettime();
	int sock = Connect();
	if(sock < 0)
	{
		if(go)
			Failed(STREAM_NO_SERVER);
		return;
	}
	u32 connected = msSince(start);
	snprintf(path, sizeof(path), "/stream/%i?wide=%i", entry, wide ? 1 : 0);
	if(Request(sock, path) < 0)
	{
		net_close(sock);
		if(go)
			Failed(STREAM_NO_STREAM);
		return;
	}
	Log("Stream: entry %i of %i connected after %u ms, answered after %u\n", entry + 1, count, connected, msSince(start));
	u32 received = 0;
	while(running && go)
	{
		WriteLog();
		u32 room = RING_SIZE - (ringIn - ringOut);
		if(room < READ_CHUNK)
		{
			usleep(10 * 1000);
			continue;
		}
		u32 pos = ringIn % RING_PIECE;
		u32 len = RING_PIECE - pos < READ_CHUNK ? RING_PIECE - pos : READ_CHUNK;
		int ret = Receive(sock, ring[ringIn % RING_SIZE / RING_PIECE] + pos, len, received < START_SIZE ? START_TIMEOUT : DATA_TIMEOUT, go);
		if(ret <= 0)
		{
			if(go && running)
			{
				Log("Stream: broke off after %u bytes (%i)\n", received, ret);
				Failed(STREAM_NO_STREAM);
			}
			break;
		}
		ringIn = ringIn + ret;
		received += ret;
		if(received > RING_REFILL)
			failures = 0;
	}
	net_close(sock);
}

/************************************* the decode thread *************************************/

void *StreamPlayer_::DecodeThread(void *obj)
{
	((StreamPlayer_ *)obj)->DecodeLoop();
	((StreamPlayer_ *)obj)->decodeDone = true;
	return NULL;
}

void StreamPlayer_::DecodeLoop(void)
{
	mpeg2_malloc_hooks(decoderAlloc, decoderFree);
	mpeg2dec_t *decoder = mpeg2_init();
	if(decoder == NULL)
	{
		Failed(STREAM_BAD_VIDEO);
		return;
	}
	const mpeg2_info_t *info = mpeg2_info(decoder);
	u32 taken = 0;// what the decoder is reading in the ring
	bool usable = false;
	bool unusable = false;// a picture of another size would need more memory than there is

	while(go && !unusable)
	{
		switch(mpeg2_parse(decoder))
		{
			case STATE_BUFFER:
			{
				ringOut = ringOut + taken;
				taken = 0;
				while(go && ringIn == ringOut)
					usleep(4 * 1000);
				if(!go)
					break;
				u8 *data = ring[ringOut % RING_SIZE / RING_PIECE] + ringOut % RING_PIECE;
				taken = ringIn - ringOut;
				if(taken > RING_PIECE - ringOut % RING_PIECE)
					taken = RING_PIECE - ringOut % RING_PIECE;
				if(taken > READ_CHUNK)
					taken = READ_CHUNK;
				mpeg2_buffer(decoder, data, data + taken);
				break;
			}
			case STATE_SEQUENCE:
			case STATE_SEQUENCE_MODIFIED:
				usable = info->sequence->width == WIDTH && info->sequence->height == HEIGHT
					&& info->sequence->chroma_width == WIDTH / 2 && info->sequence->chroma_height == HEIGHT / 2;
				if(!usable)
				{
					unusable = true;
					Log("Stream: %ux%u video isn't supported\n", info->sequence->width, info->sequence->height);
					Failed(STREAM_BAD_VIDEO);
				}
				break;
			case STATE_SLICE:
			case STATE_END:
			case STATE_INVALID_END:
				if(usable && info->display_fbuf != NULL)
					PutFrame(info->display_fbuf->buf);
				break;
			default:
				break;
		}
	}
	mpeg2_close(decoder);
}

/* an I8 texture: tiles of 8x4 pixels. A double is moved unchanged, 8 bytes at a time */
static void tile(const u8 *src, u8 *dst, u32 width, u32 height)
{
	double *out = (double *)dst;
	for(u32 y = 0; y < height; y += 4, src += width * 4)
	{
		const double *a = (const double *)src;
		const double *b = (const double *)(src + width);
		const double *c = (const double *)(src + width * 2);
		const double *d = (const double *)(src + width * 3);
		for(u32 x = 0; x < width; x += 8)
		{
			*out++ = *a++;
			*out++ = *b++;
			*out++ = *c++;
			*out++ = *d++;
		}
	}
}

void StreamPlayer_::PutFrame(u8 *const *planes)
{
	while(go && written - shown >= FRAMES)
		usleep(4 * 1000);
	if(!go)
		return;
	u8 *frame = frames[written % FRAMES];
	tile(planes[0], frame, WIDTH, HEIGHT);
	tile(planes[1], frame + WIDTH * HEIGHT, WIDTH / 2, HEIGHT / 2);
	tile(planes[2], frame + WIDTH * HEIGHT * 5 / 4, WIDTH / 2, HEIGHT / 2);
	DCFlushRange(frame, FRAME_SIZE);
	written = written + 1;
	if(written == START_FRAMES)
		Log("Stream: ready %u ms after opening\n", msSince(openTime));
}
