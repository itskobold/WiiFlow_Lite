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
 * WiiFlow's DVD player: the console side. MPlayer CE cut down to playing the
 * DVD-Video in the drive, started by WiiFlow (source/menu/menu_startup.cpp),
 * which it returns to. Arguments, all optional:
 *
 *   warm=1     WiiFlow has just read the disc: take it over as it spins
 *   data=DIR   where the CSS keys and the log are kept (sd:/... or usb1:/...)
 *   alang=XX   the audio / subtitle / menu language preferred
 *   slang=XX
 *   log=1      write dvdplayer.log in the data folder, on exit
 *   logsync=1  write it line by line (finds a hang, but slows the start)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include <ogcsys.h>
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>
#include <ogc/usbstorage.h>
#include <ogc/dvd.h>
#include <sdcard/wiisd_io.h>
#include <di/di.h>
#include <fat.h>
#include <wiiuse/wpad.h>

#include "config.h"
#include "mpbswap.h"
#include "mp_osd.h"

#include "log_console.h"
#include "gx_supp.h"
#include "plat_gekko.h"
#include "resfs.h"
#include "input/input.h"

extern u32 __di_check_ahbprot(void);
extern int DI_MountWarm(void *buf, u32 timeout_ms);	/* osdep/di.c */
extern void __exception_setreload(int t);
extern int verbose;
extern int enable_restore_points;

#define EXIT_RC_CONFIRMED 3	/* "quit 3" from the Home menu (res/menu.conf) */
#define WARM_TIMEOUT_MS 3000

bool dvd_mode = true;
int dir_play = 0;
bool reset_pressed = false;
bool power_pressed = false;
static bool playback_started = false;

static char data_dir[192];	/* "" when there is nowhere to write */
static bool log_wanted = false;
static bool log_sync = false;
static bool warm = false;

static const DISC_INTERFACE *dvd = &__io_wiidvd;
static bool sd_mounted = false, usb_mounted = false;

/* Milliseconds since the player started, for the log. */
static u64 start_ticks;

#define LOG(fmt, ...) log_console_file_printf("[%5u ms] " fmt, \
	(unsigned)ticks_to_millisecs(gettime() - start_ticks), ##__VA_ARGS__)

static void power_cb(void) {
	power_pressed = true;
}

static void reset_cb(u32 irq, void *ctx) {
	reset_pressed = true;
}

static void log_drive_info(void)
{
	DI_DriveID id ATTRIBUTE_ALIGN(32);
	int ret;

	ret = DI_Identify(&id);
	if (ret == 0)
		LOG("Drive: rev 0x%04X, device code 0x%04X, release date 0x%08X\n",
				id.rev, id.dev_code, id.rel_date);
	else
		LOG("Drive: DI_Identify failed (%d)\n", ret);
}

/* ------------------------------------------------------------------ the drive */

static mutex_t dvd_mutex = LWP_MUTEX_NULL;
static u64 dvd_lasttick = 0;	/* the last read; 0: the disc must be mounted */

#define WATCH_STACKSIZE (8 * 1024)
static u8 watch_stack[WATCH_STACKSIZE] ATTRIBUTE_ALIGN(32);
static lwp_t watch_thread = LWP_THREAD_NULL;
static volatile bool watch_exit = false, watch_done = false;

/* Stops the motor when the disc hasn't been read for a minute (a long pause),
   and notices a disc taken out. */
static void *watch_loop(void *arg)
{
	while (!watch_exit) {
		if (!LWP_MutexTryLock(dvd_mutex)) {
			if (dvd_lasttick > 0) {
				if (!dvd->isInserted())
					dvd_lasttick = 0;
				else if (diff_sec(dvd_lasttick, gettime()) > 60) {
					DI_StopMotor();
					dvd_lasttick = 0;
				}
			}
			LWP_MutexUnlock(dvd_mutex);
		}
		for (int i = 0; i < 20 && !watch_exit; i++)
			usleep(100 * 1000);
	}
	watch_done = true;
	return NULL;
}

/* At most 3 seconds (it looks every 100 ms) */
static bool stop_watch(void)
{
	watch_exit = true;
	if (watch_thread == LWP_THREAD_NULL)
		return true;
	for (int i = 0; i < 300 && !watch_done; i++)
		usleep(10 * 1000);
	if (watch_done)
		LWP_JoinThread(watch_thread, NULL);
	watch_thread = LWP_THREAD_NULL;
	return watch_done;
}

void DVDGekkoTick(bool silent)
{
	if (!dvd_lasttick) {
		LWP_MutexLock(dvd_mutex);
		
		if (dvd->isInserted()) {
			if (!silent) {
				set_osd_msg(OSD_MSG_TEXT, 1, 5000, "Mounting DVD, please wait");
				force_osd();
			}
			
			if (dvd->startup()) {
				dvd_lasttick = gettime();
				LWP_MutexUnlock(dvd_mutex);
				return;
			}
		}
		
		if (!silent) {
			set_osd_msg(OSD_MSG_TEXT, 1, 2000, "Error mounting DVD");
			force_osd();
		}
		
		LWP_MutexUnlock(dvd_mutex);
	} else dvd_lasttick = gettime();
}

/* ------------------------------------------------------------------ the card */

typedef struct {
	u8 status;
	u8 chs_start[3];
	u8 type;
	u8 chs_end[3];
	u32 lba_start;
	u32 block_count;
} ATTRIBUTE_PACKED mbr_partition;

/* The Nth (from 1) FAT partition of the USB drive, as "usb:" */
static bool mount_usb(int number)
{
	static u8 mbr[4096] ATTRIBUTE_ALIGN(32);
	const DISC_INTERFACE *usb = &__io_usbstorage;

	if (!usb->startup() || !usb->isInserted() || !usb->readSectors(0, 1, mbr))
		return false;
	if (mbr[510] == 0x55 && mbr[511] == 0xAA) {
		for (int i = 0, n = 0; i < 4; i++) {
			mbr_partition p;

			memcpy(&p, mbr + 446 + i * 16, sizeof(p));
			if (p.type == 0)
				continue;
			n++;
			if (n == number && (p.type == 0x01 || p.type == 0x04 || p.type == 0x06 ||
			                    p.type == 0x0b || p.type == 0x0c || p.type == 0x0e))
				return fatMount("usb", usb, le2me_32(p.lba_start), 2, 128);
		}
	}
	return number == 1 && fatMount("usb", usb, 0, 2, 128);
}

/* Mount only the device the data folder is on. Without one the disc still
   plays, its keys are just worked out again each time. */
static void mount_data(void)
{
	bool ok = false;

	if (!strncmp(data_dir, "sd:/", 4))
		ok = sd_mounted = __io_wiisd.startup() && __io_wiisd.isInserted() &&
			fatMount("sd", &__io_wiisd, 0, 2, 128);
	else if (!strncmp(data_dir, "usb", 3) && data_dir[3] >= '1' && data_dir[3] <= '4' && data_dir[4] == ':') {
		ok = usb_mounted = mount_usb(data_dir[3] - '0');
		memmove(data_dir + 3, data_dir + 4, strlen(data_dir + 4) + 1);
	}
	if (ok)
		mkdir(data_dir, 0777);
	else
		data_dir[0] = 0;
}

static void shutdown_devices(void)
{
	DI_Close();

	if (sd_mounted) {
		fatUnmount("sd:");
		__io_wiisd.shutdown();
		sd_mounted = false;
	}
	if (usb_mounted) {
		fatUnmount("usb:");
		__io_usbstorage.shutdown();
		usb_mounted = false;
	}
}

/* ------------------------------------------------------------------ the buttons */

/* HOME: pause and open the Home menu (Resume / Return to DVD Menu / Exit),
   or close it again. Any fast forward / fast back returns to 1x first. */
void plat_home_pressed(void)
{
	mplayer_cancel_trick_play();
	
	if (vf_menu_is_shown()) {
		mp_input_queue_cmd(mp_input_parse_cmd("menu hide"));
		if (mplayer_is_paused())
			mp_input_queue_cmd(mp_input_parse_cmd("pause"));
	} else {
		mp_input_queue_cmd(mp_input_parse_cmd("menu show"));
		if (!mplayer_is_paused())
			mp_input_queue_cmd(mp_input_parse_cmd("pause"));
	}
}

/*
 * 1 = Select, -1 = Back/Home (or power/reset), 0 = nothing pressed.
 * Same buttons as the menus: Wii Remote A / B / HOME, GameCube A / B / Start,
 * DS4 (fakemote) Cross / Circle / PS. In fakemote's Classic mode Cross is
 * Classic B and Circle is Classic A.
 */
static int poll_buttons(void)
{
	u32 wdown = 0, pdown = 0;
	
	WPAD_ScanPads();
	PAD_ScanPads();
	
	for (int i = 0; i < WPAD_MAX_WIIMOTES; i++)
		wdown |= WPAD_ButtonsDown(i);
	for (int i = 0; i < PAD_CHANMAX; i++)
		pdown |= PAD_ButtonsDown(i);
	
	if (power_pressed || reset_pressed)
		return -1;
	if ((wdown & (WPAD_BUTTON_A | WPAD_CLASSIC_BUTTON_B)) || (pdown & PAD_BUTTON_A))
		return 1;
	if ((wdown & (WPAD_BUTTON_B | WPAD_BUTTON_HOME | WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_HOME)) ||
		(pdown & (PAD_BUTTON_B | PAD_BUTTON_START)))
		return -1;
	return 0;
}

/* WPAD is never shut down, the controllers are only turned off (controllers_off). libogc's WPAD_Shutdown() has waits without a
   limit (for its thread that saves the pairings, IOS and the Bluetooth adapter), and
   leaving hung in it: a black screen instead of WiiFlow. WiiFlow's return stub
   launches a title, which restarts IOS, and that ends the Bluetooth connection too.
   exit() would call it as well, through the function WPAD_Init() registers for a
   reset, so that one isn't registered (Makefile: --wrap). */
extern void __real_SYS_RegisterResetFunc(sys_resetinfo *info);
static bool wpad_starting = false;

void __wrap_SYS_RegisterResetFunc(sys_resetinfo *info)
{
	if (!wpad_starting)
		__real_SYS_RegisterResetFunc(info);
}

static bool wpad_started = false;

/* WPAD must only be started once: it can't be restarted after a shutdown. */
static void start_input(void)
{
	if (!wpad_started) {
		wpad_starting = true;
		WPAD_Init();
		wpad_starting = false;
		PAD_Init();
		wpad_started = true;
	}
}

/* libbte's, not in the public headers: the active Bluetooth links (the fields used
   here; the rest of struct hci_link follows) and the HCI Disconnect command */
struct link_addr { u8 addr[6]; };
struct link { struct link *next; struct link_addr bdaddr; };
extern struct link *hci_active_links;
extern s8 hci_disconnect(struct link_addr *bdaddr, u8 reason);
#define USER_ENDED 0x13

static bool link_active(const struct link_addr *addr)
{
	bool found = false;
	u32 level;

	_CPU_ISR_Disable(level);
	for (struct link *l = hci_active_links; l && !found; l = l->next)
		found = !memcmp(l->bdaddr.addr, addr->addr, 6);
	_CPU_ISR_Restore(level);
	return found;
}

/* Turn the controllers off, as WiiFlow does (Sys_TurnOffControllers): end each
   Bluetooth link, one at a time and at most 1 second each. Otherwise they stay on
   until they notice that the Wii is gone. */
static void controllers_off(void)
{
	struct link_addr addrs[8];
	int count = 0;
	u32 level;

	if (!wpad_started)
		return;
	_CPU_ISR_Disable(level);
	for (struct link *l = hci_active_links; l && count < 8; l = l->next)
		addrs[count++] = l->bdaddr;
	_CPU_ISR_Restore(level);
	for (int i = 0; i < count; i++) {
		int waited = 0;
		s8 ret;

		_CPU_ISR_Disable(level);
		ret = hci_disconnect(&addrs[i], USER_ENDED);
		_CPU_ISR_Restore(level);
		for (; ret == 0 && waited < 100 && link_active(&addrs[i]); waited++)
			usleep(10 * 1000);
		LOG("controller %d of %d off: %s (%d ms)\n", i + 1, count, ret ? "command failed" :
			link_active(&addrs[i]) ? "no reply" : "yes", waited * 10);
	}
}

static void wait_for_button(void)
{
	start_input();
	
	while (poll_buttons() == 0)
		VIDEO_WaitVSync();
}

/* ------------------------------------------------------------------ start and end */

void plat_playback_started(void)
{
	playback_started = true;
	LOG("playback started\n");
	verbose = 0;	/* -v was for the start only */
}

/* The first picture: what the wait was for. Called for every frame. */
void plat_frame_shown(void)
{
	static bool shown = false;

	if (!shown) {
		shown = true;
		LOG("first frame shown\n");
	}
}

static char log_file[sizeof(data_dir) + 16];

/* Still here 10 seconds after leaving began: something in the way out is stuck.
   Restart the console, which Priiloader starts WiiFlow on again. */
static void leave_stuck(syswd_t alarm, void *arg)
{
	*(vu32 *)0xCD800194 &= ~1;	/* HW_RESETS, the system's */
}

static void leave(const char *why)
{
	static syswd_t alarm;
	struct timespec limit = { 10, 0 };

	if (SYS_CreateAlarm(&alarm) >= 0)
		SYS_SetAlarm(alarm, &limit, leave_stuck, NULL);
	/* from here line by line: a hang below must not lose the log */
	if (log_file[0] && !log_sync)
		log_console_set_file(log_file, true);
	LOG("%s: power=%d reset=%d\n", why, power_pressed, reset_pressed);
	LOG("drive watch stopped: %s\n", stop_watch() ? "yes" : "no");
	controllers_off();
	LOG("stopping the disc\n");
	/* The drive keeps its power in standby with the yellow light (and in
	 * WiiFlow), so the disc would spin on. WiiFlow resets the drive before it
	 * reads a disc, which starts it again. */
	int ret = DI_StopMotor();
	LOG("disc stopped: %s (%d)\n", ret == 0 ? "yes" : "no", ret);
	DI_Close();
	LOG("drive closed, next: the card, then %s\n", power_pressed ? "power off" : "WiiFlow");
	log_console_close_file();
	shutdown_devices();

	if (power_pressed)
		SYS_ResetSystem(SYS_POWEROFF, 0, 0);
}

static void show_message(const char *msg)
{
	printf("\n\n    %s\n\n    Press A to return to WiiFlow.\n", msg);
	wait_for_button();
}

static void preflight_fail(const char *msg)
{
	LOG("can't play: %s\n", msg);
	show_message(msg);
	leave("preflight");
	exit(0);	/* WiiFlow's return stub, or the Wii Menu */
}

/* The disc, ready to read: as WiiFlow left it if possible, else reset and
   spun up from the start. */
static void mount_disc(void)
{
	static u8 sector[2048] ATTRIBUTE_ALIGN(32);
	int ret = -1;

	if (!__di_check_ahbprot())
		preflight_fail("The DVD player has no access to the disc drive.");

	if (warm) {
		ret = DI_MountWarm(sector, WARM_TIMEOUT_MS);
		if (ret == 0 && memcmp(sector + 1, "CD001", 5))
			ret = -2;
		LOG("warm start: %s (%d)\n", ret == 0 ? "ok" : "no", ret);
	}
	if (ret != 0) {
		if (!dvd->isInserted())
			preflight_fail("There is no disc in the drive.");
		printf("\n\n    Reading the disc...\n");
		if (!dvd->startup())
			preflight_fail("The disc couldn't be read.\n\n"
				"    Check that it is a DVD and that it is clean.");
		ret = DI_ReadDVD(sector, 1, 16);
		LOG("cold start: read %d\n", ret);
		/* Newer drives (D3-2 and later) spin the disc up but only read
		 * Nintendo discs. */
		if (ret != 0)
			preflight_fail("This Wii's disc drive can't read DVDs.\n\n"
				"    It needs a drive from an early (2006-2008) Wii.");
	}
	dvd_lasttick = gettime();
}

static char alang[32] = "en", slang[32] = "en";

static char *player_args[] = {
	"dvdplayer",
	"-menu", "-menu-root", "dvd_home",
	"-alang", alang, "-slang", slang,
	"-subfont-osd-scale", "3", "-subfont-text-scale", "3",
	"-nocache",
	"-quiet",
	"-v",
	"dvdnav://"
};

static void parse_args(int argc, char *argv[])
{
	for (int i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!a)
			continue;
		if (!strncmp(a, "data=", 5))
			snprintf(data_dir, sizeof(data_dir), "%s", a + 5);
		else if (!strncmp(a, "alang=", 6) && a[6])
			snprintf(alang, sizeof(alang), "%s", a + 6);
		else if (!strncmp(a, "slang=", 6) && a[6])
			snprintf(slang, sizeof(slang), "%s", a + 6);
		else if (!strcmp(a, "warm=1"))
			warm = true;
		else if (!strcmp(a, "log=1"))
			log_wanted = true;
		else if (!strcmp(a, "logsync=1"))
			log_wanted = log_sync = true;
	}
}

void plat_init(int *argc, char **argv[])
{
	char path[sizeof(data_dir) + 16];

	start_ticks = gettime();
	__exception_setreload(8);
	L2Enhance();
	parse_args(*argc, *argv);

	SYS_SetPowerCallback(power_cb);
	SYS_SetResetCallback(reset_cb);
	LWP_MutexInit(&dvd_mutex, false);

	mpviSetup(0, true);
	log_console_init(vmode, 0);
	setvbuf(stdout, NULL, _IONBF, 0);
	LOG("DVD player, built " __DATE__ " " __TIME__ "\n");
	LOG("IOS %d rev %d, AHBPROT %s\n", IOS_GetVersion(), IOS_GetRevision(),
		__di_check_ahbprot() ? "off (ok)" : "ON");

	start_input();		/* the remotes reconnect while the disc is read */
	mount_data();
	LOG("data folder: %s\n", data_dir[0] ? data_dir : "none");
	if (data_dir[0] && log_wanted) {
		snprintf(log_file, sizeof(log_file), "%s/dvdplayer.log", data_dir);
		log_console_set_file(log_file, log_sync);
	}

	/* MPlayer's own files are in the program */
	resfs_mount();
	strcpy(MPLAYER_DATADIR, RESFS_ROOT);
	strcpy(MPLAYER_CONFDIR, RESFS_ROOT);
	strcpy(MPLAYER_LIBDIR, RESFS_ROOT);
	setenv("HOME", RESFS_ROOT, 1);

	/* the keys found are kept, and only looked for in the titles played */
	if (data_dir[0]) {
		snprintf(path, sizeof(path), "%s/keys", data_dir);
		mkdir(path, 0777);
		setenv("DVDCSS_CACHE", path, 1);
	} else
		setenv("DVDCSS_CACHE", "off", 1);
	setenv("DVDCSS_VERBOSE", "2", 1);
	setenv("DVDREAD_NOKEYS", "1", 1);
	enable_restore_points = 0;

	DI_UseCache(false);	/* libdvdcss does its own buffering (device.c) */
	DI_Init();
	mount_disc();
	log_drive_info();
	LWP_CreateThread(&watch_thread, watch_loop, NULL, watch_stack, WATCH_STACKSIZE, 40);

	log_console_enable_video(false);
	*argc = sizeof(player_args) / sizeof(char *);
	*argv = player_args;
}

/* Back to WiiFlow: at once when the disc has ended or Exit was chosen, after
   a message when it never played. */
void plat_deinit(int rc)
{
	LOG("plat_deinit rc=%d played=%d\n", rc, playback_started);
	log_console_deinit();
	mpviClear();

	if (!playback_started && !power_pressed && !reset_pressed && rc != EXIT_RC_CONFIRMED) {
		mpviSetup(0, true);
		log_console_init(vmode, 0);
		show_message("The disc couldn't be played.");
		log_console_deinit();
		mpviClear();
	}
	leave("plat_deinit");
}
