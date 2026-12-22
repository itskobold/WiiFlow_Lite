/* WiiFlow Loader: starts sd:/apps/wiiflow/boot.dol.

   This is what gets installed in Priiloader instead of WiiFlow itself. It stays small and never
   needs reinstalling: WiiFlow is updated by replacing the file on the SD card.

   The dol is read to upper MEM2 and handed to WiiFlow's own app booter, which runs from MEM2 too,
   so the dol may use any part of MEM1, including the memory this loader occupies.

   Kept as they were for WiiFlow:
   - the running IOS and the hardware access (AHBPROT) Priiloader gave: no IOS reload here
   - the relaunch note at 0x8132FF00 (see source/main.cpp): this loader, its stack and its heap stay
     at the bottom of MEM1, far below it
   - any boot arguments */
#include <gccore.h>
#include <ogcsys.h>
#include <ogc/machine/processor.h>
#include <sdcard/wiisd_io.h>
#include <fat.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DOL_PATH	"sd:/apps/wiiflow/boot.dol"

/* the layout resources/app_booter expects (and source/homebrew/homebrew.cpp uses) */
#define EXECUTE_ADDR	((u8 *)0x92000000)
#define BOOTER_ADDR	((u8 *)0x93300000)
#define ARGS_ADDR	((struct __argv *)0x93300800)
#define CMD_ADDR	((char *)ARGS_ADDR + sizeof(struct __argv))
#define CMD_MAX		1024
#define DOL_MAX		((u32)(BOOTER_ADDR - EXECUTE_ADDR))

/* where a dol's sections may go: above the exception vectors and the return stub, below the top of MEM1 */
#define MEM1_MIN	0x80003400
#define MEM1_MAX	0x81700000

#define PRIILOADER_MAGIC1	((vu32 *)0x8132FFFB)
#define PRIILOADER_MAGIC2	((vu32 *)0x817FEFF0)
#define MAGIC_SYSTEM_MENU	0x50756E65	// "Pune"

#define QUIET_TRIES	4	// tries before the error screen (a slow card may just need a moment)

extern const u8 app_booter_bin[];
extern const u32 app_booter_bin_size;
extern void __exception_closeall(void);

typedef struct
{
	u32 pos[18];	// 7 text sections, then 11 data sections
	u32 start[18];
	u32 size[18];
	u32 bss_start;
	u32 bss_size;
	u32 entry;
} dolheader;

static volatile bool resetPressed = false;
static volatile bool powerPressed = false;

static void onReset(u32 irq, void *ctx)
{
	(void)irq;
	(void)ctx;
	resetPressed = true;
}

static void onPower(void)
{
	powerPressed = true;
}

/* WiiFlow's build of libfat takes its memory from these; here the plain heap will do */
void *MEM2_alloc(unsigned int size) { return malloc(size); }
void *MEM2_memalign(unsigned int align, unsigned int size) { return memalign(align, size); }
void MEM2_free(void *p) { free(p); }

/* SD card reads: through an aligned buffer, copied out only on success, and tried again when they
   fail. libfat keeps a cache page that a failed read half filled (see source/devicemounter/sdhc.c). */
#define SD_BUF_SECTORS	128
#define SD_TRIES	4
static u8 sdBuf[SD_BUF_SECTORS * 512] ATTRIBUTE_ALIGN(32);

static bool sdRead(sec_t sector, sec_t count, void *buffer)
{
	u8 *out = (u8 *)buffer;
	while(count > 0)
	{
		const u32 n = count > SD_BUF_SECTORS ? SD_BUF_SECTORS : count;
		int attempt = 0;
		while(!__io_wiisd.readSectors(sector, n, sdBuf))
		{
			if(++attempt == SD_TRIES)
				return false;
			usleep(attempt * 20000);
		}
		memcpy(out, sdBuf, n * 512);
		out += n * 512;
		sector += n;
		count -= n;
	}
	return true;
}

static bool sdWrite(sec_t sector, sec_t count, const void *buffer)
{
	(void)sector;
	(void)count;
	(void)buffer;
	return false;// the loader never writes to the card
}

static bool sdStartup(void) { return __io_wiisd.startup(); }
static bool sdInserted(void) { return __io_wiisd.isInserted(); }
static bool sdClear(void) { return __io_wiisd.clearStatus(); }
static bool sdShutdown(void) { return __io_wiisd.shutdown(); }

static const DISC_INTERFACE sdDisc =
{
	DEVICE_TYPE_WII_SD, FEATURE_MEDIUM_CANREAD | FEATURE_WII_SD,
	sdStartup, sdInserted, sdRead, sdWrite, sdClear, sdShutdown
};

/* a dol that is cut short or isn't one must not be started: it would just hang on a black screen */
static bool validDol(const u8 *dol, u32 fileSize)
{
	const dolheader *hdr = (const dolheader *)dol;
	bool entryFound = false;
	if(fileSize < 0x100)
		return false;
	for(u32 i = 0; i < 18; ++i)
	{
		const u32 pos = hdr->pos[i], start = hdr->start[i], size = hdr->size[i];
		if(size == 0)
			continue;
		if(pos < 0x100 || pos > fileSize || size > fileSize - pos)
			return false;
		if(start < MEM1_MIN || start >= MEM1_MAX || size > MEM1_MAX - start)
			return false;
		if(i < 7 && hdr->entry >= start && hdr->entry < start + size)
			entryFound = true;
	}
	return entryFound;
}

/* returns NULL once the dol is in memory, or what went wrong */
static const char *loadDol(u32 *dolSize)
{
	const char *err = NULL;
	if(!sdDisc.startup() || !sdDisc.isInserted())
	{
		sdDisc.shutdown();
		return "No SD card found.";
	}
	if(!fatMount("sd", &sdDisc, 0, 8, 64))
	{
		sdDisc.shutdown();
		return "The SD card can't be read (is it FAT32?).";
	}

	FILE *f = fopen(DOL_PATH, "rb");
	if(f == NULL)
		err = "The file is not on the SD card.";
	else
	{
		setvbuf(f, NULL, _IONBF, 0);// straight to its place, no copy
		fseek(f, 0, SEEK_END);
		const long size = ftell(f);
		fseek(f, 0, SEEK_SET);
		if(size <= 0 || (u32)size > DOL_MAX)
			err = "The file's size is wrong.";
		else if(fread(EXECUTE_ADDR, 1, size, f) != (size_t)size)
			err = "The file could not be read.";
		else if(!validDol(EXECUTE_ADDR, size))
			err = "The file is damaged. Copy it to the SD card again.";
		else
			*dolSize = size;
		fclose(f);
	}
	fatUnmount("sd");
	sdDisc.shutdown();
	return err;
}

static void setupArgs(int argc, char **argv)
{
	struct __argv *args = ARGS_ADDR;
	char *cmd = CMD_ADDR;
	u32 length = strlen(DOL_PATH) + 1;

	memset(args, 0, sizeof(struct __argv) + CMD_MAX);
	memcpy(cmd, DOL_PATH, length);
	args->argc = 1;
	/* argv[0] is this loader: WiiFlow gets its own path there, then the arguments it was given */
	for(int i = 1; argv != NULL && i < argc; ++i)
	{
		if(argv[i] == NULL)
			continue;
		const u32 len = strlen(argv[i]) + 1;
		if(length + len >= CMD_MAX)
			break;
		memcpy(cmd + length, argv[i], len);
		length += len;
		args->argc++;
	}
	args->argvMagic = ARGV_MAGIC;
	args->commandLine = cmd;
	args->length = length + 1;// and an empty string that ends the list
	DCFlushRange(args, sizeof(struct __argv) + CMD_MAX);
}

static void bootDol(u32 dolSize)
{
	DCFlushRange(EXECUTE_ADDR, dolSize);
	memcpy(BOOTER_ADDR, app_booter_bin, app_booter_bin_size);
	DCFlushRange(BOOTER_ADDR, app_booter_bin_size);
	ICInvalidateRange(BOOTER_ADDR, app_booter_bin_size);

	/* as WiiFlow starts an app (JumpToEntry in source/homebrew/homebrew.cpp) */
	SYS_ResetSystem(SYS_SHUTDOWN, 0, 0);
	u32 level;
	_CPU_ISR_Disable(level);
	(void)level;
	__exception_closeall();
	((void (*)(void))BOOTER_ADDR)();
	__builtin_unreachable();
}

static void initConsole(void)
{
	VIDEO_Init();
	GXRModeObj *mode = VIDEO_GetPreferredMode(NULL);
	void *xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
	VIDEO_ClearFrameBuffer(mode, xfb, COLOR_BLACK);
	console_init(xfb, 40, 40, mode->fbWidth - 80, mode->xfbHeight - 80, mode->fbWidth * VI_DISPLAY_PIX_SZ);
	VIDEO_Configure(mode);
	VIDEO_SetNextFramebuffer(xfb);
	VIDEO_SetBlack(false);
	VIDEO_Flush();
	VIDEO_WaitVSync();
	if(mode->viTVMode & VI_NON_INTERLACE)
		VIDEO_WaitVSync();
}

static void showError(const char *err)
{
	static const char *shown = NULL;
	static bool consoleReady = false;
	if(err == shown)
		return;
	shown = err;
	if(!consoleReady)
	{
		initConsole();
		consoleReady = true;
	}
	printf("\x1b[2J\x1b[2;0H");
	printf("  WiiFlow Loader\n\n");
	printf("  WiiFlow can't start from the SD card:\n");
	printf("  %s\n\n", DOL_PATH);
	printf("  %s\n\n\n", err);
	printf("  Trying again every second: put the card in, or take it\n");
	printf("  out and put it back, and WiiFlow starts by itself.\n\n");
	printf("  RESET: Wii Menu      POWER: turn the Wii off\n");
}

static void checkButtons(void)
{
	if(powerPressed)
		SYS_ResetSystem(SYS_POWEROFF, 0, 0);
	if(resetPressed)
	{
		/* without this Priiloader would autoboot the loader again */
		*PRIILOADER_MAGIC1 = MAGIC_SYSTEM_MENU;
		*PRIILOADER_MAGIC2 = MAGIC_SYSTEM_MENU;
		DCFlushRange((void *)PRIILOADER_MAGIC1, 4);
		DCFlushRange((void *)PRIILOADER_MAGIC2, 4);
		SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
	}
}

int main(int argc, char **argv)
{
	u32 dolSize = 0;
	const char *err;

	SYS_SetResetCallback(onReset);
	SYS_SetPowerCallback(onPower);

	for(u32 tries = 1; (err = loadDol(&dolSize)) != NULL; ++tries)
	{
		if(tries >= QUIET_TRIES)
			showError(err);
		for(u32 i = 0; i < (tries < QUIET_TRIES ? 5 : 20); ++i)// 0.25 s, then 1 s
		{
			checkButtons();
			usleep(50000);
		}
	}
	checkButtons();
	setupArgs(argc, argv);
	bootDol(dolSize);
	return 0;
}
