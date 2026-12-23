
#ifndef _GECKO_HPP_
#define _GECKO_HPP_

#include <gccore.h>

void Gecko_Init(void);
/* The one switch for every log: [DEBUG] logging in wiiflow_lite.ini (default no). WiiFlow's own (SD card,
   USB Gecko, WiFi) and those of what it starts: the launch trace, the virtual SD card's, the DVD player's,
   Nintendont's, Friivolution's, CTGP-R's and fakemote's */
void Log_Enable(bool enable);
bool Log_Enabled(void);
/* Held, gprintf only keeps the lines, and LogToSD_Write puts them on the SD card, from any one thread.
   Opening the file for each line holds up whoever calls gprintf, and the music, which is on the card too */
void LogToSD_Hold(bool hold);
void LogToSD_Write(void);
unsigned int LogToSD_Held(void);

#ifdef __cplusplus
extern "C" {
#endif

void gprintf(const char *format, ...);
void ghexdump(void *d, int len);

#ifdef __cplusplus
}
#endif

#endif
