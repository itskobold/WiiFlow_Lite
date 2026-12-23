
#include <gccore.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <sys/iosupport.h>
#include <stdarg.h>

#include "gecko.hpp"
#include "memory/mem2.hpp"
#include "wifi_gecko.hpp"

#define GPRINTF_SIZE	256
#define SDWRITE_SIZE	8192

bool geckoinit = false;
bool sd_inited = false;
bool bufferMessages = true;// until the settings are read: [DEBUG] logging decides

char sdwritebuffer[SDWRITE_SIZE];
static volatile u32 sdwriteLength = 0;
static volatile bool sdwriteHeld = false;

//static ssize_t __out_write(struct _reent *r __attribute__((unused)), int fd __attribute__((unused)), const char *ptr, size_t len)
static ssize_t __out_write(struct _reent *r __attribute__((unused)), void *fd __attribute__((unused)), const char *ptr, size_t len)
{
	if(geckoinit && ptr)
	{
		u32 level;
		level = IRQ_Disable();
		usb_sendbuffer_safe(1, ptr, len);
		IRQ_Restore(level);
	}
	return len;
}

static const devoptab_t gecko_out = {
	"stdout",		// device name
	0,				// size of file structure
	NULL,			// device open
	NULL,			// device close
	__out_write,	// device write
	NULL,			// device read
	NULL,			// device seek
	NULL,			// device fstat
	NULL,			// device stat
	NULL,			// device link
	NULL,			// device unlink
	NULL,			// device chdir
	NULL,			// device rename
	NULL,			// device mkdir
	0,				// dirStateSize
	NULL,			// device diropen_r
	NULL,			// device dirreset_r
	NULL,			// device dirnext_r
	NULL,			// device dirclose_r
	NULL,			// device statvfs_r
	NULL,			// device ftruncate_r
	NULL,			// device fsync_r
	NULL,			// device deviceData
	NULL,			// device chmod_r
	NULL,			// device fchmod_r
	NULL,			// device rmdir_r
	NULL,			// lstat_r
	NULL,			// utimes_r
	NULL,			// fpathconf_r
	NULL,			// pathconf_r
	NULL,			// symlink_r
	NULL,			// readlink_r
};

static void USBGeckoOutput()
{
	devoptab_list[STD_OUT] = &gecko_out;
	devoptab_list[STD_ERR] = &gecko_out;
}

static char ascii(char s)
{
	if(s < 0x20)
		return '.';
	if(s > 0x7E)
		return '.';
	return s;
}

void LogToSD_Write(void)
{
	static volatile bool writing = false;
	if(sd_inited == false || bufferMessages == false)
		return;
	u32 level = IRQ_Disable();
	u32 len = writing ? 0 : sdwriteLength;// one thread at a time: the lines of others go with the next
	if(len > 0)
		writing = true;
	IRQ_Restore(level);
	if(len == 0)
		return;

	FILE *outfile = fopen("sd:/wiiflow.log", "a");
	if(outfile)
	{
		fwrite(sdwritebuffer, 1, len, outfile);
		fclose(outfile);
		/* what came in the meantime stays */
		level = IRQ_Disable();
		sdwriteLength = sdwriteLength - len;
		memmove(sdwritebuffer, sdwritebuffer + len, sdwriteLength);
		IRQ_Restore(level);
	}
	writing = false;
}

void LogToSD_Hold(bool hold)
{
	sdwriteHeld = hold;
	if(!hold)
		LogToSD_Write();
}

unsigned int LogToSD_Held(void)
{
	return sdwriteLength;
}

static void WriteToFile(const char* tmp, size_t len)
{
	if(bufferMessages == false)
		return;

	u32 level = IRQ_Disable();
	if(sdwriteLength + len <= SDWRITE_SIZE)
	{
		memcpy(sdwritebuffer + sdwriteLength, tmp, len);
		sdwriteLength = sdwriteLength + len;
	}
	IRQ_Restore(level);

	if(!sdwriteHeld)
		LogToSD_Write();
}

void Gecko_Init(void)
{
	USBGeckoOutput();

	u32 geckoattached = usb_isgeckoalive(EXI_CHANNEL_1);
	if(geckoattached)
	{
		geckoinit = true;
		usb_flush(EXI_CHANNEL_1);
		const char *initstr = "USB Gecko inited.\n";
		__out_write(NULL, 0, initstr, strlen(initstr));
	}
}

void Log_Enable(bool enable)
{
	if(!enable)
		sdwriteLength = 0;// what came before the settings were read
	bufferMessages = enable;
	sd_inited = true;
}

bool Log_Enabled(void)
{
	return bufferMessages;
}

#ifdef __cplusplus
extern "C"
{
#endif

void gprintf(const char *format, ...)
{
	if(!bufferMessages)
		return;
	char gprintfBuffer[GPRINTF_SIZE];// its own: several threads log at once
	va_list va;
	va_start(va, format);
	int length = vsnprintf(gprintfBuffer, GPRINTF_SIZE - 1, format, va);
	va_end(va);
	/* vsnprintf's answer is the length without a limit */
	size_t len = length < 0 ? 0 : (length > GPRINTF_SIZE - 2 ? GPRINTF_SIZE - 2 : length);

	__out_write(NULL, 0, gprintfBuffer, len);
	WiFiDebugger.Send(gprintfBuffer, len);
	WriteToFile(gprintfBuffer, len);
}

void ghexdump(void *d, int len)
{
	if(!bufferMessages)
		return;
	u8 *data;
	int i, off;
	data = (u8*)d;

	gprintf("\n       0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F  0123456789ABCDEF");
	gprintf("\n====  ===============================================  ================\n");

	for (off = 0; off < len; off += 16)
	{
		gprintf("%04x  ",off);
		for(i = 0; i < 16; i++)
		{
			if((i+off)>=len)
				gprintf("   ");
			else
				gprintf("%02x ",data[off+i]);
		}
		gprintf(" ");
		for(i = 0; i < 16; i++)
		{
			if((i+off)>=len)
				gprintf(" ");
			else
				gprintf("%c",ascii(data[off+i]));
		}
		gprintf("\n");
	}
}

#ifdef __cplusplus
}
#endif
