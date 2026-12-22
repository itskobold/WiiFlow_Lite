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
 * WiiFlow's DVD and stream player: the console side. MPlayer CE cut down to
 * playing the DVD-Video in the drive or a stream from tools/stream_server, started by WiiFlow (source/menu/menu_startup.cpp),
 * which it returns to. Arguments, all optional:
 *
 *   warm=1     WiiFlow has just read the disc: take it over as it spins
 *   data=DIR   where the CSS keys and the log are kept (sd:/... or usb1:/...)
 *   alang=XX   the audio / subtitle / menu language preferred
 *   slang=XX
 *   logsync=1  write the log line by line (finds a hang, but slows the start)
 *   stream=ADDRESS[:PORT]  play that server's streams, not the disc. B returns to
 *              WiiFlow, HOME to its Home menu, left/right change the stream
 *   sound=FILE the rain and music to play with the stream (osdep/ambience.c)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include <ogcsys.h>
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/usbstorage.h>
#include <ogc/dvd.h>
#include <network.h>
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
#include "ambience.h"
#include "keycodes.h"
#include "stream/stream_http.h"
#include "input/input.h"

extern u32 __di_check_ahbprot(void);
extern int DI_MountWarm(void *buf, u32 timeout_ms);	/* osdep/di.c */
extern void __exception_setreload(int t);
extern int verbose;
extern int enable_restore_points;

#define EXIT_RC_CONFIRMED 3	/* "quit 3" from the Home menu (res/menu.conf) */
#define WARM_TIMEOUT_MS 3000

bool dvd_mode = true;
bool stream_mode = false;
int dir_play = 0;
bool reset_pressed = false;
bool power_pressed = false;
static bool playback_started = false;

static char data_dir[192];	/* "" when there is nowhere to write */
static bool log_sync = false;
static bool warm = false;
static char stream_server[80], sound_file[192];
static bool home_wanted = false;	/* WiiFlow's Home menu, when it is back */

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
static volatile bool watch_exit = false;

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
	return NULL;
}

static void stop_watch(void)
{
	watch_exit = true;
	if (watch_thread != LWP_THREAD_NULL) {
		LWP_JoinThread(watch_thread, NULL);
		watch_thread = LWP_THREAD_NULL;
	}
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

/* A path of WiiFlow's (sd:/... or usb1:/...) as one of the player's, its device
   mounted. false: it can't be used. */
static bool use_path(char *path)
{
	static int usb_number = 0;	/* the partition mounted as usb: */
	static bool sd_tried = false;

	if (!strncmp(path, "sd:/", 4)) {
		if (!sd_tried)
			sd_mounted = __io_wiisd.startup() && __io_wiisd.isInserted() &&
				fatMount("sd", &__io_wiisd, 0, 2, 128);
		sd_tried = true;
		return sd_mounted;
	}
	if (!strncmp(path, "usb", 3) && path[3] >= '1' && path[3] <= '4' && path[4] == ':') {
		int number = path[3] - '0';

		if (!usb_number) {
			usb_number = number;
			usb_mounted = mount_usb(number);
		}
		if (!usb_mounted || number != usb_number)
			return false;
		memmove(path + 3, path + 4, strlen(path + 4) + 1);
		return true;
	}
	return false;
}

/* Only the device the data folder is on (and for a stream those of the sounds).
   Without one the disc still plays, its keys are just worked out again each time. */
static void mount_data(void)
{
	if (use_path(data_dir))
		mkdir(data_dir, 0777);
	else
		data_dir[0] = 0;
}

static void shutdown_devices(void)
{
	if (!stream_mode)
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

static bool wpad_started = false;

/* WPAD must only be started once: it can't be restarted after a shutdown. */
static void start_input(void)
{
	if (!wpad_started) {
		WPAD_Init();
		PAD_Init();
		wpad_started = true;
	}
}

static void stop_input(void)
{
	if (wpad_started) {
		WPAD_Disconnect(WPAD_CHAN_ALL);
		WPAD_Shutdown();
		wpad_started = false;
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

/* ------------------------------------------------------------------ the stream */

#define STREAM_TRIES 5		/* in a row, without a picture in between */
#define STREAM_LOG_MS 10000

static volatile bool stream_stepped = false;
static int stream_failed = 0;
static int stream_frames = 0;	/* since the last connection */
extern float cache_fill_status;

static void leave_stream(void)
{
	http_stream_cancel();
	mp_input_queue_cmd(mp_input_parse_cmd("quit 3"));
}

void plat_stream_key(int key)
{
	int dir = key == KEY_RIGHT ? 1 : key == KEY_LEFT ? -1 : 0;

	if (key == 'z' || key == 'b') {
		home_wanted = key == 'z';
		leave_stream();
	} else if (dir && http_stream_count() > 1) {
		http_stream_step(dir);
		stream_stepped = true;
		http_stream_cancel();
		mp_input_queue_cmd(mp_input_parse_cmd("pt_step 1 1"));
	}
}

/* The stream has ended or didn't open: connect again? */
bool plat_stream_again(void)
{
	stream_frames = 0;
	if (power_pressed || reset_pressed)
		return false;
	if (stream_stepped) {
		stream_stepped = false;
		stream_failed = 0;
		return true;
	}
	if (++stream_failed >= STREAM_TRIES)
		return false;
	LOG("connecting again (%d)\n", stream_failed);
	usleep(1000 * 1000);
	return true;
}

/* How well it plays, in the log: 30 frames a second and a cache that stays
   filled are a picture without stutter. */
static void stream_frame(void)
{
	static u64 last = 0;
	static u32 last_received = 0;
	static int frames = 0;
	u64 now = gettime();
	u32 ms = ticks_to_millisecs(now - last);

	stream_failed = 0;
	/* not on the first frame: MPlayer clears its messages after that one */
	if (++stream_frames == 5 && http_stream_count() > 1)
		set_osd_msg(OSD_MSG_TEXT, 1, 3000, "%s", http_stream_name());
	if (stream_frames == 1 || last == 0) {
		last = now;
		last_received = http_stream_received();
		frames = 0;
		return;
	}
	frames++;
	if (ms >= STREAM_LOG_MS) {
		u32 bytes = http_stream_received() - last_received;

		LOG("%d.%d frames/s, %u kbit/s, cache %d%%\n", frames * 1000 / ms,
			(int)((u64)frames * 10000 / ms % 10), (unsigned)((u64)bytes * 8 / ms),
			(int)cache_fill_status);
		last = now;
		last_received += bytes;
		frames = 0;
	}
}

/* The first picture: what the wait was for. Called for every frame. */
void plat_frame_shown(void)
{
	static bool shown = false;

	if (stream_mode)
		stream_frame();

	if (!shown) {
		shown = true;
		LOG("first frame shown\n");
	}
}

static char log_file[sizeof(data_dir) + 16];

static void leave(const char *why)
{
	/* from here line by line: a hang below must not lose the log */
	if (log_file[0] && !log_sync)
		log_console_set_file(log_file, true);
	LOG("%s: power=%d reset=%d\n", why, power_pressed, reset_pressed);
	stop_watch();
	stop_input();
	if (stream_mode) {
		char path[sizeof(data_dir) + 16];
		FILE *f;

		ambience_stop();
		if (data_dir[0]) {
			snprintf(path, sizeof(path), "%s/last", data_dir);
			if (http_stream_count() > 1 && (f = fopen(path, "w"))) {
				fprintf(f, "%d\n", http_stream_current());
				fclose(f);
			}
			snprintf(path, sizeof(path), "%s/home", data_dir);
			if (home_wanted && (f = fopen(path, "w")))
				fclose(f);
		}
		log_console_close_file();
		shutdown_devices();
		net_deinit();
		if (power_pressed)
			SYS_ResetSystem(SYS_POWEROFF, 0, 0);
		return;
	}
	LOG("stopping the disc\n");
	/* The drive keeps its power in standby with the yellow light (and in
	 * WiiFlow), so the disc would spin on. WiiFlow resets the drive before it
	 * reads a disc, which starts it again. */
	int ret = DI_StopMotor();
	LOG("disc stopped: %s (%d)\n", ret == 0 ? "yes" : "no", ret);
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

static char *stream_args[] = {
	"streamplayer",
	"-nosound",
	"-subfont-osd-scale", "3", "-subfont-text-scale", "3",
	"-cache", "3072", "-cache-min", "15",
	"-quiet",
	"-v",
	"stream://"
};

/* The network, the sounds and the entry to start with. */
static void start_stream(void)
{
	char path[sizeof(data_dir) + 16], ip[16] = "";
	int entry = 0;
	s32 ret;
	FILE *f;

	if (data_dir[0]) {
		snprintf(path, sizeof(path), "%s/last", data_dir);
		if ((f = fopen(path, "r"))) {
			if (fscanf(f, "%d", &entry) != 1)
				entry = 0;
			fclose(f);
		}
	}
	if (sound_file[0] && use_path(sound_file))
		ambience_start(sound_file, use_path);

	printf("\n\n    Connecting to the stream...\n");
	ret = if_config(ip, NULL, NULL, true, 20);
	LOG("network: %d %s\n", ret, ip);
	if (ret < 0)
		preflight_fail("The network connection couldn't be started.\n\n"
			"    Check the Wii's internet settings.");
	http_stream_setup(stream_server, CONF_GetAspectRatio() == CONF_ASPECT_16_9, entry);
}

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
		else if (!strncmp(a, "stream=", 7) && a[7]) {
			snprintf(stream_server, sizeof(stream_server), "%s", a + 7);
			stream_mode = true;
		} else if (!strncmp(a, "sound=", 6))
			snprintf(sound_file, sizeof(sound_file), "%s", a + 6);
		else if (!strcmp(a, "warm=1"))
			warm = true;
		else if (!strcmp(a, "logsync=1"))
			log_sync = true;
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
	if (data_dir[0]) {
		snprintf(log_file, sizeof(log_file), "%s/%s", data_dir,
			stream_mode ? "stream.log" : "dvdplayer.log");
		log_console_set_file(log_file, log_sync);
	}

	/* MPlayer's own files are in the program */
	resfs_mount();
	strcpy(MPLAYER_DATADIR, RESFS_ROOT);
	strcpy(MPLAYER_CONFDIR, RESFS_ROOT);
	strcpy(MPLAYER_LIBDIR, RESFS_ROOT);
	setenv("HOME", RESFS_ROOT, 1);

	enable_restore_points = 0;
	if (stream_mode) {
		start_stream();
		log_console_enable_video(false);
		*argc = sizeof(stream_args) / sizeof(char *);
		*argv = stream_args;
		return;
	}

	/* the keys found are kept, and only looked for in the titles played */
	if (data_dir[0]) {
		snprintf(path, sizeof(path), "%s/keys", data_dir);
		mkdir(path, 0777);
		setenv("DVDCSS_CACHE", path, 1);
	} else
		setenv("DVDCSS_CACHE", "off", 1);
	setenv("DVDCSS_VERBOSE", "2", 1);
	setenv("DVDREAD_NOKEYS", "1", 1);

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

	if ((!playback_started || stream_mode) && !power_pressed && !reset_pressed && rc != EXIT_RC_CONFIRMED) {
		mpviSetup(0, true);
		log_console_init(vmode, 0);
		show_message(!stream_mode ? "The disc couldn't be played." :
			playback_started ? "The stream has stopped." :
			"The stream couldn't be opened.\n\n"
			"    Is the stream server running on the computer?");
		log_console_deinit();
		mpviClear();
	}
	leave("plat_deinit");
}
