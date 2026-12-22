
#include <ogc/lwp_threads.h>
#include <ogc/pad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fs.h"
#include "mload.h"
#include "sys.h"
#include "channel/channel_launcher.h"
#include "loader/nk.h"
#include "gecko/gecko.hpp"
#include "memory/mem2.hpp"
#include "memory/memory.h"
#include "sicksaxis-wrapper/sicksaxis-wrapper.h"
#include "wiiuse/wpad.h"
#include "wupc/wupc.h"

/* Variables */
bool reset = false;
bool shutdown = false;
volatile u8 ExitOption = 0;
const char *NeekPath = NULL;
char wii_games_dir[64];
char gc_games_dir[64];

void __Wpad_PowerCallback()
{
	shutdown = 1;
}

/* The console's red SYNC button (in an interrupt): a press looks for controllers whose own SYNC button
   was pressed, for about 30 seconds. Held down, the Wii Menu forgets every paired controller; here
   that does nothing, so no one unpairs them all by accident */
static vu32 syncPress = 0;

static void __Wpad_SyncCallback(u32 held)
{
	syncPress = held ? SYNC_HELD : (WPAD_StartPairing() == 0 ? SYNC_SEARCHING : SYNC_BUSY);
}

/* what the SYNC button did since the last call (SYNC_NONE: it wasn't pressed) */
int Sys_SyncPressed(void)
{
	u32 level;
	_CPU_ISR_Disable(level);
	int press = syncPress;
	syncPress = SYNC_NONE;
	_CPU_ISR_Restore(level);
	return press;
}

void Open_Inputs(void)
{
	/* Initialize controllers - wiiu drc is inited only once in main.cpp */
	Sys_ResetWiimoteIR();
	PAD_Init();
	WUPC_Init();
	WPAD_Init();
	DS3_Init();
	
	/* Set wiimote power button callback */
	WPAD_SetPowerButtonCallback(__Wpad_PowerCallback);
	WPAD_SetHostSyncButtonCallback(__Wpad_SyncCallback);
	WPAD_SetDataFormat(WPAD_CHAN_ALL, WPAD_FMT_BTNS_ACC_IR);
	WPAD_SetIdleTimeout(60 * 2); // idle after 2 minutes
}

/* source/lwbt's (from libogc), which isn't in the public headers: the active Bluetooth links (only the
   fields used here; the rest of struct hci_link follows) and the HCI Disconnect command */
struct lwbt_bd_addr { u8 addr[6]; };
struct lwbt_hci_link { struct lwbt_hci_link *next; struct lwbt_bd_addr bdaddr; };
extern struct lwbt_hci_link *hci_active_links;
extern s8 hci_disconnect(struct lwbt_bd_addr *bdaddr, u8 reason);
#define HCI_REMOTE_USER_TERMINATED 0x13

static bool controllersOff = false;

/* Starting a game: turn the controllers off (see Close_Inputs) */
void Sys_SetControllersOff(bool off)
{
	controllersOff = off;
}

static bool linkActive(const struct lwbt_bd_addr *addr)
{
	u32 level;
	bool found = false;
	_CPU_ISR_Disable(level);
	for(struct lwbt_hci_link *link = hci_active_links; link != NULL && !found; link = link->next)
		found = memcmp(link->bdaddr.addr, addr->addr, 6) == 0;
	_CPU_ISR_Restore(level);
	return found;
}

/* WPAD_Disconnect only closes a Wii Remote's L2CAP channels: its Bluetooth link lives on until the
   next IOS reload drops it, and a Wii Remote that loses its link keeps paging the Wii, so the game
   started next takes it back on its own. Ending each link with an HCI Disconnect ("user terminated",
   as a Wii Remote's power off from the Wii does) turns the controller off instead, still registered:
   a button press connects it again, and the first to connect is player 1. fakemote turns a DS4 off
   the same way. One at a time: the Bluetooth controller takes one command at a time. */
static void Sys_TurnOffControllers(void)
{
	struct lwbt_bd_addr addrs[8];
	u32 count = 0, level;
	_CPU_ISR_Disable(level);
	for(struct lwbt_hci_link *link = hci_active_links; link != NULL && count < 8; link = link->next)
		addrs[count++] = link->bdaddr;
	_CPU_ISR_Restore(level);
	for(u32 i = 0; i < count; ++i)
	{
		_CPU_ISR_Disable(level);
		s8 ret = hci_disconnect(&addrs[i], HCI_REMOTE_USER_TERMINATED);
		_CPU_ISR_Restore(level);
		/* its Disconnection Complete takes it off the list (1 s at most) */
		u32 waited = 0;
		while(ret == 0 && waited < 100 && linkActive(&addrs[i]))
		{
			usleep(10000);
			waited++;
		}
		gprintf("Controller %02x:%02x:%02x:%02x:%02x:%02x turned off: %s (%u ms)\n", addrs[i].addr[5], addrs[i].addr[4],
			addrs[i].addr[3], addrs[i].addr[2], addrs[i].addr[1], addrs[i].addr[0],
			ret != 0 ? "HCI Disconnect failed" : (linkActive(&addrs[i]) ? "no reply" : "yes"), waited * 10);
	}
}

void Close_Inputs(void)
{
	/* once: a later Close_Inputs (after an IOS reload) has no links left to end */
	if(controllersOff && WPAD_GetStatus() == WPAD_STATE_ENABLED)
		Sys_TurnOffControllers();
	controllersOff = false;

	WUPC_Shutdown();

	/* Disconnect Wiimotes */
	for(u32 cnt = 0; cnt < 4; cnt++)
		WPAD_Disconnect(cnt);

	/* Shutdown Wiimote subsystem */
	WPAD_Shutdown();
	Sys_ResetWiimoteIR();
	
	DS3_Cleanup();
}

bool Sys_Exiting(void)
{
	if(!isWiiVC)
		DCFlushRange(&reset, 32);
	DCFlushRange(&shutdown, 32);
	return reset || shutdown;
}

/* the console's RESET button (and not POWER) was pressed: WiiFlow restarts */
bool Sys_ResetPressed(void)
{
	if(isWiiVC)
		return false;
	DCFlushRange(&reset, 32);
	DCFlushRange(&shutdown, 32);
	return reset && !shutdown;
}

int Sys_GetExitTo(void)
{
	return ExitOption;
}

void Sys_ExitTo(int option)
{
	ExitOption = option;
	//magic word to force wii menu in priiloader.
	if(ExitOption == EXIT_TO_MENU)
	{
		*Priiloader_CFG1 = 0x50756E65;// Pune
		*Priiloader_CFG2 = 0x50756E65;
	}
	else if(ExitOption == EXIT_TO_PRIILOADER)
	{
		*Priiloader_CFG1 = 0x4461636F;// Daco
		*Priiloader_CFG2 = 0x4461636F;
	}
	else // PRIILOADER_DEF
	{
		*Priiloader_CFG1 = 0xFFFFFFFF;
		*Priiloader_CFG2 = 0xFFFFFFFF;
	}
	DCFlushRange((void*)Priiloader_CFG1, 4);
	DCFlushRange((void*)Priiloader_CFG2, 4);
}

void Sys_Exit(void)
{
	/* Shutdown Inputs */
	Close_Inputs();
	
	/* shutdown console without wc24*/
	if(ExitOption == SHUTDOWN_STANDBY)
		SYS_ResetSystem(SYS_POWEROFF_STANDBY, 0, 0);
		
	/* shutdown console with wc24 (riiconnect24) */
	if(ExitOption == SHUTDOWN_IDLE)
		SYS_ResetSystem(SYS_POWEROFF_IDLE, 0, 0);
		
	if(!isWiiVC)
	{
		/* We wanna to boot something */
		WII_Initialize();
		/* if in neek2o mode Launch_nk will just return to neek2o system menu and not launch anything */
		if(ExitOption == EXIT_TO_WFNK2O)
			Launch_nk(0x1000157464C41LL, NeekPath, 0);// 57464C41 = WFLA : 44574641 = DWFA
		else if(ExitOption == EXIT_TO_SMNK2O)
			Launch_nk(0, NeekPath, 0);
		else if(ExitOption == EXIT_TO_BOOTMII)
			IOS_ReloadIOS(0xfe);// IOS254 Bootmii IOS
		else if(ExitOption == EXIT_TO_HBC)
		{
			WII_LaunchTitle(HBC_OHBC);
			WII_LaunchTitle(HBC_LULZ);
			WII_LaunchTitle(HBC_108);
			WII_LaunchTitle(HBC_JODI);
			WII_LaunchTitle(HBC_HAXX);
		}
		else if(ExitOption == EXIT_TO_WIIU)
			WII_LaunchTitle(WIIU_CHANNEL);
		/* else Return to System Menu */
		SYS_ResetSystem(SYS_RETURNTOMENU, 0, 0);
	}
	exit(0);
}

void __Sys_ResetCallback(u32 irq, void *ctx)
{
	(void)irq;// to remove unused parameter warning
	(void)ctx;
	reset = true;
}

void __Sys_PowerCallback(void)
{
	shutdown = true;
}

void Sys_Init(void)
{
	/* Set RESET/POWER button callback */
	if(!isWiiVC)
		SYS_SetResetCallback(__Sys_ResetCallback);
	SYS_SetPowerCallback(__Sys_PowerCallback);
}

bool AHBPROT_Patched(void)
{
	return (*HW_AHBPROT == 0xFFFFFFFF);
}

/* WiiU Check by crediar, thanks */
bool IsOnWiiU(void)
{
	return ((*HW_PROCESSOR >> 16 ) == 0xCAFE);
}

void Sys_SetNeekPath(const char *Path)
{
	NeekPath = Path;
}

bool hw_checked = false;
bool on_hw = false;
bool Sys_HW_Access(void)
{
	if(hw_checked == true)
		return on_hw;

	on_hw = AHBPROT_Patched();
	hw_checked = true;
	return on_hw;
}

/* KILL IT */
s32 __IOS_LoadStartupIOS() { return 0; }
