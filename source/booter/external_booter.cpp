/****************************************************************************
 * Copyright (C) 2012 FIX94
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ****************************************************************************/
#include <gccore.h>
#include <string.h>
#include <stdarg.h>
#include <ogc/machine/processor.h>
#include <ogc/lwp_threads.h>
#include <ogc/cache.h>
#include "external_booter.hpp"
#include "stream/StreamPlayer.hpp"
#include "Config.h"
#include "channel/nand.hpp"
#include "devicemounter/DeviceHandler.hpp"
#include "fileOps/fileOps.h"
#include "gecko/wifi_gecko.hpp"
#include "gui/text.hpp"
#include "loader/fst.h"
#include "loader/mload.h"
#include "loader/wdvd.h"
#include "loader/sys.h"
#include "homebrew/homebrew.h"
#include "memory/mem2.hpp"
//#include "network/FTP_Dir.hpp"
#include "network/https.h"
#include "plugin/crc32.h"

/* External WiiFlow Game Booter */
the_CFG normalCFG;
#define EXT_ADDR_CFG	((vu32*)0x90100000)
#define EXT_ADDR		((u8*)0x90110000) //later for 0x80A80000
#define LDR_ADDR		((u8*)0x93300000)
#define LDR_ENTRY		((entry)LDR_ADDR)

u8 *extldr_ptr = NULL;
u32 extldr_size = 0;

extern "C" {
u8 configbytes[2];
u32 hooktype;
};

extern u8 *code_buf;
extern u32 code_size;
extern void *codelist;
extern u8 *codelistend;
extern u32 gameconfsize;
extern u32 *gameconf;

u8 *booter_ptr = NULL;
u32 booter_size = 0;

/* their sums as read from the SD card */
static u32 extldr_crc = 0;
static u32 booter_crc = 0;

void shutdownTrace(const char *fmt, ...);

/* copies to MEM2 and reads it back from there */
static bool copyChecked(u8 *dst, const u8 *src, u32 size, u32 crc)
{
	for(int i = 0; i < 3; ++i)
	{
		memcpy(dst, src, size);
		DCFlushRange(dst, size);// out of the cache: read back from the memory itself
		if(crc32buffer(dst, size, 0xFFFFFFFF) == crc)
			return true;
	}
	return false;
}

/* a file into MEM1, as it is kept while IOS reloads (which sets MEM2 up again) */
static u8 *readToMem1(const char *path, u32 *size, u32 *crc)
{
	u8 *file = fsop_ReadFile(path, size);
	if(file == NULL || *size == 0)
		return NULL;
	*crc = crc32buffer(file, *size, 0xFFFFFFFF);
	u8 *mem1 = (u8 *)MEM1_memalign(32, *size);
	if(mem1 == NULL)
		return file;
	memcpy(mem1, file, *size);
	free(file);
	return mem1;
}

void WiiFlow_ExternalBooter(u8 vidMode, bool vipatch, bool countryString, u8 patchVidMode, s8 aspectRatio, u8 private_server, const char *server_addr, 
							u8 videoWidth, bool patchFix480p, u8 deflicker, u32 returnTo, u8 BootType, bool use_led)
{
	normalCFG.vidMode = vidMode;
	normalCFG.vipatch = vipatch;
	normalCFG.countryString = countryString;
	normalCFG.patchVidMode = patchVidMode;
	normalCFG.aspectRatio = aspectRatio;
	normalCFG.private_server = private_server;
	strncpy(normalCFG.server_addr, server_addr, 23);
	normalCFG.patchFix480p = patchFix480p;
	normalCFG.deflicker = deflicker;
	normalCFG.videoWidth = videoWidth;
	normalCFG.returnTo = returnTo;
	normalCFG.configbytes[0] = configbytes[0];
	normalCFG.configbytes[1] = configbytes[1];
	normalCFG.IOS = CurrentIOS;
	normalCFG.codelist = codelist;
	normalCFG.codelistend = codelistend;
	normalCFG.cheats = code_buf;
	normalCFG.cheatSize = code_size;
	normalCFG.hooktype = hooktype;
	normalCFG.debugger = debuggerselect;
	normalCFG.gameconf = gameconf;
	normalCFG.gameconfsize = gameconfsize;
	normalCFG.BootType = BootType;
	normalCFG.use_led = use_led;
	normalCFG.wip_list = get_wip_list();
	normalCFG.wip_count = get_wip_count();
	/* Copy CFG Into lower MEM1 so it doesnt get destroyed */
	DCFlushRange(&normalCFG, sizeof(the_CFG));
	the_CFG *lowCFG = (the_CFG*)MEM1_lo_alloc(sizeof(the_CFG));
	memcpy(lowCFG, &normalCFG, sizeof(the_CFG));
	DCFlushRange(lowCFG, sizeof(the_CFG));
	*EXT_ADDR_CFG = ((u32)lowCFG);
	DCFlushRange((void *)EXT_ADDR_CFG, 4);
	/* Unmount devices etc */
	ShutdownBeforeExit();// before launching wii game or channel via external booter
	/* Set proper time */
	settime(secs_to_ticks(time(NULL) - 946684800));
	/* Copy in booter */
	bool copied = copyChecked(EXT_ADDR, booter_ptr, booter_size, booter_crc);
	/* Loader just for the booter */
	copied = copyChecked(LDR_ADDR, extldr_ptr, extldr_size, extldr_crc) && copied;
	if(!copied)// a damaged booter only crashes: back to the loader instead
		Sys_Exit();
	if(normalCFG.launchTrace)
	{
		ISFS_Initialize();
		shutdownTrace("shutdown: booter copied, jumping to it\n");
		ISFS_Deinitialize();
		write32(0xCD8000C0, read32(0xCD8000C0) & ~0x20);// disc slot light off: the booter turns it on as it starts
	}
	/* Boot it */
	JumpToEntry(LDR_ENTRY);
}

bool ExternalBooter_LoadBins(const char *binDir)
{
	extldr_ptr = readToMem1(fmt("%s/ext_loader.bin", binDir), &extldr_size, &extldr_crc);
	if(extldr_size == 0 || extldr_ptr == NULL)
		return false;

	booter_ptr = readToMem1(fmt("%s/ext_booter.bin", binDir), &booter_size, &booter_crc);
	if(booter_size > 0 && booter_ptr != NULL)
		return true;

	free(extldr_ptr);
	extldr_ptr = NULL;
	extldr_size = 0;
	return false;
}

extern FragList *frag_list;
extern s32 wbfsDev;
extern u32 wbfs_part_idx;
void ExternalBooter_WiiGameSetup(bool wbfs, bool dvd, bool patchregion, bool JustDanceGame, const char *ID)
{
	memset(&normalCFG, 0, sizeof(the_CFG));
	normalCFG.GameBootType = dvd ? TYPE_WII_DISC : (wbfs ? TYPE_WII_WBFS : TYPE_WII_WBFS_EXT);
	strncpy(normalCFG.gameID, ID, 6);
	normalCFG.fragments = frag_list;
	normalCFG.wbfsDevice = wbfsDev;
	normalCFG.wbfsPart = wbfs_part_idx;
	normalCFG.JustDanceGame = JustDanceGame;
	normalCFG.patchregion = patchregion;
}

/* the handover's steps in ISFS /tmp/wftrace.txt, as menu_game_boot.cpp's launch trace, while ISFS is up */
void shutdownTrace(const char *fmt, ...)
{
	static char path[32] ATTRIBUTE_ALIGN(32) = "/tmp/wftrace.txt";
	static char line[96] ATTRIBUTE_ALIGN(32);
	if(!normalCFG.launchTrace)
		return;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	s32 fd = ISFS_Open(path, ISFS_OPEN_RW);
	if(fd < 0)
		return;
	ISFS_Seek(fd, 0, SEEK_END);
	ISFS_Write(fd, line, strlen(line));
	ISFS_Close(fd);
}

/* after ExternalBooter_WiiGameSetup (which clears the config) */
void ExternalBooter_SetTrace(bool trace)
{
	normalCFG.launchTrace = trace;
}

void ExternalBooter_ChannelSetup(u64 title, bool dol, bool relaunchHook)
{
	memset(&normalCFG, 0, sizeof(the_CFG));
	memcpy(&normalCFG.title, &title, sizeof(u64));
	normalCFG.use_dol = dol;
	normalCFG.relaunchHook = relaunchHook;
}

void ShutdownBeforeExit(void)
{
	shutdownTrace("shutdown: inputs next\n");
	Close_Inputs();
	shutdownTrace("shutdown: inputs closed, network %d next\n", networkInit);
	StreamPlayer.Shutdown();// uses the network
	/* Deinit network */
	if(networkInit == true)
	{
		while(net_get_status() == -EBUSY)
			usleep(50);
		WiFiDebugger.Close();
		//ftp_endTread();
		wolfSSL_Cleanup();
		net_deinit();
		networkInit = false;
	}
	/* Avoid issues on vWii by always calling this */
	net_wc24cleanup();
	shutdownTrace("shutdown: network done, devices next\n");
	if(normalCFG.launchTrace)// the same steps, each traced (ISFS last)
	{
		DeviceHandle.UnMountAll();
		shutdownTrace("shutdown: devices unmounted\n");
		WDVD_Close();
		shutdownTrace("shutdown: disc interface closed\n");
		NandHandle.DeInit_ISFS();
		return;
	}
	NandHandle.DeInit_ISFS();
	DeviceHandle.UnMountAll();
	WDVD_Close();
}
