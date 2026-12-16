
// Simplified use of sprintf
#include "fmt.h"
#include <gccore.h>
#include <ogc/machine/processor.h>
#include <stdbool.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include "memory/mem2.hpp"

/* Each thread gets its own ring of buffers. With one shared ring, a thread that loads in the
   background (the banner/snapshot loader, say) had its paths overwritten by the main thread,
   which uses fmt() all the time, and loaded another game's file, or a half-overwritten name.
   Slot 0 is the first caller's (the main thread); the others are handed out to the threads
   that ask, the one used longest ago taken over when there are more threads than slots. */
#define FMT_THREADS 4
static char fmt_buffer[FMT_THREADS][MAX_USES][MAX_MSG_SIZE];
static lwp_t fmt_owner[FMT_THREADS];
static u8 fmt_used[FMT_THREADS];// which ring's next buffer
static u32 fmt_stamp[FMT_THREADS];// when each slot was last used
static u32 fmt_clock = 0;
static bool fmt_inited = false;

static int fmt_slot(void)
{
	lwp_t self = LWP_GetSelf();
	u32 level;
	_CPU_ISR_Disable(level);// no other thread runs while a slot is looked up or handed out
	if(!fmt_inited)
	{
		fmt_owner[0] = self;
		for(int i = 1; i < FMT_THREADS; ++i)
			fmt_owner[i] = LWP_THREAD_NULL;
		fmt_inited = true;
	}
	int slot = -1;
	for(int i = 0; i < FMT_THREADS && slot < 0; ++i)
		if(fmt_owner[i] == self)
			slot = i;
	if(slot < 0)
	{
		slot = 1;
		for(int i = 2; i < FMT_THREADS; ++i)
			if(fmt_owner[i] == LWP_THREAD_NULL || (fmt_owner[slot] != LWP_THREAD_NULL && fmt_stamp[i] < fmt_stamp[slot]))
				slot = i;
		fmt_owner[slot] = self;
	}
	fmt_stamp[slot] = ++fmt_clock;
	fmt_used[slot] = (fmt_used[slot] + 1) % MAX_USES;
	_CPU_ISR_Restore(level);
	return slot;
}

char *fmt(const char *format, ...)
{
	int slot = fmt_slot();
	char *buf = fmt_buffer[slot][fmt_used[slot]];
	va_list va;
	va_start(va, format);
	vsnprintf(buf, MAX_MSG_SIZE - 1, format, va);
	buf[MAX_MSG_SIZE - 1] = '\0';
	va_end(va);
	return buf;
}

char *fmt_malloc(const char *format, ...)
{
	va_list va;
	va_start(va, format);

	char *new_buffer = (char*)MEM2_alloc(MAX_MSG_SIZE);
	if(new_buffer != NULL)
	{
		vsnprintf(new_buffer, MAX_MSG_SIZE - 1, format, va);
		new_buffer[MAX_MSG_SIZE - 1] = '\0';
	}

	va_end(va);
	return new_buffer;
}

void Asciify(wchar_t *str)
{
	const wchar_t *ptr = str;
	wchar_t *ctr = str;

	while(*ptr != '\0')
	{
		switch(*ptr)
		{
			case 0x14c:// 'Ō' -> 'O' (the replacement used to be overwritten straight away)
				*ctr = 0x4f;
				break;
			default:
				*ctr = *ptr;
				break;
		}
		++ptr;
		++ctr;
	}
	*ctr = '\0';
}

void Asciify2(char *str)
{
	u8 i = 0;
	for(i = 0; i < strlen(str); ++i)
	{
		if(str[i] < 0x20 || str[i] > 0x7F)
			str[i] = '_';
		else switch(str[i])
		{
			case '*':
			case '\"':
			case '|':
			case '<':
			case '>':
			case '?':
			case ':':
				str[i] = '_';
				break;
			default:
				break;
		}
	}
}
