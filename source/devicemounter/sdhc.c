#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <ogcsys.h>
#include <ogc/mutex.h>
#include <ogc/machine/processor.h>
#include "sdhc.h"
#include "wiisd_libogc.h"
#include "memory/mem2.hpp"

/* IOCTL comamnds */
#define IOCTL_SDHC_INIT		0x01
#define IOCTL_SDHC_READ		0x02
#define IOCTL_SDHC_WRITE	0x03
#define IOCTL_SDHC_ISINSERTED	0x04

#define SDHC_HEAPSIZE		0x8000
#define SDHC_MEM2_SIZE		0x10000

int sdhc_mode_sd = 0;
int sdhc_inited = 0;

/* Variables */
static char fs[] ATTRIBUTE_ALIGN(32) = "/dev/sdio/sdhc";

static s32 hid = -1, fd = -1;
static u32 sector_size = SDHC_SECTOR_SIZE;
static void *sdhc_buf2 = NULL;
static void sdhc_lock(void);
static void sdhc_unlock(void);

bool SDHC_Init(void)
{
	s32 ret;

	if (sdhc_inited) return true;

	/* every transfer goes through it (see sdhc_rw) */
	if(sdhc_buf2 == NULL)
		sdhc_buf2 = MEM2_memalign(32, SDHC_MEM2_SIZE);
	if(sdhc_buf2 == NULL)
		return false;

	if (sdhc_mode_sd)
	{
		sdhc_inited = __io_wiisd_ogc.startup();
		return sdhc_inited;
	}

	/* Already open */
	if (fd >= 0) return true;

	/* Create heap */
	if (hid < 0) hid = iosCreateHeap(SDHC_HEAPSIZE);
	if (hid < 0) goto err;

	/* Open SDHC device */
	fd = IOS_Open(fs, 0);
	if (fd < 0) goto err;

	/* Initialize SDHC */
	ret = IOS_IoctlvFormat(hid, fd, IOCTL_SDHC_INIT, ":");
	if (ret) goto err;

	sdhc_inited = 1;
	return true;

err:
	/* Close SDHC device */
	if (fd >= 0)
	{
		IOS_Close(fd);
		fd = -1;
	}

	return false;
}

bool SDHC_Close(void)
{
	sdhc_inited = 0;
	if(sdhc_mode_sd)
	{
		sdhc_lock();
		bool ok = __io_wiisd_ogc.shutdown();
		if(sdhc_buf2 != NULL)
			MEM2_free(sdhc_buf2);
		sdhc_buf2 = NULL;
		sdhc_unlock();
		return ok;
	}
	sdhc_lock();

	/* Close SDHC device */
	if(fd >= 0) {
		IOS_Close(fd);
		fd = -1;
	}
	if(sdhc_buf2 != NULL)
		MEM2_free(sdhc_buf2);
	sdhc_buf2 = NULL;
	sdhc_unlock();

	return true;
}

bool SDHC_IsInserted(void)
{
	s32 ret;
	if(sdhc_mode_sd)
		return __io_wiisd_ogc.isInserted();

	/* Check if SD card is inserted */
	ret = IOS_IoctlvFormat(hid, fd, IOCTL_SDHC_ISINSERTED, ":");

	return (!ret) ? true : false;
}

/* Reading and writing.

   Every transfer goes through sdhc_buf2, and a read is copied out only once it has succeeded.
   libfat reads its cache pages through here: a failed read that had already written part of a
   page left that page labelled with the sectors it held before, but holding other data, and
   every later read of those sectors was answered from it without an error. File data then
   came from the wrong clusters (a cover with another's pixels, a broken banner or sound), or
   failed outright (no cover). Now a failed read changes nothing in the caller's buffer.

   A failed transfer is tried again (a large SD card can be slow to answer), and the calls are
   serialised: the buffer is shared, and more than one thread reads the card. */
#define SDHC_TRIES		4
#define SDHC_BUF_SECTORS	(SDHC_MEM2_SIZE / SDHC_SECTOR_SIZE)

static mutex_t sdhc_mutex = LWP_MUTEX_NULL;
static u32 sdhc_retries = 0;// transfers that worked only when tried again
static u32 sdhc_failures = 0;// transfers that failed every time

static void sdhc_lock(void)
{
	if(sdhc_mutex == LWP_MUTEX_NULL)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		if(sdhc_mutex == LWP_MUTEX_NULL)
			LWP_MutexInit(&sdhc_mutex, false);
		_CPU_ISR_Restore(level);
	}
	LWP_MutexLock(sdhc_mutex);
}

static void sdhc_unlock(void)
{
	LWP_MutexUnlock(sdhc_mutex);
}

/* one transfer of at most SDHC_BUF_SECTORS, to or from the aligned buffer */
static bool sdhc_transfer(bool write, u32 sector, u32 count, void *aligned)
{
	if(sdhc_mode_sd)
		return write ? __io_wiisd_ogc.writeSectors(sector, count, aligned)
			: __io_wiisd_ogc.readSectors(sector, count, aligned);
	if(fd < 0)
		return false;
	return IOS_IoctlvFormat(hid, fd, write ? IOCTL_SDHC_WRITE : IOCTL_SDHC_READ, "ii:d",
		sector, count, aligned, count * sector_size) == 0;
}

static bool sdhc_transfer_tries(bool write, u32 sector, u32 count, void *aligned)
{
	for(int attempt = 0; attempt < SDHC_TRIES; ++attempt)
	{
		if(attempt > 0)
			usleep(attempt * 20000);// 20, 40, 60 ms: let a slow card catch up
		if(sdhc_transfer(write, sector, count, aligned))
		{
			if(attempt > 0)
				sdhc_retries++;
			return true;
		}
	}
	sdhc_failures++;
	return false;
}

static bool sdhc_rw(bool write, u32 sector, u32 count, u8 *buffer)
{
	if(buffer == NULL)
		return false;
	sdhc_lock();
	bool ok = sdhc_buf2 != NULL;// NULL once the card is closed
	while(count > 0 && ok)
	{
		const u32 cnt = count > SDHC_BUF_SECTORS ? SDHC_BUF_SECTORS : count;
		const u32 size = cnt * SDHC_SECTOR_SIZE;
		if(write)
			memcpy(sdhc_buf2, buffer, size);
		ok = sdhc_transfer_tries(write, sector, cnt, sdhc_buf2);
		if(ok && !write)
			memcpy(buffer, sdhc_buf2, size);
		count -= cnt;
		sector += cnt;
		buffer += size;
	}
	sdhc_unlock();
	return ok;
}

bool SDHC_ReadSectors(u32 sector, u32 count, void *buffer)
{
	return sdhc_rw(false, sector, count, (u8*)buffer);
}

bool SDHC_WriteSectors(u32 sector, u32 count, void *buffer)
{
	return sdhc_rw(true, sector, count, (u8*)buffer);
}

void SDHC_GetErrorCounts(u32 *retries, u32 *failures)
{
	*retries = sdhc_retries;
	*failures = sdhc_failures;
}

bool SDHC_ClearStatus(void)
{
	return true;
}

bool __io_SDHC_Close(void)
{
	return true;
}

const DISC_INTERFACE __io_sdhc = {
	DEVICE_TYPE_WII_SD,
	FEATURE_MEDIUM_CANREAD | FEATURE_MEDIUM_CANWRITE | FEATURE_WII_SD,
	(FN_MEDIUM_STARTUP)&SDHC_Init,
	(FN_MEDIUM_ISINSERTED)&SDHC_IsInserted,
	(FN_MEDIUM_READSECTORS)&SDHC_ReadSectors,
	(FN_MEDIUM_WRITESECTORS)&SDHC_WriteSectors,
	(FN_MEDIUM_CLEARSTATUS)&SDHC_ClearStatus,
	(FN_MEDIUM_SHUTDOWN)&SDHC_Close
	//(FN_MEDIUM_SHUTDOWN)&__io_SDHC_Close
};