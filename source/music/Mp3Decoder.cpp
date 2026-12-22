/***************************************************************************
 * Copyright (C) 2010
 * by Dimok
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any
 * damages arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any
 * purpose, including commercial applications, and to alter it and
 * redistribute it freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you
 * must not claim that you wrote the original software. If you use
 * this software in a product, an acknowledgment in the product
 * documentation would be appreciated but is not required.
 *
 * 2. Altered source versions must be plainly marked as such, and
 * must not be misrepresented as being the original software.
 *
 * 3. This notice may not be removed or altered from any source
 * distribution.
 *
 * for WiiXplorer 2010
 ***************************************************************************/
#include <string>
#include <string.h>
#include <limits.h>
#include <unistd.h>
#include <math.h>

#include "Mp3Decoder.hpp"
#include "memory/mem2.hpp"

#define MP3_READ_BLOCKS	8	// the file is read in pieces of 64 KB

Mp3Decoder::Mp3Decoder(const char * filepath)
	: SoundDecoder(filepath)
{
	SoundType = SOUND_MP3;
	ReadBuffer = NULL;
	GaplessStart = 0;
	GaplessLength = 0;
	DecodedPos = 0;
	GaplessOff = false;
	mad_timer_reset(&Timer);
	mad_stream_init(&Stream);
	mad_frame_init(&Frame);
	mad_synth_init(&Synth);

	if(!file_fd)
		return;

	MoreBlocks();
	OpenFile();
}

Mp3Decoder::Mp3Decoder(const u8 * snd, int len)
	: SoundDecoder(snd, len)
{
	SoundType = SOUND_MP3;
	ReadBuffer = NULL;
	GaplessStart = 0;
	GaplessLength = 0;
	DecodedPos = 0;
	GaplessOff = false;
	mad_timer_reset(&Timer);
	mad_stream_init(&Stream);
	mad_frame_init(&Frame);
	mad_synth_init(&Synth);

	if(!file_fd)
		return;

	OpenFile();
}

Mp3Decoder::~Mp3Decoder()
{
	ExitRequested = true;
	while(Decoding)
		usleep(100);

	mad_synth_finish(&Synth);
	mad_frame_finish(&Frame);
	mad_stream_finish(&Stream);

	MEM2_free(ReadBuffer);
}

void Mp3Decoder::OpenFile()
{
	GuardPtr = NULL;
	ReadBuffer = (u8 *)MEM2_memalign(32, SoundBlockSize * MP3_READ_BLOCKS);
	if(!ReadBuffer)
	{
		if(file_fd)
			delete file_fd;
		file_fd = NULL;
		return;
	}

	u8 dummybuff[4096];
	int ret = Read((u8 *) &dummybuff, 4096);
	if(ret <= 0)
	{
		if(file_fd)
			delete file_fd;
		file_fd = NULL;
		return;
	}

	SampleRate = (u32) Frame.header.samplerate;
	Format = ((MAD_NCHANNELS(&Frame.header) == 2) ? VOICE_STEREO_16BIT : VOICE_MONO_16BIT);
	ReadGaplessInfo();
	Rewind();
	Decode();
}

static inline u32 be32(const u8 *p)
{
	return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

/* The first frame of a LAME (or FFmpeg) encoded mp3 is a silent "Xing"/"Info" frame. With its
   frame count and the LAME tag's encoder delay and padding it gives where the sound starts and
   ends: start = that frame + delay + the decoder's own 529 samples. */
void Mp3Decoder::ReadGaplessInfo()
{
	GaplessStart = 0;
	GaplessLength = 0;
	if(!file_fd)
		return;
	u8 *buf = (u8 *)MEM2_memalign(32, 4096);
	if(!buf)
		return;
	file_fd->rewind();
	int got = file_fd->read(buf, 4096);
	u32 pos = 0;
	if(got >= 10 && memcmp(buf, "ID3", 3) == 0)// skip an ID3v2 tag
	{
		u32 tagLen = ((buf[6] & 0x7F) << 21) | ((buf[7] & 0x7F) << 14) | ((buf[8] & 0x7F) << 7) | (buf[9] & 0x7F);
		pos = tagLen + 10 + ((buf[5] & 0x10) ? 10 : 0);
		file_fd->seek(pos, SEEK_SET);
		got = file_fd->read(buf, 4096);
		pos = 0;
	}
	/* the first frame header */
	while(got > 4 && pos + 4 < (u32)got && !(buf[pos] == 0xFF && (buf[pos + 1] & 0xE0) == 0xE0))
		++pos;
	if(got > 4 && pos + 4 < (u32)got && ((buf[pos + 1] >> 1) & 3) == 1)// Layer III
	{
		bool mpeg1 = ((buf[pos + 1] >> 3) & 3) == 3;
		u32 frameSamples = mpeg1 ? 1152 : 576;
		/* the tag sits right after the side information */
		u32 end = pos + 200 < (u32)got ? pos + 200 : (u32)got;
		for(u32 t = pos + 4; t + 4 <= end; ++t)
		{
			if(memcmp(buf + t, "Xing", 4) != 0 && memcmp(buf + t, "Info", 4) != 0)
				continue;
			u32 flags = be32(buf + t + 4);
			if(!(flags & 1))// no frame count
				break;
			u32 frames = be32(buf + t + 8);
			u32 lame = t + 8;// past the fields the flags say are there
			if(flags & 1) lame += 4;
			if(flags & 2) lame += 4;
			if(flags & 4) lame += 100;
			if(flags & 8) lame += 4;
			if(lame + 24 > (u32)got)
				break;
			if(memcmp(buf + lame, "LAME", 4) != 0 && memcmp(buf + lame, "Lavc", 4) != 0 && memcmp(buf + lame, "Lavf", 4) != 0)
				break;
			u32 delay = (buf[lame + 21] << 4) | (buf[lame + 22] >> 4);
			u32 padding = ((buf[lame + 22] & 0x0F) << 8) | buf[lame + 23];
			u32 total = frames * frameSamples;
			if(frames > 0 && total > delay + padding)
			{
				GaplessStart = frameSamples + delay + 529;
				GaplessLength = total - delay - padding;
			}
			break;
		}
	}
	MEM2_free(buf);
	file_fd->rewind();
}

int Mp3Decoder::Rewind()
{
	mad_synth_finish(&Synth);
	mad_frame_finish(&Frame);
	mad_stream_finish(&Stream);
	mad_timer_reset(&Timer);
	mad_stream_init(&Stream);
	mad_frame_init(&Frame);
	mad_synth_init(&Synth);
	SynthPos = 0;
	GuardPtr = NULL;
	DecodedPos = 0;
	GaplessOff = false;

	if(!file_fd)
		return -1;

	return SoundDecoder::Rewind();
}

static inline s16 FixedToShort(mad_fixed_t Fixed)
{
	/* Clipping */
	if(Fixed>=MAD_F_ONE)
		return(SHRT_MAX);
	if(Fixed<=-MAD_F_ONE)
		return(-SHRT_MAX);

	Fixed=Fixed>>(MAD_F_FRACBITS-15);
	return((s16)Fixed);
}

int Mp3Decoder::Read(u8 * buffer, int buffer_size)
{
	if(!file_fd)
		return -1;

	if(Format == VOICE_STEREO_16BIT)
		buffer_size &= ~0x0003;
	else
		buffer_size &= ~0x0001;

	u8 * write_pos = buffer;
	u8 * write_end = buffer+buffer_size;
	bool gapless = Loop && GaplessLength > 0 && !GaplessOff;// only a looped sound: songs play as they always have

	while(1)
	{
		while(SynthPos < Synth.pcm.length)
		{
			if(write_pos >= write_end)
				return write_pos-buffer;
			if(gapless)
			{
				if(DecodedPos < GaplessStart)// the encoder's and decoder's silence
				{
					++DecodedPos;
					++SynthPos;
					continue;
				}
				if(DecodedPos >= GaplessStart + GaplessLength)// the encoder's padding: the end
					return write_pos-buffer;
			}
			++DecodedPos;

			*((s16 *)write_pos) = FixedToShort(Synth.pcm.samples[0][SynthPos]);
			write_pos += 2;

			if(MAD_NCHANNELS(&Frame.header) == 2)
			{
				*((s16 *)write_pos) = FixedToShort(Synth.pcm.samples[1][SynthPos]);
				write_pos += 2;
			}
			SynthPos++;
		}

		if(Stream.buffer == NULL || Stream.error == MAD_ERROR_BUFLEN)
		{
			u8 *ReadStart = ReadBuffer;
			int ReadSize = SoundBlockSize * MP3_READ_BLOCKS;
			int Remaining = 0;

			if(Stream.next_frame != NULL)
			{
				Remaining = Stream.bufend - Stream.next_frame;
				memmove(ReadBuffer, Stream.next_frame, Remaining);
				ReadStart += Remaining;
				ReadSize -= Remaining;
			}

			ReadSize = file_fd->read(ReadStart, ReadSize);
			if(ReadSize <= 0)
			{
				GuardPtr = ReadStart;
				memset(GuardPtr, 0, MAD_BUFFER_GUARD);
				ReadSize = MAD_BUFFER_GUARD;
			}

			CurPos += ReadSize;
			mad_stream_buffer(&Stream, ReadBuffer, Remaining+ReadSize);
		}

		if(mad_frame_decode(&Frame,&Stream))
		{
			if(MAD_RECOVERABLE(Stream.error))
			{
				if(Stream.error != MAD_ERROR_LOSTSYNC || !GuardPtr)
					continue;
			}
			else
			{
				if(Stream.error != MAD_ERROR_BUFLEN)
					return -1;
				else if(Stream.error == MAD_ERROR_BUFLEN && GuardPtr)
					return -1;
			}
		}

		mad_timer_add(&Timer,Frame.header.duration);
		mad_synth_frame(&Synth,&Frame);
		SynthPos = 0;
	}
	
	return 0;
}
