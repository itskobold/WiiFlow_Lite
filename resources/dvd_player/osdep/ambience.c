/*
 * This file is part of MPlayer CE.
 *
 * MPlayer CE is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * MPlayer CE is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with MPlayer CE; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

/*
 * WiiFlow's rain and music, played on while a stream (which has no sound) is
 * shown. WiiFlow writes what to play into a file (Musicplayer::WriteState):
 *
 *   rain=FILE  rainvolume=0-255
 *   musicvolume=0-255  position=BYTES (in the first song)
 *   song=FILE  ... in playing order, starting with the current one
 *
 * mp3 only: the player has no Ogg Vorbis decoder.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>

#include <ogcsys.h>
#include <gccore.h>
#include <ogc/machine/processor.h>
#include <aesndlib.h>
#include <mad.h>
#include <ogc/lwp_watchdog.h>

#include "log_console.h"
#include "ambience.h"

#define BLOCK_SIZE	8192
#define BLOCKS		24		/* about a second: a slow read isn't heard */
#define INPUT_SIZE	(32 * 1024)
#define FADE_MS		3000
#define STACK_SIZE	(64 * 1024)
#define PRIORITY	72		/* above the stream's reader (70) and the picture */

typedef struct {
	FILE *f;
	struct mad_stream stream;
	struct mad_frame frame;
	struct mad_synth synth;
	bool open;
	bool ending;
	int synth_pos;
	u8 *input;

	/* a looped sound without the encoder's silence at its ends */
	bool loop;
	u32 first, length;		/* in samples; length 0: not known */
	u32 decoded;

	int rate;			/* of the blocks queued */
	int volume;
	AESNDPB *voice;
	u8 *blocks;
	int fill;
	volatile int play, queued;
} source;

static source rain, music;
static u8 silence[BLOCK_SIZE] ATTRIBUTE_ALIGN(32);

static char *list = NULL;		/* the file, cut into lines */
static char **songs = NULL;
static int song_count = 0, song = 0;
static long song_position = 0;

static u8 stack[STACK_SIZE] ATTRIBUTE_ALIGN(32);
static lwp_t thread = LWP_THREAD_NULL;
static volatile bool stopping = false;
static bool started = false;

static void voice_callback(AESNDPB *pb, u32 state, void *arg)
{
	source *s = arg;

	if (state != VOICE_STATE_STREAM)
		return;
	if (s->queued > 0) {
		AESND_SetVoiceBuffer(pb, s->blocks + s->play * BLOCK_SIZE, BLOCK_SIZE);
		s->play = (s->play + 1) % BLOCKS;
		s->queued--;
	} else
		AESND_SetVoiceBuffer(pb, silence, BLOCK_SIZE);
}

static u32 be32(const u8 *p)
{
	return ((u32)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

/* Past an ID3v2 tag (its cover picture can look like sound). */
static long sound_start(FILE *f)
{
	u8 h[10];

	fseek(f, 0, SEEK_SET);
	if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3))
		return 0;
	return 10 + ((h[6] & 0x7F) << 21 | (h[7] & 0x7F) << 14 | (h[8] & 0x7F) << 7 | (h[9] & 0x7F)) +
		((h[5] & 0x10) ? 10 : 0);
}

/* Where the sound starts and how long it is, from the Xing/LAME tag in the
   first frame, as in WiiFlow's Mp3Decoder::ReadGaplessInfo. */
static void read_gapless(source *s, long start)
{
	u8 *buf = s->input;
	int got;

	s->first = s->length = 0;
	fseek(s->f, start, SEEK_SET);
	got = fread(buf, 1, 512, s->f);
	if (got < 512 || buf[0] != 0xFF || (buf[1] & 0xE0) != 0xE0 || ((buf[1] >> 1) & 3) != 1)
		return;
	u32 samples = ((buf[1] >> 3) & 3) == 3 ? 1152 : 576;
	for (int t = 4; t < 200; t++) {
		if (memcmp(buf + t, "Xing", 4) && memcmp(buf + t, "Info", 4))
			continue;
		u32 flags = be32(buf + t + 4);
		if (!(flags & 1))
			return;
		u32 total = be32(buf + t + 8) * samples;
		int lame = t + 12 + ((flags & 2) ? 4 : 0) + ((flags & 4) ? 100 : 0) + ((flags & 8) ? 4 : 0);
		if (memcmp(buf + lame, "LAME", 4) && memcmp(buf + lame, "Lavc", 4) && memcmp(buf + lame, "Lavf", 4))
			return;
		u32 delay = (buf[lame + 21] << 4) | (buf[lame + 22] >> 4);
		u32 padding = ((buf[lame + 22] & 0x0F) << 8) | buf[lame + 23];
		if (total > delay + padding) {
			s->first = samples + delay + 529;
			s->length = total - delay - padding;
		}
		return;
	}
}

static void close_source(source *s)
{
	if (!s->open)
		return;
	mad_synth_finish(&s->synth);
	mad_frame_finish(&s->frame);
	mad_stream_finish(&s->stream);
	fclose(s->f);
	s->f = NULL;
	s->open = false;
}

static void start_decoder(source *s)
{
	mad_stream_init(&s->stream);
	mad_frame_init(&s->frame);
	mad_synth_init(&s->synth);
	s->synth.pcm.length = 0;
	s->synth_pos = 0;
	s->decoded = 0;
	s->ending = false;
}

static void rewind_source(source *s)
{
	mad_synth_finish(&s->synth);
	mad_frame_finish(&s->frame);
	mad_stream_finish(&s->stream);
	fseek(s->f, sound_start(s->f), SEEK_SET);
	start_decoder(s);
}

static bool open_source(source *s, const char *path, long position)
{
	long start;

	close_source(s);
	s->f = fopen(path, "rb");
	if (!s->f)
		return false;
	setvbuf(s->f, NULL, _IONBF, 0);		/* read in big pieces already */
	start = sound_start(s->f);
	s->first = s->length = 0;
	if (s->loop)
		read_gapless(s, start);
	fseek(s->f, position > start ? position : start, SEEK_SET);
	start_decoder(s);
	s->open = true;
	return true;
}

/* The next frame into synth. false: the end of the file. */
static bool next_frame(source *s)
{
	while (!stopping) {
		if (!s->stream.buffer || s->stream.error == MAD_ERROR_BUFLEN) {
			int left = s->stream.next_frame ? s->stream.bufend - s->stream.next_frame : 0;
			int got;

			if (s->ending)
				return false;
			if (left > 0)
				memmove(s->input, s->stream.next_frame, left);
			got = fread(s->input + left, 1, INPUT_SIZE - left, s->f);
			if (got <= 0) {
				memset(s->input + left, 0, MAD_BUFFER_GUARD);
				got = MAD_BUFFER_GUARD;
				s->ending = true;
			}
			mad_stream_buffer(&s->stream, s->input, left + got);
			s->stream.error = MAD_ERROR_NONE;
		}
		if (mad_frame_decode(&s->frame, &s->stream)) {
			if (s->stream.error == MAD_ERROR_BUFLEN || MAD_RECOVERABLE(s->stream.error))
				continue;
			return false;
		}
		mad_synth_frame(&s->synth, &s->frame);
		s->synth_pos = 0;
		return true;
	}
	return false;
}

static s16 to_s16(mad_fixed_t v)
{
	if (v >= MAD_F_ONE)
		return 32767;
	if (v <= -MAD_F_ONE)
		return -32767;
	return v >> (MAD_F_FRACBITS - 15);
}

enum { BLOCK_QUEUED, BLOCK_WAIT, BLOCK_NONE };

/* One block of stereo sound into the queue. BLOCK_NONE: the sound has ended. */
static int queue_block(source *s)
{
	s16 *out = (s16 *)(s->blocks + s->fill * BLOCK_SIZE);
	struct mad_pcm *pcm = &s->synth.pcm;
	int n = 0, max = BLOCK_SIZE / 4;
	bool again = false;
	u32 level;

	while (n < max) {
		if ((s->length && s->decoded >= s->first + s->length) ||
			(s->synth_pos >= pcm->length && !next_frame(s))) {
			if (!s->loop || again)
				break;
			again = true;	/* on into its start, without a gap */
			rewind_source(s);
			continue;
		}
		if ((int)pcm->samplerate != s->rate) {
			/* the voice has one rate: what is queued plays out first */
			if (n > 0)
				break;
			if (s->queued > 0)
				return BLOCK_WAIT;
			s->rate = pcm->samplerate;
			AESND_SetVoiceFrequency(s->voice, s->rate);
		}
		while (n < max && s->synth_pos < pcm->length) {
			int i = s->synth_pos++;

			if (s->length) {
				if (s->decoded >= s->first + s->length)
					break;
				if (s->decoded++ < s->first)
					continue;
			}
			out[n * 2] = to_s16(pcm->samples[0][i]);
			out[n * 2 + 1] = pcm->channels == 2 ? to_s16(pcm->samples[1][i]) : out[n * 2];
			n++;
		}
	}
	if (n == 0)
		return BLOCK_NONE;
	if (n < max)
		memset(out + n * 2, 0, (max - n) * 4);
	DCFlushRange(out, BLOCK_SIZE);
	s->fill = (s->fill + 1) % BLOCKS;
	_CPU_ISR_Disable(level);
	s->queued++;
	_CPU_ISR_Restore(level);
	return BLOCK_QUEUED;
}

/* The next song that opens; none at all: the music is over. */
static void next_song(void)
{
	for (int tries = 0; tries < song_count && !stopping; tries++) {
		song = (song + 1) % song_count;
		if (open_source(&music, songs[song], 0))
			return;
	}
	close_source(&music);
	song_count = 0;
	log_console_file_printf("[sound] no song plays\n");
}

static void set_volume(source *s, u32 ms)
{
	u32 v = s->volume;

	if (ms < FADE_MS)	/* squared: gentlest at the start, as in WiiFlow */
		v = (u64)v * ms * ms / ((u64)FADE_MS * FADE_MS);
	AESND_SetVoiceVolume(s->voice, v, v);
}

static void *play_loop(void *arg)
{
	u64 start = gettime();
	bool fading = true;
	int failed = 0;

	while (!stopping) {
		bool busy = false;

		if (fading) {
			u32 ms = ticks_to_millisecs(gettime() - start);

			set_volume(&rain, ms);
			set_volume(&music, ms);
			fading = ms < FADE_MS;
		}
		/* one block always stays free: the last one handed over is still playing */
		if (rain.open && rain.queued < BLOCKS - 1) {
			int ret = queue_block(&rain);

			if (ret == BLOCK_QUEUED) {
				failed = 0;
				busy = true;
			} else if (ret == BLOCK_NONE) {	/* again from the start */
				if (++failed > 3)
					close_source(&rain);
				else
					rewind_source(&rain);
				busy = true;
			}
		}
		if (music.open && music.queued < BLOCKS - 1) {
			int ret = queue_block(&music);

			if (ret == BLOCK_NONE)
				next_song();
			busy |= ret != BLOCK_WAIT;
		}
		if (!busy)
			usleep(20 * 1000);
	}
	return NULL;
}

static bool start_source(source *s)
{
	s->input = memalign(32, INPUT_SIZE + MAD_BUFFER_GUARD);
	s->blocks = memalign(32, BLOCKS * BLOCK_SIZE);
	if (!s->input || !s->blocks)
		return false;
	s->voice = AESND_AllocateVoiceWithArg(voice_callback, s);
	if (!s->voice)
		return false;
	s->rate = 44100;
	AESND_SetVoiceFormat(s->voice, VOICE_STEREO16);
	AESND_SetVoiceFrequency(s->voice, s->rate);
	AESND_SetVoiceVolume(s->voice, 0, 0);
	AESND_SetVoiceStream(s->voice, true);
	return true;
}

static int clamp_volume(const char *value)
{
	int v = atoi(value);

	return v < 0 ? 0 : v > 255 ? 255 : v;
}

/* usable: makes a path of WiiFlow's one of the player's, false when its drive isn't there */
void ambience_start(const char *list_file, bool (*usable)(char *path))
{
	const char *rain_file = NULL;
	FILE *f = fopen(list_file, "rb");
	long size;
	int lines = 0;

	if (!f) {
		log_console_file_printf("[sound] no list\n");
		return;
	}
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	fseek(f, 0, SEEK_SET);
	list = size > 0 ? malloc(size + 1) : NULL;
	if (!list || (long)fread(list, 1, size, f) != size) {
		fclose(f);
		return;
	}
	fclose(f);
	list[size] = 0;

	for (char *p = list; *p; p++)
		lines += *p == '\n';
	songs = malloc((lines + 1) * sizeof(char *));
	if (!songs)
		return;
	for (char *line = strtok(list, "\n"); line; line = strtok(NULL, "\n")) {
		if (!strncmp(line, "rain=", 5) && usable(line + 5))
			rain_file = line + 5;
		else if (!strncmp(line, "rainvolume=", 11))
			rain.volume = clamp_volume(line + 11);
		else if (!strncmp(line, "musicvolume=", 12))
			music.volume = clamp_volume(line + 12);
		else if (!strncmp(line, "position=", 9))
			song_position = atol(line + 9);
		else if (!strncmp(line, "song=", 5) && song_count <= lines && usable(line + 5))
			songs[song_count++] = line + 5;
	}

	AESND_Init();
	started = true;
	if (!start_source(&rain) || !start_source(&music)) {
		log_console_file_printf("[sound] not enough memory\n");
		ambience_stop();
		return;
	}
	rain.loop = true;
	if (rain_file && rain.volume > 0)
		open_source(&rain, rain_file, 0);
	if (song_count > 0 && music.volume > 0 && !open_source(&music, songs[0], song_position))
		next_song();
	log_console_file_printf("[sound] rain: %s, music: %d songs\n", rain.open ? "yes" : "no", song_count);

	stopping = false;
	LWP_CreateThread(&thread, play_loop, NULL, stack, STACK_SIZE, PRIORITY);
	AESND_SetVoiceStop(rain.voice, false);
	AESND_SetVoiceStop(music.voice, false);
	AESND_Pause(false);
}

/* Before the drives are unmounted. */
void ambience_stop(void)
{
	if (!started)
		return;
	started = false;
	stopping = true;
	if (thread != LWP_THREAD_NULL) {
		LWP_JoinThread(thread, NULL);
		thread = LWP_THREAD_NULL;
	}
	if (rain.voice)
		AESND_SetVoiceStop(rain.voice, true);
	if (music.voice)
		AESND_SetVoiceStop(music.voice, true);
	AESND_Pause(true);
	AESND_Reset();
	close_source(&rain);
	close_source(&music);
}
