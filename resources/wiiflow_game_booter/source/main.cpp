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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ogcsys.h>
#include <stdarg.h>
#include <unistd.h>
#include <malloc.h>

#include "Config.hpp"
#include "ChannelHandler.hpp"
#include "video_tinyload.h"
#include "apploader.h"
#include "patchcode.h"
#include "memory.h"
#include "utils.h"
#include "disc.h"
#include "fst.h"
#include "wdvd.h"
#include "gecko.h"

#define EXT_ADDR_CFG	((vu32*)0x90100000)
IOS_Info CurrentIOS;

/* Boot Variables */
u32 GameIOS = 0;
u32 vmode_reg = 0;
GXRModeObj *vmode = NULL;

u32 AppEntrypoint = 0;

extern "C" {
extern void __exception_closeall();
extern s32 wbfsDev;
extern u32 wbfs_part_idx;
extern FragList *frag_list;
}

the_CFG normalCFG;

/* libogc's start-up before main (SYS_PreMain) with WiiFlow's launch trace on: the disc slot lit first, then
   its steps one by one, each traced with bare IOS calls: closing every IPC handle and reading the NAND
   files CONF_Init and WII_Initialize read (through NAND emulation when it is on) */
extern "C" {
void __real_SYS_PreMain(void);
static void premainTrace(const char *fmt, s32 val)
{
	static char path[32] ATTRIBUTE_ALIGN(32) = "/tmp/wftrace.txt";
	static char line[96] ATTRIBUTE_ALIGN(32);
	snprintf(line, sizeof(line), fmt, val);
	s32 fd = IOS_Open(path, IPC_OPEN_RW);
	if(fd < 0)
		return;
	IOS_Seek(fd, 0, SEEK_END);
	IOS_Write(fd, line, strlen(line));
	IOS_Close(fd);
}
static s32 premainRead(const char *name)
{
	static char path[64] ATTRIBUTE_ALIGN(32);
	static u8 buf[0x100] ATTRIBUTE_ALIGN(32);
	strncpy(path, name, sizeof(path) - 1);
	s32 fd = IOS_Open(path, IPC_OPEN_READ);
	if(fd < 0)
		return fd;
	s32 ret = IOS_Read(fd, buf, sizeof(buf));
	IOS_Close(fd);
	return ret;
}
void __wrap_SYS_PreMain(void)
{
	the_CFG *cfg = (the_CFG *)*EXT_ADDR_CFG;
	if(cfg == NULL || !cfg->launchTrace)
	{
		__real_SYS_PreMain();
		return;
	}
	*HW_GPIOB_OUT = *HW_GPIOB_OUT | 0x20;// disc slot light on: the booter is running
	premainTrace("booter premain: started\n", 0);
	for(s32 i = 0; i < 32; i++)
		IOS_Close(i);
	premainTrace("booter premain: handles closed\n", 0);
	premainTrace("booter premain: SYSCONF read %d\n", premainRead("/shared2/sys/SYSCONF"));
	premainTrace("booter premain: setting.txt read %d\n", premainRead("/title/00000001/00000002/data/setting.txt"));
	premainTrace("booter premain: state.dat read %d\n", premainRead("/title/00000001/00000002/data/state.dat"));
	premainTrace("booter premain: NANDBOOTINFO read %d\n", premainRead("/shared2/sys/NANDBOOTINFO"));
	__real_SYS_PreMain();
	premainTrace("booter premain: done\n", 0);
}
}

/* a Wii game's boot step by step in /tmp/wftrace.txt (WiiFlow's menu_game_boot.cpp starts it): with NAND
   emulation on, the emuNAND's tmp folder, which outlasts a hang */
static bool traceFs = false;
static void bootTrace(const char *fmt, ...)
{
	static char path[32] ATTRIBUTE_ALIGN(32) = "/tmp/wftrace.txt";
	static char line[128] ATTRIBUTE_ALIGN(32);
	if(!normalCFG.launchTrace)
		return;
	if(!traceFs)
		traceFs = ISFS_Initialize() >= 0;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	s32 fd = ISFS_Open(path, ISFS_OPEN_RW);
	if(fd < 0 && ISFS_CreateFile(path, 0, 3, 3, 3) >= 0)
		fd = ISFS_Open(path, ISFS_OPEN_RW);
	if(fd < 0)
		return;
	ISFS_Seek(fd, 0, SEEK_END);
	ISFS_Write(fd, line, strlen(line));
	ISFS_Close(fd);
}
int main()
{
	InitGecko();
	gprintf("WiiFlow External Booter by FIX94\n");
	memcpy(&normalCFG, ((void*)*EXT_ADDR_CFG), sizeof(the_CFG));
	VIDEO_Init();// libogc
	if(normalCFG.BootType == TYPE_WII_GAME)
		bootTrace("booter: running, IOS%d\n", IOS_GetVersion());
	video_init();// tinyload progress bar
	prog10();

	configbytes[0] = normalCFG.configbytes[0];// game language 0 - 9 or 0xCD = not patched
	configbytes[1] = normalCFG.configbytes[1];// not used
	hooktype = normalCFG.hooktype;
	debuggerselect = normalCFG.debugger;
	CurrentIOS = normalCFG.IOS;
	set_wip_list(normalCFG.wip_list, normalCFG.wip_count);
	app_gameconfig_set(normalCFG.gameconf, normalCFG.gameconfsize);
	ocarina_set_codes(normalCFG.codelist, normalCFG.codelistend, normalCFG.cheats, normalCFG.cheatSize);
	copy_frag_list(normalCFG.fragments);
	wbfsDev = normalCFG.wbfsDevice;
	wbfs_part_idx = normalCFG.wbfsPart;
	prog10();

	if(normalCFG.BootType == TYPE_WII_GAME)
	{
		bootTrace("booter: started, IOS%d\n", IOS_GetVersion());
		WDVD_Init();
		if(CurrentIOS.Type == IOS_TYPE_D2X)
		{
			// only for wii games - no known channels require block IOS Reload
			s32 ret = BlockIOSReload();
			gprintf("Block IOS Reload using d2x %s.\n", ret < 0 ? "failed" : "succeeded");
			bootTrace("booter: block IOS reload %d\n", ret);
		}
		if(normalCFG.GameBootType == TYPE_WII_DISC)
		{
			Disc_SetUSB(NULL, false);
			if(CurrentIOS.Type == IOS_TYPE_HERMES)
				Hermes_Disable_EHC();
			if(normalCFG.vidMode > 1) //forcing a video mode
				normalCFG.patchVidMode = 1; //always normal patching
		}
		else
		{
			Disc_SetUSB((u8*)normalCFG.gameID, normalCFG.GameBootType == TYPE_WII_WBFS_EXT);
			if(CurrentIOS.Type == IOS_TYPE_HERMES)
				Hermes_shadow_mload();
		}
		prog(20);
		/* Clear Disc ID */
		memset((u8*)Disc_ID, 0, 32);
		bootTrace("booter: disc set (device %d), opening\n", wbfsDev);
		Disc_Open(normalCFG.GameBootType);// sets Disc_ID
		bootTrace("booter: disc opened, ID %.6s\n", (char *)Disc_ID);
		u32 offset = 0;
		Disc_FindPartition(&offset);
		bootTrace("booter: partition at %08x\n", offset);
		WDVD_OpenPartition(offset, &GameIOS);
		bootTrace("booter: partition opened, game IOS %d\n", GameIOS);
		Disc_SetLowMem(normalCFG.JustDanceGame);
		if(normalCFG.vidMode == 5)
			normalCFG.patchVidMode = 1; //progressive mode requires this
		vmode = Disc_SelectVMode(normalCFG.vidMode, &vmode_reg);// requires Disc_ID[3]
		AppEntrypoint = Apploader_Run(normalCFG.vidMode, vmode, normalCFG.vipatch, normalCFG.countryString, normalCFG.patchVidMode, normalCFG.aspectRatio, normalCFG.returnTo,  
						normalCFG.patchregion, normalCFG.private_server, normalCFG.server_addr, normalCFG.videoWidth, normalCFG.patchFix480p, normalCFG.deflicker, wbfsDev == 2, normalCFG.BootType);
		WDVD_Close();
		bootTrace("booter: apploader done, entry %08x\n", AppEntrypoint);
		if(traceFs)
			ISFS_Deinitialize();
	}
	else if(normalCFG.BootType == TYPE_CHANNEL)
	{
		ISFS_Initialize();
		AppEntrypoint = LoadChannel(normalCFG.title, normalCFG.use_dol, &GameIOS);// sets Disc_ID
		ISFS_Deinitialize();
		vmode = Disc_SelectVMode(normalCFG.vidMode, &vmode_reg);// requires Disc_ID[3]
		PatchChannel(normalCFG.vidMode, vmode, normalCFG.vipatch, normalCFG.countryString, normalCFG.patchVidMode, normalCFG.aspectRatio,
					normalCFG.returnTo, normalCFG.private_server, normalCFG.server_addr, normalCFG.videoWidth, normalCFG.patchFix480p, normalCFG.deflicker, normalCFG.BootType);
		if(normalCFG.relaunchHook)// emu NAND channel: its own title launches go back through WiiFlow
			PatchChannelRelaunch();
	}
	gprintf("Entrypoint: %08x, Requested Game IOS: %i\n", AppEntrypoint, GameIOS);
	setprog(320);

	/* Set Disc ID for WiiRD - must be set after ocarina stuff is done */
	memcpy((void*)0x80001800, (void*)Disc_ID, 8);
	
	/* Error 002 Fix (thanks WiiPower and uLoader) */
	*Current_IOS = (GameIOS << 16) | 0xffff;
	
	if(!isForwarder)
		*Apploader_IOS = (GameIOS << 16) | 0xffff;
	
	/* Flush everything */
	DCFlushRange((void*)0x80000000, 0x3f00);
	
	/* Enable front LED if requested */
	if(normalCFG.use_led) *HW_GPIOB_OUT |= 0x20;

	/* Set an appropriate video mode */
	Disc_SetVMode(vmode, vmode_reg);

	/* Shutdown IOS subsystems */
	u32 level = IRQ_Disable();
	__IOS_ShutdownSubsystems();
	__exception_closeall();

	/* Originally from tueidj - taken from NeoGamma (thx) */
	*(vu32*)0xCC003024 = 1;

	if(AppEntrypoint == 0x3400)
	{
		if(hooktype)
		{
			asm volatile (
				"lis %r3, returnpoint@h\n"
				"ori %r3, %r3, returnpoint@l\n"
				"mtlr %r3\n"
				"lis %r3, 0x8000\n"
				"ori %r3, %r3, 0x18A8\n"
				"nop\n"
				"mtctr %r3\n"
				"bctr\n"
				"returnpoint:\n"
				"bl DCDisable\n"
				"bl ICDisable\n"
				"li %r3, 0\n"
				"mtsrr1 %r3\n"
				"lis %r4, AppEntrypoint@h\n"
				"ori %r4,%r4,AppEntrypoint@l\n"
				"lwz %r4, 0(%r4)\n"
				"mtsrr0 %r4\n"
				"rfi\n"
			);
		}
		else
		{
			asm volatile (
				"isync\n"
				"lis %r3, AppEntrypoint@h\n"
				"ori %r3, %r3, AppEntrypoint@l\n"
				"lwz %r3, 0(%r3)\n"
				"mtsrr0 %r3\n"
				"mfmsr %r3\n"
				"li %r4, 0x30\n"
				"andc %r3, %r3, %r4\n"
				"mtsrr1 %r3\n"
				"rfi\n"
			);
		}
	}
	else if(hooktype)
	{
		asm volatile (
			"lis %r3, AppEntrypoint@h\n"
			"ori %r3, %r3, AppEntrypoint@l\n"
			"lwz %r3, 0(%r3)\n"
			"mtlr %r3\n"
			"lis %r3, 0x8000\n"
			"ori %r3, %r3, 0x18A8\n"
			"nop\n"
			"mtctr %r3\n"
			"bctr\n"
		);
	}
	else
	{
		asm volatile (
			"lis %r3, AppEntrypoint@h\n"
			"ori %r3, %r3, AppEntrypoint@l\n"
			"lwz %r3, 0(%r3)\n"
			"mtlr %r3\n"
			"blr\n"
		);
	}
	IRQ_Restore(level);

	return 0;
}
