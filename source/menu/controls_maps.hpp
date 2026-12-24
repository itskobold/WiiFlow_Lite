/* The per-game controller mappings' tables: for each title, its schemes (a page each in the
   controller menu, menu_config_controls.cpp), each scheme's inputs (the console's buttons, or the
   controller a Wii game reads), and the button of the physical controller each input is on by
   default. Plain data and string helpers, with no Wii libraries, so it can be tested on a computer.

   The defaults are the controller plan's (Controller mapping plan 2026-12-18.xlsx, the Map
   sheets), which the emulator forks and fakemote use:
   - emulators: their own maps for the sideways Wii Remote, Wii Remote + Nunchuk, Classic
     Controller and GameCube pad. The DS4 reaches them as a Classic Controller through fakemote.
     On it the console's OK button is always Cross: NES, Game Boy, SNES and Mega Drive have DS4
     defaults of their own, which WiiFlow hands to fakemote at every launch (ds4ClassicMap); the
     PlayStation's and N64's are the Classic map read through fakemote's DS4 -> Classic map
   - Virtual Console: the same DS4 layouts as the emulators (vcClassicMap, the N64's in fakemote)
   - Wii games: the DS4 as the controller the game reads (Wii Remote upright or sideways, with a
     Nunchuk), by fakemote's maps (input_device.c), as a Classic Controller with OK on Cross
     (gameClassicMap), and the N64 layout of N64 VC titles. A game's saved pages go to fakemote
     in its launch hint (wiiClassicMap, wiiButtonMap)

   Saved in settings/controls.ini: [<the game's key>] <scheme>.<input>=<button>, a whole scheme
   at a time once any of its inputs is changed. The game's key is its ID, or for a plugin game
   "<platform>/<ROM name>" (CMenu::_gameKeys), upper case, with [ and ] made ( and ).
   A button is its key below ("D_CROSS"); "A+B" is both together, "A/B" either, "none" no button. */
#ifndef CONTROLS_MAPS_HPP
#define CONTROLS_MAPS_HPP

#include <stdint.h>
#include <string>

namespace ctl {

/* The physical controllers' buttons: what an input can be put on */
enum Btn {
	NONE = 0,
	/* Wii Remote (sideways: the d-pad as the Remote is held), Nunchuk */
	W_A, W_B, W_1, W_2, W_PLUS, W_MINUS, W_HOME, W_UP, W_DOWN, W_LEFT, W_RIGHT, N_C, N_Z,
	/* Classic Controller */
	C_A, C_B, C_X, C_Y, C_L, C_R, C_ZL, C_ZR, C_PLUS, C_MINUS, C_HOME,
	C_UP, C_DOWN, C_LEFT, C_RIGHT, C_RS_UP, C_RS_DOWN, C_RS_LEFT, C_RS_RIGHT,
	/* GameCube controller */
	G_A, G_B, G_X, G_Y, G_Z, G_L, G_R, G_START,
	G_UP, G_DOWN, G_LEFT, G_RIGHT, G_C_UP, G_C_DOWN, G_C_LEFT, G_C_RIGHT,
	/* DualShock 4 */
	D_CROSS, D_CIRCLE, D_SQUARE, D_TRIANGLE, D_L1, D_R1, D_L2, D_R2, D_L3, D_R3,
	D_OPTIONS, D_SHARE, D_PS, D_UP, D_DOWN, D_LEFT, D_RIGHT,
	D_RS_UP, D_RS_DOWN, D_RS_LEFT, D_RS_RIGHT, D_TOUCHPAD,
	BTN_COUNT
};

/* Whose buttons a scheme's inputs are put on */
enum Kind {
	K_SIDEWAYS,// a Wii Remote held sideways
	K_NUNCHUK,// a Wii Remote with a Nunchuk
	K_CLASSIC,
	K_GAMECUBE,
	K_DS4,
};

/* An input's buttons: one, either of two, or two together */
struct Assign {
	uint8_t b[2];
	bool combo;
};

struct Input {
	const char *key;// in controls.ini
	const wchar_t *label;
	Assign def;
};

struct Scheme {
	const char *key;// in controls.ini
	const wchar_t *title;// the page's title
	uint8_t kind;
	const Input *inputs;
	uint8_t count;
	bool fromClassic;// the DS4 in an emulator: the defaults are a Classic scheme's (inputs), read through fakemote's map
};

enum { MAX_INPUTS = 16, MAX_SCHEMES = 5 };

/* The emulators, as fakemote_hint.hpp's FMEMU_ values */
enum { EMU_FCEU, EMU_SNES9X, EMU_VBA, EMU_GENPLUS, EMU_WIISX, EMU_NOT64 };

/* An emulator's schemes, the DS4 first. gba: vbagx running a Game Boy Advance game (L and R). */
int emulatorSchemes(int emu, bool gba, const Scheme **out);

/* A GameCube game's schemes, in Nintendont */
int gameCubeSchemes(const Scheme **out);

/* One of gameCubeSchemes' pages for Nintendont's config, as assigned: for each GameCube input the
   controller's buttons that press it (PadMap in its CommonConfig.h, NIN_CFG in gc/nin_cfg.h). The DS4's
   page isn't one of them: it goes to fakemote (ds4ClassicMap), as an emulator's does. */
enum { NIN_MAP_INPUTS = 18 };
void nintendontMap(const Scheme &s, const Assign *vals, uint16_t out[NIN_MAP_INPUTS]);

/* A Wii disc, WiiWare, VC or other channel's schemes, all the DS4's, by its game ID (any
   region) and whether it's a Virtual Console title */
int wiiSchemes(const char *id, bool vc, const Scheme **out);

Assign defaultAssign(const Scheme &s, int input);
/* The DS4 button fakemote puts a Classic Controller button on, when it shows a DS4 as one */
uint8_t ds4FromClassic(uint8_t b);
const char *btnKey(uint8_t b);
const wchar_t *btnName(uint8_t b);
uint8_t btnFromKey(const std::string &key);
std::string assignToString(const Assign &a);
bool assignFromString(const std::string &s, Assign &a);
std::wstring assignText(const Assign &a);// "None" for none

/* Puts input idx on b alone, and takes b off every other input (an input b was together with
   another loses both) */
void assignButton(Assign *vals, int count, int idx, uint8_t b);

/* An emulator or GameCube game's DS4 page, for fakemote's launch hint (version 2: fakemote's
   include/input_device.h): the DS4 reaches the emulator as a Classic Controller, so each DS4
   button presses the Classic buttons that the Classic page puts its input on. ds4 and classic: the
   two pages' buttons, input by input. Writes the entries (the DS4 button as fakemote numbers it,
   then the Classic buttons as a big-endian u16) and returns how many.
   Not passed on: a DS4 input on two buttons together (fakemote maps one button at a time), the
   DS4's right stick (fakemote passes it on as the Classic Controller's), and a Classic input on
   the right stick (it is the Classic Controller's stick). A Classic input on either of two
   buttons is pressed with the first. The touchpad, on no input, does what Circle does. */
enum { DS4_MAP_MAX = 24 };
int ds4ClassicMap(const Assign *ds4, const Assign *classic, int count, uint8_t out[3 * DS4_MAP_MAX]);

/* The same for a Virtual Console title, by its ID's first letter. 0: no map of WiiFlow's (the N64
   has a layout in fakemote, the C64 keeps fakemote's own) */
int vcClassicMap(char platform, uint8_t out[3 * DS4_MAP_MAX]);

/* The same for a Wii game or WiiWare title: a (OK) on Cross, b (back) on Circle */
int gameClassicMap(uint8_t out[3 * DS4_MAP_MAX]);

/* The same for one of wiiSchemes' Classic Controller pages (ds4_classic, ds4_n64), as assigned */
int wiiClassicMap(const Scheme &s, const Assign *vals, uint8_t out[3 * DS4_MAP_MAX]);

/* fakemote's launch hint version 3: the Wii Remote's own maps, one for each way the DS4 stands in
   for it, of WII_MAP_BUTTONS bytes, one for each DS4 button as fakemote numbers them: 0 nothing,
   1 + the bit of the Wii Remote's button, or 6 for Z and 7 for C */
enum { WII_MAP_UPRIGHT, WII_MAP_SIDEWAYS, WII_MAP_NUNCHUK, WII_MAPS, WII_MAP_BUTTONS = 21 };

/* wiiSchemes' page for one of these maps, whether or not the game has it: its inputs are the
   page's defaults, which are fakemote's own */
const Scheme *wiiMapScheme(int which);

/* One of these maps from the page's inputs, as assigned */
void wiiButtonMap(int which, const Assign *vals, uint8_t out[WII_MAP_BUTTONS]);

}

#endif
