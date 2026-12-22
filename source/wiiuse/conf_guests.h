/* WiiFlow: the SYSCONF guest controllers (paired with 1 + 2 until the console is turned off), from
   newer libogc's ogc/conf.h, which 2.4.0's lacks */
#ifndef _CONF_GUESTS_H_
#define _CONF_GUESTS_H_

#include <gctypes.h>
#include <ogc/conf.h>

#ifndef CONF_PAD_ACTIVE_AND_OTHER
#define CONF_PAD_ACTIVE_AND_OTHER (CONF_PAD_MAX_ACTIVE + 2)

typedef struct _conf_pad_guest_device {
	u8 bdaddr[6];
	char name[0x40];
	u8 link_key[16];
} ATTRIBUTE_PACKED conf_pad_guest_device;

typedef struct _conf_pad_guests {
	u8 num_guests;
	conf_pad_guest_device guests[CONF_PAD_MAX_ACTIVE];
	conf_pad_guest_device unknown[2];
} ATTRIBUTE_PACKED conf_pad_guests;
#endif

#endif
