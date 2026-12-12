/*
 * DualShock 4 support over Bluetooth, for controllers paired to the Wii with
 * ds4pair (which lists them in /shared2/sys/ds4wiibt.dat on the NAND).
 *
 * Buttons are reported as Wii Classic Controller buttons (WPAD_CLASSIC_BUTTON_*),
 * so a DS4 works anywhere a Classic Controller or Wii U Pro Controller does:
 *   d-pad -> d-pad          circle -> a     cross -> b     triangle -> x   square -> y
 *   L1/R1 -> L/R            L2/R2  -> ZL/ZR
 *   OPTIONS -> +            SHARE  -> -     PS -> HOME
 * Sticks use the same scale as WUPC_lStickX() etc. (about -1024..1024, up = +).
 * The Nth listed controller is channel N (up to four).
 */
#ifndef _DS4_H_
#define _DS4_H_

#include <gctypes.h>
#include <stdbool.h>

#define DS4_MAX_PADS 4

#ifdef __cplusplus
extern "C" {
#endif

/* Call after WPAD_Init() / before WPAD_Shutdown(). */
void DS4_Init(void);
void DS4_Shutdown(void);

/* Call once per frame before reading buttons or sticks. */
void DS4_ScanPads(void);

u32 DS4_ButtonsDown(int chan);
u32 DS4_ButtonsHeld(int chan);
s16 DS4_lStickX(int chan);
s16 DS4_lStickY(int chan);
s16 DS4_rStickX(int chan);
s16 DS4_rStickY(int chan);
bool DS4_Connected(int chan);

#ifdef __cplusplus
}
#endif

#endif
