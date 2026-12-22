
#ifndef _GECKO_HPP_
#define _GECKO_HPP_

#include <gccore.h>

void Gecko_Init(void);
void LogToSD_SetBuffer(bool buf);
extern char gprintfLast[48];// the start of the last line logged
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
