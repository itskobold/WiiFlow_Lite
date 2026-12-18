/*-------------------------------------------------------------

 usbstorage_starlet.c -- USB mass storage support, inside starlet
 Copyright (C) 2011 Dimok
 Copyright (C) 2011 Rodries
 Copyright (C) 2009 Kwiirk

 If this driver is linked before libogc, this will replace the original
 usbstorage driver by svpe from libogc
 This software is provided 'as-is', without any express or implied
 warranty.  In no event will the authors be held liable for any
 damages arising from the use of this software.

 Permission is granted to anyone to use this software for any
 purpose, including commercial applications, and to alter it and
 redistribute it freely, subject to the following restrictions:

 1.  The origin of this software must not be misrepresented; you
 must not claim that you wrote the original software. If you use
 this software in a product, an acknowledgment in the product
 documentation would be appreciated but is not required.

 2.  Altered source versions must be plainly marked as such, and
 must not be misrepresented as being the original software.

 3.  This notice may not be removed or altered from any source
 distribution.

 -------------------------------------------------------------*/
#include <gccore.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <ogc/mutex.h>
#include <ogc/machine/processor.h>
#include "memory/mem2.hpp"
#include "usbstorage.h"
#include "usbstorage_libogc.h"
#include "usbthread.h"
#include "gecko/gecko.hpp"

/* IOCTL commands */
#define UMS_BASE			(('U'<<24)|('M'<<16)|('S'<<8))
#define USB_IOCTL_UMS_INIT				(UMS_BASE+0x1)
#define USB_IOCTL_UMS_GET_CAPACITY		(UMS_BASE+0x2)
#define USB_IOCTL_UMS_READ_SECTORS		(UMS_BASE+0x3)
#define USB_IOCTL_UMS_WRITE_SECTORS		(UMS_BASE+0x4)
#define USB_IOCTL_UMS_READ_STRESS		(UMS_BASE+0x5)
#define USB_IOCTL_UMS_SET_VERBOSE		(UMS_BASE+0x6)
#define USB_IOCTL_UMS_UMOUNT			(UMS_BASE+0x10)
#define USB_IOCTL_UMS_WATCHDOG			(UMS_BASE+0x80)

#define USB_IOCTL_UMS_TESTMODE			(UMS_BASE+0x81)
#define USB_IOCTL_SET_PORT				(UMS_BASE+0x83)

#define MAX_SECTOR_SIZE			4096
#define MAX_BUFFER_SECTORS		128
#define UMS_HEAPSIZE			2*1024
#define USB_MEM2_SIZE			MAX_BUFFER_SECTORS*MAX_SECTOR_SIZE

/* Variables */
static char fs[] ATTRIBUTE_ALIGN(32) = "/dev/usb2";
static char fs2[] ATTRIBUTE_ALIGN(32) = "/dev/usb123";
static char fs3[] ATTRIBUTE_ALIGN(32) = "/dev/usb/ehc";

u8 *mem2_ptr = NULL;
s32 hid = -1, fd = -1;
s8 usb2_port = -1;  //current USB port
bool hddInUse[2] = { false, false };
u32 hdd_sector_size[2] = { 512, 512 };
bool first = false;
int usb_libogc_mode = 0;
static u8 *usb_vbuf = NULL;// a write read back: guard, data, guard (also a read's second copy)
static u8 *usb_gbuf = NULL;// the guards as they were before the write
static u32 hdd_sectors[2] = { 0, 0 };

static inline s32 __USBStorage_isMEM2Buffer(const void *buffer)
{
	u32 high_addr = ((u32)buffer) >> 24;
	return(high_addr == 0x90) || (high_addr == 0xD0);
}

static void usb_lock(void);
static void usb_unlock(void);

s32 USBStorage2_Init(u32 port)
{
	/* allocate buf2 */
	if(mem2_ptr == NULL)
		mem2_ptr = MEM2_alloc(USB_MEM2_SIZE);

	if(usb_libogc_mode)
	{
		USBKeepAliveThreadReset();
		__io_usbstorage_ogc.startup();
		return (USBStorage2_GetCapacity(port, &hdd_sector_size[port]) == 0) ? IPC_ENOENT : 0;
	}

	if(hddInUse[port])
		return 0;

	/* Create heap */
	if(hid < 0)
	{
		hid = iosCreateHeap(UMS_HEAPSIZE);
		if (hid < 0) return IPC_ENOMEM;
	}

	/* Open USB device */
	if (fd < 0) fd = IOS_Open(fs, 0);
	if (fd < 0) fd = IOS_Open(fs2, 0);
	if (fd < 0) fd = IOS_Open(fs3, 0);
	if (fd < 0) return fd;

	USBStorage2_SetPort(port);

	/* Initialize USB storage */
	IOS_IoctlvFormat(hid, fd, USB_IOCTL_UMS_INIT, ":");

	/* Get device capacity */
	if(USBStorage2_GetCapacity(port, &hdd_sector_size[port]) == 0)
		return IPC_ENOENT;

	hddInUse[port] = true;

	return 0; // 0->HDD, 1->DVD
}

void USBStorage2_Deinit()
{
	/* Close USB device */
	if(usb_libogc_mode)
	{
		USBKeepAliveThreadReset();
		__io_usbstorage_ogc.shutdown();
	}
	else if(fd >= 0)
		IOS_Close(fd);  // not sure to close the fd is needed
	usb_lock();
	if(mem2_ptr != NULL)
		MEM2_free(mem2_ptr);
	mem2_ptr = NULL;
	if(usb_vbuf != NULL)
		MEM2_free(usb_vbuf);
	usb_vbuf = NULL;
	if(usb_gbuf != NULL)
		MEM2_free(usb_gbuf);
	usb_gbuf = NULL;
	usb_unlock();

	/* Reset Variables */
	if(usb2_port == 0 || usb2_port == 1)
	{
		hddInUse[usb2_port] = false;
		usb2_port = -1;
	}
	fd = -1;
}

s32 USBStorage2_SetPort(s8 port)
{
	//! Port = 2 is handle in the loader, no need to handle it in cIOS
	if(port > 1 || port < 0)
		return -1;

	if(port == usb2_port)
		return 0;

	s32 ret = -1;
	usb2_port = port;
	first = true;

	gprintf("Changing USB port to port %i....\n", port);
	//must be called before USBStorage2_Init (default port 0)
	if(fd >= 0)
		ret = IOS_IoctlvFormat(hid, fd, USB_IOCTL_SET_PORT, "i:", usb2_port);

	return ret;
}

s8 USBStorage2_GetPort()
{
	return usb2_port;
}

s32 USBStorage2_GetCapacity(u32 port, u32 *_sector_size)
{
	if((usb_libogc_mode && !__io_usbstorage_ogc.isInserted()) || (!usb_libogc_mode && fd < 0))
		return 0;

	u32 numSectors = 0;
	u32 sectorSize = 0;
	USBStorage2_SetPort(port);
	if(usb_libogc_mode)
	{
		USBKeepAliveThreadReset();
		USB_OGC_GetCapacity(&numSectors, &sectorSize);
	}
	else
		numSectors = IOS_IoctlvFormat(hid, fd, USB_IOCTL_UMS_GET_CAPACITY, ":i", &sectorSize);
	if(port <= 1 && numSectors)
		hdd_sectors[port] = numSectors;// the last sector's number: the guards stop short of it

	if(first && numSectors && sectorSize)
	{
		gprintf(" * * * * * * * * * * * *\n");
		gprintf(" * HDD Information\n * Sectors: %lu\n", numSectors);
		u32 size = ((((numSectors / 1024U) * sectorSize) / 1024U) / 1024U);
		if(size >= 1000U)
			gprintf(" * Size [Sector Size]: %lu.%lu TB [%u]\n", size / 1024U, (size * 100U) % 1024U, sectorSize);
		else
			gprintf(" * Size [Sector Size]: %lu GB [%u]\n", size, sectorSize);
		gprintf(" * * * * * * * * * * * *\n");
		first = false;
	}

	if(numSectors && _sector_size)
		*_sector_size = sectorSize;

	return numSectors;
}

/* Reading and writing (as in sdhc.c, which explains it in full): every transfer goes through
   mem2_ptr, and a read is copied out only once it has succeeded, so a failed read never leaves
   libfat a cache page labelled with sectors it no longer holds - on this drive that would put
   the saves at risk. A failed transfer is tried again, and the calls are serialised, since the
   buffer is shared and several threads use the drive. */
#define USB_TRIES	4

static mutex_t usb_mutex = LWP_MUTEX_NULL;
static u32 usb_retries = 0;// transfers that worked only when tried again
static u32 usb_failures = 0;// transfers that failed every time

static void usb_lock(void)
{
	if(usb_mutex == LWP_MUTEX_NULL)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		if(usb_mutex == LWP_MUTEX_NULL)
			LWP_MutexInit(&usb_mutex, false);
		_CPU_ISR_Restore(level);
	}
	LWP_MutexLock(usb_mutex);
}

static void usb_unlock(void)
{
	LWP_MutexUnlock(usb_mutex);
}

/* Checked transfers (2026-12-17). On the saves drive the cIOS's USB driver has twice put a 32 KB
   write the wrong number of sectors along after a failed transfer (31 sectors on, then one sector
   back: a packet repeated or lost across a reset), over the boot sector and the FAT. So:
   - a write is read back with USB_GUARD_SECTORS either side (saved before it), and what came back
     wrong - the data, or a neighbour it spilled onto - is written again, up to USB_WRITE_ROUNDS
     times; then the write fails, so libfat stops instead of building on a damaged drive;
   - a read of up to USB_CHECKED_READ sectors (the FAT and folder pages libfat keeps and writes back)
     is read twice and must agree, so a shifted page isn't taken in and later written back. */
#define USB_GUARD_SECTORS	64	// the furthest shift seen was 31 sectors
#define USB_WRITE_ROUNDS	3
#define USB_CHECKED_READ	64
#define USB_READ_TRIES		4

static u32 usb_fixed = 0;// writes or reads that came back wrong and were put right
static u32 usb_refused = 0;// that couldn't be: the call failed

static bool usb_check_buffers(void)
{
	if(usb_vbuf == NULL)
		usb_vbuf = MEM2_alloc((MAX_BUFFER_SECTORS + 2 * USB_GUARD_SECTORS) * MAX_SECTOR_SIZE);
	if(usb_gbuf == NULL)
		usb_gbuf = MEM2_alloc(2 * USB_GUARD_SECTORS * MAX_SECTOR_SIZE);
	return usb_vbuf != NULL && usb_gbuf != NULL;
}

/* one transfer to or from buf (MEM2, 32-byte aligned), at most MAX_BUFFER_SECTORS: >= 0 when it worked */
static s32 usb_transfer(bool write, u32 port, u32 sector, u32 secs, u8 *buf)
{
	if(usb_libogc_mode)
	{
		USBKeepAliveThreadReset();
		bool ok;
		if(write)
			ok = __io_usbstorage_ogc.writeSectors(sector, secs, buf);
		else
		{
			reading = true;
			ok = __io_usbstorage_ogc.readSectors(sector, secs, buf);
			reading = false;
		}
		return ok ? 0 : -1;
	}
	return IOS_IoctlvFormat(hid, fd, write ? USB_IOCTL_UMS_WRITE_SECTORS : USB_IOCTL_UMS_READ_SECTORS,
		"ii:d", sector, secs, buf, secs * hdd_sector_size[port]);
}

static s32 usb_transfer_tries(bool write, u32 port, u32 sector, u32 secs, u8 *buf)
{
	s32 ret = -1;
	for(int attempt = 0; attempt < USB_TRIES; ++attempt)
	{
		if(attempt > 0)
			usleep(attempt * 20000);// 20, 40, 60 ms
		ret = usb_transfer(write, port, sector, secs, buf);
		if(ret >= 0)
		{
			if(attempt > 0)
				usb_retries++;
			return ret;
		}
	}
	usb_failures++;
	return ret;
}

/* any number of sectors, in pieces the driver takes */
static s32 usb_span(bool write, u32 port, u32 sector, u32 secs, u8 *buf)
{
	s32 ret = 0;
	while(secs > 0 && ret >= 0)
	{
		const u32 n = secs > MAX_BUFFER_SECTORS ? MAX_BUFFER_SECTORS : secs;
		ret = usb_transfer_tries(write, port, sector, n, buf);
		buf += n * hdd_sector_size[port];
		sector += n;
		secs -= n;
	}
	return ret;
}

/* mem2_ptr's secs sectors to sector, read back with the guards either side */
static s32 usb_write_checked(u32 port, u32 sector, u32 secs)
{
	const u32 ss = hdd_sector_size[port];
	const u32 lo = sector >= USB_GUARD_SECTORS ? sector - USB_GUARD_SECTORS : 0;
	u32 hi = sector + secs + USB_GUARD_SECTORS;
	if(hdd_sectors[port] > sector + secs && hi > hdd_sectors[port])
		hi = hdd_sectors[port];
	const u32 before = sector - lo, after = hi - (sector + secs);
	u8 *gBefore = usb_gbuf, *gAfter = usb_gbuf + before * ss;
	if(usb_span(false, port, lo, before, gBefore) < 0 || usb_span(false, port, sector + secs, after, gAfter) < 0)
	{
		gprintf("USB write check: couldn't read around sectors %u+%u: write refused\n", sector, secs);
		usb_refused++;
		return -1;
	}
	for(int round = 0; round < USB_WRITE_ROUNDS; ++round)
	{
		s32 ret = usb_transfer_tries(true, port, sector, secs, mem2_ptr);// failed or not: what's there is checked
		bool read = usb_span(false, port, lo, hi - lo, usb_vbuf) >= 0;
		bool dataOk = read && memcmp(usb_vbuf + before * ss, mem2_ptr, secs * ss) == 0;
		bool beforeOk = read && memcmp(usb_vbuf, gBefore, before * ss) == 0;
		bool afterOk = read && memcmp(usb_vbuf + (before + secs) * ss, gAfter, after * ss) == 0;
		if(ret >= 0 && dataOk && beforeOk && afterOk)
		{
			if(round > 0)
			{
				usb_fixed++;
				gprintf("USB write check: sectors %u+%u right after %d round(s)\n", sector, secs, round + 1);
			}
			return ret;
		}
		gprintf("USB write check: sectors %u+%u: write %s, read back %s, data %s, %u before %s, %u after %s (round %d)\n",
			sector, secs, ret >= 0 ? "ok" : "FAILED", read ? "ok" : "FAILED", dataOk ? "right" : "WRONG",
			before, beforeOk ? "unchanged" : "CHANGED", after, afterOk ? "unchanged" : "CHANGED", round + 1);
		if(read && !beforeOk)
			usb_span(true, port, lo, before, gBefore);
		if(read && !afterOk)
			usb_span(true, port, sector + secs, after, gAfter);
	}
	usb_refused++;
	gprintf("USB write check: sectors %u+%u still wrong after %d rounds: write refused\n", sector, secs, USB_WRITE_ROUNDS);
	return -1;
}

/* secs sectors into mem2_ptr; small reads twice, until two agree */
static s32 usb_read_checked(u32 port, u32 sector, u32 secs)
{
	s32 ret = usb_transfer_tries(false, port, sector, secs, mem2_ptr);
	if(ret < 0 || secs > USB_CHECKED_READ)
		return ret;
	const u32 size = secs * hdd_sector_size[port];
	for(int i = 0; i < USB_READ_TRIES; ++i)
	{
		ret = usb_transfer_tries(false, port, sector, secs, usb_vbuf);
		if(ret < 0)
			return ret;
		if(memcmp(mem2_ptr, usb_vbuf, size) == 0)
		{
			if(i > 0)
			{
				usb_fixed++;
				gprintf("USB read check: sectors %u+%u agreed on read %d\n", sector, secs, i + 2);
			}
			return ret;
		}
		gprintf("USB read check: sectors %u+%u came back different on read %d\n", sector, secs, i + 2);
		memcpy(mem2_ptr, usb_vbuf, size);
	}
	usb_refused++;
	gprintf("USB read check: sectors %u+%u never read the same twice: read refused\n", sector, secs);
	return -1;
}

static s32 usb_rw(bool write, u32 port, u32 sector, u32 numSectors, u8 *buffer)
{
	if(buffer == NULL || port > 1)
		return -1;
	usb_lock();
	if(mem2_ptr == NULL || (!usb_libogc_mode && fd < 0) || !usb_check_buffers())
	{
		usb_unlock();
		return mem2_ptr == NULL || usb_vbuf == NULL || usb_gbuf == NULL ? IPC_ENOMEM : fd;
	}
	if(!usb_libogc_mode)
		USBStorage2_SetPort(port);
	const u32 secSize = hdd_sector_size[port];
	s32 ret = 0;
	while(numSectors > 0 && ret >= 0)
	{
		const u32 secs = numSectors > MAX_BUFFER_SECTORS ? MAX_BUFFER_SECTORS : numSectors;
		const u32 size = secs * secSize;
		if(write)
		{
			memcpy(mem2_ptr, buffer, size);
			ret = usb_write_checked(port, sector, secs);
		}
		else
		{
			ret = usb_read_checked(port, sector, secs);
			if(ret >= 0)
				memcpy(buffer, mem2_ptr, size);
		}
		buffer += size;
		sector += secs;
		numSectors -= secs;
	}
	usb_unlock();
	return ret;
}

void USBStorage2_GetCheckCounts(u32 *fixed, u32 *refused)
{
	*fixed = usb_fixed;
	*refused = usb_refused;
}

s32 USBStorage2_ReadSectors(u32 port, u32 sector, u32 numSectors, void *buffer)
{
	return usb_rw(false, port, sector, numSectors, (u8 *)buffer);
}

s32 USBStorage2_WriteSectors(u32 port, u32 sector, u32 numSectors, const void *buffer)
{
	return usb_rw(true, port, sector, numSectors, (u8 *)buffer);
}

void USBStorage2_GetErrorCounts(u32 *retries, u32 *failures)
{
	*retries = usb_retries;
	*failures = usb_failures;
}

s32 USBStorage2_GetSectorSize()
{
	if(usb2_port == 0 || usb2_port == 1)
		return hdd_sector_size[usb2_port];
	return 0;
}

static bool __usbstorage_Startup(void)
{
	return USBStorage2_Init(0) >= 0;
}

static bool __usbstorage_IsInserted(void)
{
	return (USBStorage2_GetCapacity(0, NULL) != 0);
}

static bool __usbstorage_ReadSectors(u32 sector, u32 numSectors, void *buffer)
{
	return (USBStorage2_ReadSectors(0, sector, numSectors, buffer) >= 0);
}

static bool __usbstorage_WriteSectors(u32 sector, u32 numSectors, const void *buffer)
{
	return (USBStorage2_WriteSectors(0, sector, numSectors, buffer) >= 0);
}

static bool __usbstorage_ClearStatus(void)
{
	return true;
}

static bool __usbstorage_Shutdown(void)
{
	hddInUse[0] = false;
	hdd_sector_size[0] = 512;
	return true;
}

const DISC_INTERFACE __io_usbstorage2_port0 = {
	DEVICE_TYPE_WII_UMS, FEATURE_MEDIUM_CANREAD | FEATURE_MEDIUM_CANWRITE | FEATURE_WII_USB,
	(FN_MEDIUM_STARTUP) &__usbstorage_Startup,
	(FN_MEDIUM_ISINSERTED) &__usbstorage_IsInserted,
	(FN_MEDIUM_READSECTORS) &__usbstorage_ReadSectors,
	(FN_MEDIUM_WRITESECTORS) &__usbstorage_WriteSectors,
	(FN_MEDIUM_CLEARSTATUS) &__usbstorage_ClearStatus,
	(FN_MEDIUM_SHUTDOWN) &__usbstorage_Shutdown
};

static bool __usbstorage_Startup2(void)
{
	return USBStorage2_Init(1) >= 0;
}

static bool __usbstorage_IsInserted2(void)
{
	return (USBStorage2_GetCapacity(1, NULL) != 0);
}

static bool __usbstorage_ReadSectors2(u32 sector, u32 numSectors, void *buffer)
{
	return (USBStorage2_ReadSectors(1, sector, numSectors, buffer) >= 0);
}

static bool __usbstorage_WriteSectors2(u32 sector, u32 numSectors, const void *buffer)
{
	return (USBStorage2_WriteSectors(1, sector, numSectors, buffer) >= 0);
}

static bool __usbstorage_Shutdown2(void)
{
	hddInUse[1] = false;
	hdd_sector_size[1] = 512;
	return true;
}

const DISC_INTERFACE __io_usbstorage2_port1 = {
	DEVICE_TYPE_WII_UMS, FEATURE_MEDIUM_CANREAD | FEATURE_MEDIUM_CANWRITE | FEATURE_WII_USB,
	(FN_MEDIUM_STARTUP) &__usbstorage_Startup2,
	(FN_MEDIUM_ISINSERTED) &__usbstorage_IsInserted2,
	(FN_MEDIUM_READSECTORS) &__usbstorage_ReadSectors2,
	(FN_MEDIUM_WRITESECTORS) &__usbstorage_WriteSectors2,
	(FN_MEDIUM_CLEARSTATUS) &__usbstorage_ClearStatus,
	(FN_MEDIUM_SHUTDOWN) &__usbstorage_Shutdown2
};
