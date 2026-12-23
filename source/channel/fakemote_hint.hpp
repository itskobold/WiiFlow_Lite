/* Launch hint for fakemote, the DS4 driver module in the cIOS and in IOS58.
 *
 * fakemote reads /shared2/sys/ds4wiibt.hnt from the real NAND once, when its IOS boots, and
 * uses it for one title: which Wii Remote extension a DS4 starts with, and whether it
 * is held upright, sideways or turned by what the game asks for. Without the file, or
 * for any other title, fakemote does what it always did. The layout is fakemote's
 * include/input_device.h.
 *
 * WiiFlow writes the hint before it reloads the IOS a title runs on, and deletes it
 * for everything else (homebrew, GameCube loaders, unlisted games, guitar games). */
#ifndef FAKEMOTE_HINT_HPP
#define FAKEMOTE_HINT_HPP

#include <gctypes.h>

enum {
	FMHINT_START_STOCK,
	FMHINT_START_WIIMOTE,
	FMHINT_START_NUNCHUK,
	FMHINT_START_CLASSIC,
	FMHINT_START_CLASSIC_N64,
};

enum {
	FMHINT_HOLD_AUTO,
	FMHINT_HOLD_UPRIGHT,
	FMHINT_HOLD_SIDEWAYS,
};

/* Writes the hint (if it isn't already there). ios: the IOS slot it is for, 0 for any.
   title: the full title ID, or only its lower half (the game ID) with the upper half 0, or 0 for any title on that IOS.
   classicMap: the game's own Classic Controller buttons for a controller shown as one (version 2
   of the hint), classicCount entries of 3 bytes (ctl::ds4ClassicMap), at most FMHINT_MAP_MAX.
   wiiMaps: its own Wii Remote buttons (version 3, which a fakemote before v59 refuses, so only
   given when the game has any saved), ctl::WII_MAPS maps, or NULL.
   ISFS must be up and NAND emulation off. True if the hint is on the NAND now. */
enum { FMHINT_MAP_MAX = 32 };
bool FakemoteHint_Set(u8 start, u8 hold, u8 ios, u64 title, const u8 *classicMap = 0, u8 classicCount = 0, const u8 *wiiMaps = 0);

/* A game's own mappings (its pages of the controller menu that have been saved), for the hint */
struct FakemoteMaps
{
	u8 classic[3 * FMHINT_MAP_MAX];// a Classic Controller's buttons, as FakemoteHint_Set takes them
	u8 classicCount;// 0: not saved, the title's default
	bool hasWii;// a Wii Remote page was saved: wii has all of them
	u8 wii[3 * 21];// ctl::WII_MAPS maps of ctl::WII_MAP_BUTTONS (ctl::wiiButtonMap)
};

/* fakemote (v60 and later) logs only if its log file is there: makes or deletes it. ISFS as for the hint */
void FakemoteHint_Log(bool enable);

/* Deletes the hint, if there is one */
void FakemoteHint_Clear(void);

/* The default for a Wii disc game, WiiWare title, VC title or channel, by its game ID
   (first 4 characters; any region), with the DS4's Cross on a Classic Controller's a and Circle
   on b: writes it and returns true, or deletes the hint
   and returns false for a title that keeps fakemote's own choice. maps: the game's saved
   mappings, which any title can have */
bool FakemoteHint_ForGame(const char *id, const FakemoteMaps &maps);

/* The same for any Virtual Console title: a Classic Controller, an N64 title's laid out as an
   N64 pad, the others' by classicMap (ctl::vcClassicMap) */
bool FakemoteHint_ForVC(const char *id, const u8 *classicMap, u8 classicCount, const FakemoteMaps &maps);

/* The emulators WiiFlow knows, by their plugin dol */
enum {
	FMEMU_NONE = -1,
	FMEMU_FCEU,// NES
	FMEMU_SNES9X,
	FMEMU_VBA,// Game Boy, Color and Advance
	FMEMU_GENPLUS,
	FMEMU_WIISX,// PlayStation
	FMEMU_NOT64,
};

/* Which emulator a plugin dol is ("apps/<emulator>/boot.dol" goes by its folder), or FMEMU_NONE */
int FakemoteHint_Emulator(const char *dolPath);

/* True if this plugin dol is one of the emulators that start with a Classic Controller */
bool FakemoteHint_IsEmulator(const char *dolPath);

#endif
