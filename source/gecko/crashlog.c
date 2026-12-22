#include <gccore.h>
#include <string.h>
#include <ogc/context.h>

#include "crashlog.h"
#include "gecko/gecko.hpp"

#define CRASH_MAGIC		0x57464352	// "WFCR"
#define CRASH_FRAMES	16

typedef struct
{
	u32 magic;
	u32 number;
	u32 pc, lr, dar, msr, ctr;
	u32 gpr[32];
	u32 trace[CRASH_FRAMES];
	u32 sum;
} CrashNote;

/* more than one place, as the programs that run before the next start use some of MEM2 */
static CrashNote *const places[] = { (CrashNote *)0x91800000, (CrashNote *)0x92F00000, (CrashNote *)0x93280000 };
#define PLACES (sizeof(places) / sizeof(places[0]))

/* libogc's exception screen: the linker sends calls to it here first (-wrap in Makefile.main) */
extern void __real_c_default_exceptionhandler(frame_context *);

static CrashNote found;

static u32 noteSum(const CrashNote *note)
{
	const u32 *p = (const u32 *)note;
	u32 i, sum = 0;
	for(i = 0; i < sizeof(CrashNote) / 4 - 1; i++)
		sum = (sum << 5 | sum >> 27) ^ p[i];
	return sum;
}

static int validStack(u32 p)
{
	return (p & 7) == 0 && ((p >= 0x80004000 && p < 0x817FFFF0) || (p >= 0x90000000 && p < 0x93FFFFF0));
}

void __wrap_c_default_exceptionhandler(frame_context *context)
{
	static CrashNote note;
	u32 i, sp = context->GPR[1];

	memset(&note, 0, sizeof(note));
	note.magic = CRASH_MAGIC;
	note.number = context->EXCPT_Number;
	note.pc = context->SRR0;
	note.msr = context->SRR1;
	note.lr = context->LR;
	note.ctr = context->CTR;
	note.dar = context->DAR;
	memcpy(note.gpr, context->GPR, sizeof(note.gpr));
	/* each stack frame starts with the address of the one before it, then who called */
	for(i = 0; i < CRASH_FRAMES && validStack(sp); i++)
	{
		u32 next = *(u32 *)sp;
		if(next <= sp || !validStack(next))
			break;
		note.trace[i] = ((u32 *)next)[1];
		sp = next;
	}
	note.sum = noteSum(&note);
	for(i = 0; i < PLACES; i++)
	{
		memcpy(places[i], &note, sizeof(note));
		DCFlushRange(places[i], sizeof(note));
	}
	__real_c_default_exceptionhandler(context);// the screen
}

void CrashLog_Init(void)
{
	u32 i;
	for(i = 0; i < PLACES; i++)
	{
		DCInvalidateRange(places[i], sizeof(CrashNote));
		if(places[i]->magic == CRASH_MAGIC && places[i]->sum == noteSum(places[i]))
			memcpy(&found, places[i], sizeof(found));
		places[i]->magic = 0;
		DCFlushRange(places[i], sizeof(CrashNote));
	}
}

void CrashLog_Report(void)
{
	u32 i;
	if(found.magic != CRASH_MAGIC)
		return;
	gprintf("CRASH the last time WiiFlow ran: exception %u at %08x, lr %08x, dar %08x, msr %08x, ctr %08x\n",
		found.number, found.pc, found.lr, found.dar, found.msr, found.ctr);
	for(i = 0; i < 32; i += 8)
		gprintf("CRASH r%-2u %08x %08x %08x %08x %08x %08x %08x %08x\n", i, found.gpr[i], found.gpr[i + 1], found.gpr[i + 2],
			found.gpr[i + 3], found.gpr[i + 4], found.gpr[i + 5], found.gpr[i + 6], found.gpr[i + 7]);
	for(i = 0; i < CRASH_FRAMES && found.trace[i] != 0; i++)
		gprintf("CRASH called from %08x\n", found.trace[i]);
	found.magic = 0;
}
