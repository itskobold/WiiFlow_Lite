
#include <ogc/machine/processor.h>

#include "alt_ios.h"
#include "cios.h"
#include "disc.h"
#include "nk.h"
#include "sys.h"
#include "wbfs.h"
#include "wdvd.h"
#include "booter/external_booter.hpp"
#include "channel/nand.hpp"
#include "devicemounter/DeviceHandler.hpp"
#include "devicemounter/sdhc.h"
#include "devicemounter/usbstorage.h"
#include "gecko/gecko.hpp"
#include "memory/mem2.hpp"
#include "memory/memory.h"
#include "music/SoundHandler.hpp"
#include "types.h"

// mload from uloader by Hermes
#include "mload.h"
#include "ehcmodule_5.h"
#include "dip_plugin_249.h"
#include "mload_modules.h"

void load_ehc_module_ex(void)
{
	u8 *ehc_cfg = search_for_ehcmodule_cfg((u8 *)ehcmodule_5, size_ehcmodule_5);
	if(ehc_cfg)
	{
		ehc_cfg += 12;
		ehc_cfg[0] = currentPort;
		gprintf("EHC Port info = %i\n", ehc_cfg[0]);
		DCFlushRange((void *) (((u32)ehc_cfg[0]) & ~31), 32);
	}
	load_ehc_module();
}

void load_dip_249()
{
	gprintf("Starting mload\n");
	if(mload_init() < 0)
		return;

	gprintf("Loading 249 dip...");
	int ret = mload_module((void *)dip_plugin_249, size_dip_plugin_249);
	gprintf("%d\n", ret);
	mload_close();
}

/* Does IOS change anything of WiiFlow's in MEM2 as it reloads? Sums of 64 KB parts before and after.
   Nothing else may write there meanwhile: the sound thread, inputs, drives and network are stopped. */
#define MEM2_CHECK_START	0x90000000
#define MEM2_CHECK_PART		0x10000
#define MEM2_CHECK_PARTS	0x330// up to 0x93300000

static void mem2Sums(u32 *sums)
{
	DCFlushRange((void *)MEM2_CHECK_START, MEM2_CHECK_PARTS * MEM2_CHECK_PART);
	for(u32 i = 0; i < MEM2_CHECK_PARTS; ++i)
	{
		const u32 *p = (const u32 *)(MEM2_CHECK_START + i * MEM2_CHECK_PART);
		u32 sum = 0;
		for(u32 n = MEM2_CHECK_PART / 16; n > 0; --n, p += 4)
		{
			sum = ((sum << 1) | (sum >> 31)) ^ p[0];
			sum = ((sum << 1) | (sum >> 31)) ^ p[1];
			sum = ((sum << 1) | (sum >> 31)) ^ p[2];
			sum = ((sum << 1) | (sum >> 31)) ^ p[3];
		}
		sums[i] = sum;
	}
}

static void mem2Compare(const u32 *before, const u32 *after)
{
	u32 changed = 0;
	for(u32 i = 0; i < MEM2_CHECK_PARTS; ++i)
	{
		if(before[i] != after[i] && changed++ < 12)
			gprintf("  MEM2 changed: 64 KB at %08x\n", MEM2_CHECK_START + i * MEM2_CHECK_PART);
	}
	gprintf("MEM2 across the reload: %u of %u parts changed\n", changed, MEM2_CHECK_PARTS);
}

static bool loadIOS_(int ios, bool MountDevices, bool force)
{
	int CurIOS = IOS_GetVersion();
	bool ret = true;

	if((ios != CurIOS || force) && IOS_GetType(ios) != IOS_TYPE_STUB)
	{
		gprintf("Reloading into IOS %i from %i...\n", ios, CurIOS);
		SoundHandle.StopThread();// it reads from the drives
		ShutdownBeforeExit();// unmount all, close inputs and dvd drive, deinit ISFS, and close network
		NandHandle.Patch_AHB(); //apply a patch so the new IOS will also have AHBPROT disabled
		static u32 before[MEM2_CHECK_PARTS], after[MEM2_CHECK_PARTS];
		mem2Sums(before);
		ret = IOS_ReloadIOS(ios) == 0;// convert ret value to true or false
		mem2Sums(after);
		mem2Compare(before, after);
		gprintf("AHBPROT disabled after IOS Reload: %s\n", AHBPROT_Patched() ? "yes" : "no");
		NandHandle.Init_ISFS();// re init ISFS
		WDVD_Init();// re open dvd drive
	}
	/* Init_ISFS() before calling IOS_GetCurrentIOSInfo() */
	IOS_GetCurrentIOSInfo();
	if(CurrentIOS.Type == IOS_TYPE_HERMES)
		load_ehc_module_ex();
	else if(CurrentIOS.Type == IOS_TYPE_WANIN && CurrentIOS.Revision >= 18)
		load_dip_249();
	DeviceHandle.SetModes();
	if(MountDevices && (ios != CurIOS || force))// remount sd and USB if desired
		DeviceHandle.MountAll();
	SoundHandle.StartThread();// after the drives are back

	return ret;
}

bool loadIOS(int ios, bool MountDevices)
{
	return loadIOS_(ios, MountDevices, false);
}

bool reloadIOS(int ios, bool MountDevices)
{
	return loadIOS_(ios, MountDevices, true);
}
