/*-------------------------------------------------------------

Copyright (C) 2008 dhewg

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any
damages arising from the use of this software.

Permission is granted to anyone to use this software for any
purpose, including commercial applications, and to alter it and
redistribute it freely, subject to the following restrictions:

1.	The origin of this software must not be misrepresented; you
must not claim that you wrote the original software. If you use
this software in a product, an acknowledgment in the product
documentation would be appreciated but is not required.

2.	Altered source versions must be plainly marked as such, and
must not be misrepresented as being the original software.

3.	This notice may not be removed or altered from any source
distribution.

-------------------------------------------------------------*/

#include <sys/iosupport.h>
#include <reent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <fcntl.h>
#include <unistd.h>

#include "log_console.h"

static bool gecko = false;
static const devoptab_t *dot_video = NULL;
static VIRetraceCallback rcb = NULL;
static char **log = NULL;
static u16 log_size = 0;
static u16 log_next = 0;
static bool log_active = true;
static bool video_active = true;
static mutex_t console_mutex = 0;
/*
 * The log. Syncing the file on every line cost seconds before the picture
 * appeared, so it is kept in memory and written in one go when the player
 * leaves. log_console_set_file(path, true) writes and syncs every line
 * instead, for finding a hang or a crash.
 */
#define LOG_MEM_SIZE (96 * 1024)
static char log_mem[LOG_MEM_SIZE];
static int log_mem_len = 0;
static int log_fd = -1;
static char log_path[256];

static void log_file_write(const char *ptr, int len) {
	if (len <= 0)
		return;
	if (log_fd >= 0) {
		write(log_fd, ptr, len);
		fsync(log_fd);
		return;
	}
	if (len > LOG_MEM_SIZE - log_mem_len)
		len = LOG_MEM_SIZE - log_mem_len;	/* full: the start matters most */
	memcpy(log_mem + log_mem_len, ptr, len);
	log_mem_len += len;
}

/* Where the log goes (an empty path: nowhere). */
void log_console_set_file(const char *path, bool sync) {
	snprintf(log_path, sizeof(log_path), "%s", path);
	if (!sync || !log_path[0])
		return;
	log_fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (log_fd >= 0 && log_mem_len > 0) {
		write(log_fd, log_mem, log_mem_len);
		fsync(log_fd);
	}
}

/* Write out and close the log: before the card is unmounted. */
void log_console_close_file(void) {
	if (log_fd < 0 && log_path[0]) {
		log_fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (log_fd >= 0)
			write(log_fd, log_mem, log_mem_len);
	}
	if (log_fd >= 0) {
		fsync(log_fd);
		close(log_fd);
		log_fd = -1;
	}
	log_path[0] = 0;
}

/* Write to the log file only, not the screen. */
void log_console_file_printf(const char *fmt, ...) {
	char buf[512];
	va_list ap;
	int len;

	va_start(ap, fmt);
	len = vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	if (len > (int)sizeof(buf) - 1)
		len = sizeof(buf) - 1;
	log_file_write(buf, len);
}

static int __out_write(struct _reent *r, int fd, const char *ptr, int len) {
	u32 level;
	u16 l;

	if (!ptr || len <= 0)
		return -1;
	LWP_MutexLock(console_mutex);
	if (video_active) {
		dot_video->write_r(r, fd, ptr, len);
	} else {
		if (log_active) {
			l = (log_next + 1) % log_size;
			if (log[l])
				free(log[l]);
			log[l] = strndup(ptr, len);

			log_next = l;
		}
	}

	log_file_write(ptr, len);

	if (gecko) {
		level = IRQ_Disable();
		usb_sendbuffer(1, ptr, len);
		IRQ_Restore(level);
	}
	LWP_MutexUnlock(console_mutex);
	return len;
}

const devoptab_t dot_out = {
	"stdout",	// device name
	0,			// size of file structure
	NULL,		// device open
	NULL,		// device close
	__out_write,// device write
	NULL,		// device read
	NULL,		// device seek
	NULL,		// device fstat
	NULL,		// device stat
	NULL,		// device link
	NULL,		// device unlink
	NULL,		// device chdir
	NULL,		// device rename
	NULL,		// device mkdir
	0,			// dirStateSize
	NULL,		// device diropen_r
	NULL,		// device dirreset_r
	NULL,		// device dirnext_r
	NULL,		// device dirclose_r
	NULL		// device statvfs_r
};
extern u32 *xfb[2];
extern u32 whichfb;
void log_console_init(GXRModeObj *vmode, u16 logsize) {
	u16 i;
	LWP_MutexInit(&console_mutex, false);
#ifndef WIILIB	
	CON_InitEx(vmode, 20, 30, vmode->fbWidth - 40, vmode->xfbHeight - 60);
	//CON_InitEx(vmode, 10, 10 , (vmode->fbWidth / 2)-80, vmode->xfbHeight - 40);
	
#endif
	rcb = VIDEO_SetPostRetraceCallback(NULL);
	VIDEO_SetPostRetraceCallback(rcb);

/*
	VIDEO_ClearFrameBuffer(vmode, xfb[0], COLOR_BLACK);
	VIDEO_ClearFrameBuffer(vmode, xfb[1], COLOR_BLACK);

	VIDEO_SetNextFramebuffer(xfb[whichfb]);
	VIDEO_SetBlack(FALSE);
	VIDEO_Flush();
	VIDEO_WaitVSync();

	if (vmode->viTVMode & VI_NON_INTERLACE)
		VIDEO_WaitVSync();
*/
	gecko = usb_isgeckoalive(1);

	if (log_size && log) {
		for (i = 0; i < log_size; ++i)
			if (log[i])
				free(log[i]);

		free(log);
	}

	log_size = logsize;
	log_next = 0;

	if (log_size) {
		log = (char **) malloc(log_size * sizeof(char *));

		for (i = 0; i < log_size; ++i)
			log[i] = NULL;
	}

	log_active = log_size > 0;

	dot_video = devoptab_list[STD_OUT];
	video_active = true;

	devoptab_list[STD_OUT] = &dot_out;
	devoptab_list[STD_ERR] = &dot_out;
}

void log_console_deinit(void) {
	u16 i;

	if (log_size && log) {
		for (i = 0; i < log_size; ++i)
			if (log[i])
				free(log[i]);

		free(log);
		log = NULL;
	}

	log_size = 0;
	log_next = 0;

	devoptab_list[STD_OUT] = dot_video;
	devoptab_list[STD_ERR] = dot_video;

	VIDEO_SetPostRetraceCallback(rcb);
	LWP_MutexDestroy(console_mutex);
	dot_video = NULL;
}

void log_console_enable_log(bool enable) {
	if (!log_size)
		return;

	log_active = enable;
}

void log_console_enable_video(bool enable) {
	struct _reent *r = _REENT;
	u16 i, l;

	if (video_active == enable)
		return;
	LWP_MutexLock(console_mutex);
	video_active = enable;

	if (enable)
		VIDEO_SetPostRetraceCallback(rcb);
	else
		VIDEO_SetPostRetraceCallback(NULL);

	usleep(100);
	fflush(stdout);
	usleep(100);
	if (!enable || !log_size)
	{
		LWP_MutexUnlock(console_mutex);
		return;
	}
	LWP_MutexUnlock(console_mutex);
	for (i = 0; i < log_size; ++i) {
		l = (log_next + 1 + i) % log_size;
		if (log[l]) {
			dot_video->write_r(r, 0, log[l], strlen(log[l]));
			free(log[l]);
			log[l] = NULL;
		}
	}
	
}
void log_console_change_state_video()
{
	log_console_enable_video(!video_active);
}

