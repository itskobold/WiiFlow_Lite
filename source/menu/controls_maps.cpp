#include <string.h>
#include <strings.h>
#include "controls_maps.hpp"

namespace ctl {

#define ONE(x)    {{ x, NONE }, false}
#define OR(x, y)  {{ x, y }, false}
#define AND(x, y) {{ x, y }, true}
#define NO        {{ NONE, NONE }, false}

static const struct { const char *key; const wchar_t *name; } btns[BTN_COUNT] = {
	{ "none", L"None" },
	{ "W_A", L"A" }, { "W_B", L"B" }, { "W_1", L"1" }, { "W_2", L"2" },
	{ "W_PLUS", L"Plus" }, { "W_MINUS", L"Minus" }, { "W_HOME", L"Home" },
	{ "W_UP", L"D-pad Up" }, { "W_DOWN", L"D-pad Down" }, { "W_LEFT", L"D-pad Left" }, { "W_RIGHT", L"D-pad Right" },
	{ "N_C", L"C" }, { "N_Z", L"Z" },
	{ "C_A", L"a" }, { "C_B", L"b" }, { "C_X", L"x" }, { "C_Y", L"y" },
	{ "C_L", L"L" }, { "C_R", L"R" }, { "C_ZL", L"ZL" }, { "C_ZR", L"ZR" },
	{ "C_PLUS", L"Plus" }, { "C_MINUS", L"Minus" }, { "C_HOME", L"Home" },
	{ "C_UP", L"D-pad Up" }, { "C_DOWN", L"D-pad Down" }, { "C_LEFT", L"D-pad Left" }, { "C_RIGHT", L"D-pad Right" },
	{ "C_RS_UP", L"R-stick Up" }, { "C_RS_DOWN", L"R-stick Down" }, { "C_RS_LEFT", L"R-stick Left" }, { "C_RS_RIGHT", L"R-stick Right" },
	{ "G_A", L"A" }, { "G_B", L"B" }, { "G_X", L"X" }, { "G_Y", L"Y" },
	{ "G_Z", L"Z" }, { "G_L", L"L" }, { "G_R", L"R" }, { "G_START", L"Start" },
	{ "G_UP", L"D-pad Up" }, { "G_DOWN", L"D-pad Down" }, { "G_LEFT", L"D-pad Left" }, { "G_RIGHT", L"D-pad Right" },
	{ "G_C_UP", L"C-stick Up" }, { "G_C_DOWN", L"C-stick Down" }, { "G_C_LEFT", L"C-stick Left" }, { "G_C_RIGHT", L"C-stick Right" },
	{ "D_CROSS", L"Cross" }, { "D_CIRCLE", L"Circle" }, { "D_SQUARE", L"Square" }, { "D_TRIANGLE", L"Triangle" },
	{ "D_L1", L"L1" }, { "D_R1", L"R1" }, { "D_L2", L"L2" }, { "D_R2", L"R2" }, { "D_L3", L"L3" }, { "D_R3", L"R3" },
	{ "D_OPTIONS", L"Options" }, { "D_SHARE", L"Share" }, { "D_PS", L"PS" },
	{ "D_UP", L"D-pad Up" }, { "D_DOWN", L"D-pad Down" }, { "D_LEFT", L"D-pad Left" }, { "D_RIGHT", L"D-pad Right" },
	{ "D_RS_UP", L"R-stick Up" }, { "D_RS_DOWN", L"R-stick Down" }, { "D_RS_LEFT", L"R-stick Left" }, { "D_RS_RIGHT", L"R-stick Right" },
	{ "D_TOUCHPAD", L"Touchpad" },
};

#define WII_DPAD  { "up", L"D-pad Up", ONE(W_UP) }, { "down", L"D-pad Down", ONE(W_DOWN) }, \
	{ "left", L"D-pad Left", ONE(W_LEFT) }, { "right", L"D-pad Right", ONE(W_RIGHT) }
#define CC_DPAD   { "up", L"D-pad Up", ONE(C_UP) }, { "down", L"D-pad Down", ONE(C_DOWN) }, \
	{ "left", L"D-pad Left", ONE(C_LEFT) }, { "right", L"D-pad Right", ONE(C_RIGHT) }
#define GC_DPAD   { "up", L"D-pad Up", ONE(G_UP) }, { "down", L"D-pad Down", ONE(G_DOWN) }, \
	{ "left", L"D-pad Left", ONE(G_LEFT) }, { "right", L"D-pad Right", ONE(G_RIGHT) }
#define DS4_DPAD  { "up", L"D-pad Up", ONE(D_UP) }, { "down", L"D-pad Down", ONE(D_DOWN) }, \
	{ "left", L"D-pad Left", ONE(D_LEFT) }, { "right", L"D-pad Right", ONE(D_RIGHT) }
#define NO_DPAD   { "up", L"D-pad Up", NO }, { "down", L"D-pad Down", NO }, \
	{ "left", L"D-pad Left", NO }, { "right", L"D-pad Right", NO }

#define SCHEMES(name, ds, sw, nc, cc, gc, n) \
	static const Scheme name[] = { \
		{ "ds4", L"DualShock 4", K_DS4, ds, n, false }, \
		{ "sideways", L"Wii Remote (sideways)", K_SIDEWAYS, sw, n, false }, \
		{ "nunchuk", L"Wii Remote + Nunchuk", K_NUNCHUK, nc, n, false }, \
		{ "classic", L"Classic Controller", K_CLASSIC, cc, n, false }, \
		{ "gamecube", L"GameCube Controller", K_GAMECUBE, gc, n, false }, \
	}

/* The DS4 in the emulators and the Virtual Console alike: the console's OK button is on Cross. A pad
   with two buttons has the other on Square, to its left, as on the pad (and as the N64's A and B). */

/* NES (fceugx) */
static const Input nesDs4[] = {
	{ "b", L"B", ONE(D_SQUARE) }, { "a", L"A", ONE(D_CROSS) }, { "turbo_b", L"Turbo B", ONE(D_TRIANGLE) }, { "turbo_a", L"Turbo A", ONE(D_CIRCLE) },
	{ "select", L"Select", ONE(D_SHARE) }, { "start", L"Start", ONE(D_OPTIONS) }, DS4_DPAD, { "coin", L"Coin / Disk", ONE(D_L1) },
};
static const Input nesSideways[] = {
	{ "b", L"B", ONE(W_1) }, { "a", L"A", ONE(W_2) }, { "turbo_b", L"Turbo B", NO }, { "turbo_a", L"Turbo A", NO },
	{ "select", L"Select", ONE(W_MINUS) }, { "start", L"Start", ONE(W_PLUS) }, WII_DPAD, { "coin", L"Coin / Disk", ONE(W_A) },
};
static const Input nesNunchuk[] = {
	{ "b", L"B", ONE(W_B) }, { "a", L"A", ONE(W_A) }, { "turbo_b", L"Turbo B", ONE(N_Z) }, { "turbo_a", L"Turbo A", ONE(N_C) },
	{ "select", L"Select", ONE(W_MINUS) }, { "start", L"Start", ONE(W_PLUS) }, WII_DPAD, { "coin", L"Coin / Disk", ONE(W_1) },
};
static const Input nesClassic[] = {
	{ "b", L"B", ONE(C_B) }, { "a", L"A", ONE(C_A) }, { "turbo_b", L"Turbo B", ONE(C_Y) }, { "turbo_a", L"Turbo A", ONE(C_X) },
	{ "select", L"Select", ONE(C_MINUS) }, { "start", L"Start", ONE(C_PLUS) }, CC_DPAD, { "coin", L"Coin / Disk", ONE(C_L) },
};
static const Input nesGameCube[] = {
	{ "b", L"B", ONE(G_B) }, { "a", L"A", ONE(G_A) }, { "turbo_b", L"Turbo B", ONE(G_Y) }, { "turbo_a", L"Turbo A", ONE(G_X) },
	{ "select", L"Select", ONE(G_Z) }, { "start", L"Start", ONE(G_START) }, GC_DPAD, { "coin", L"Coin / Disk", ONE(G_L) },
};
SCHEMES(nesSchemes, nesDs4, nesSideways, nesNunchuk, nesClassic, nesGameCube, 11);

/* Game Boy, Color and Advance (vbagx): L and R last, for the Advance only */
static const Input gbDs4[] = {
	{ "b", L"B", ONE(D_SQUARE) }, { "a", L"A", ONE(D_CROSS) }, { "select", L"Select", ONE(D_SHARE) }, { "start", L"Start", ONE(D_OPTIONS) },
	DS4_DPAD, { "l", L"L", ONE(D_L1) }, { "r", L"R", ONE(D_R1) },
};
static const Input gbSideways[] = {
	{ "b", L"B", ONE(W_1) }, { "a", L"A", ONE(W_2) }, { "select", L"Select", ONE(W_MINUS) }, { "start", L"Start", ONE(W_PLUS) },
	WII_DPAD, { "l", L"L", ONE(W_B) }, { "r", L"R", ONE(W_A) },
};
static const Input gbNunchuk[] = {
	{ "b", L"B", ONE(W_B) }, { "a", L"A", ONE(W_A) }, { "select", L"Select", ONE(W_MINUS) }, { "start", L"Start", ONE(W_PLUS) },
	WII_DPAD, { "l", L"L", ONE(N_Z) }, { "r", L"R", ONE(N_C) },
};
static const Input gbClassic[] = {
	{ "b", L"B", ONE(C_B) }, { "a", L"A", ONE(C_A) }, { "select", L"Select", ONE(C_MINUS) }, { "start", L"Start", ONE(C_PLUS) },
	CC_DPAD, { "l", L"L", ONE(C_L) }, { "r", L"R", ONE(C_R) },
};
static const Input gbGameCube[] = {
	{ "b", L"B", ONE(G_B) }, { "a", L"A", ONE(G_A) }, { "select", L"Select", ONE(G_Z) }, { "start", L"Start", ONE(G_START) },
	GC_DPAD, { "l", L"L", ONE(G_L) }, { "r", L"R", ONE(G_R) },
};
SCHEMES(gbSchemes, gbDs4, gbSideways, gbNunchuk, gbClassic, gbGameCube, 8);
SCHEMES(gbaSchemes, gbDs4, gbSideways, gbNunchuk, gbClassic, gbGameCube, 10);

/* SNES (snes9xgx), Genesis (Genesis Plus GX), PlayStation (WiiSXRX), N64 (not64): no sideways scheme */
#define SCHEMES4(name, ds, own, nc, cc, gc, n) \
	static const Scheme name[] = { \
		{ "ds4", L"DualShock 4", K_DS4, ds, n, !own }, \
		{ "nunchuk", L"Wii Remote + Nunchuk", K_NUNCHUK, nc, n, false }, \
		{ "classic", L"Classic Controller", K_CLASSIC, cc, n, false }, \
		{ "gamecube", L"GameCube Controller", K_GAMECUBE, gc, n, false }, \
	}

/* A is OK: A and B are the other way round from the pad's shape */
static const Input snesDs4[] = {
	{ "a", L"A", ONE(D_CROSS) }, { "b", L"B", ONE(D_CIRCLE) }, { "x", L"X", ONE(D_TRIANGLE) }, { "y", L"Y", ONE(D_SQUARE) },
	{ "l", L"L", ONE(D_L1) }, { "r", L"R", ONE(D_R1) }, { "start", L"Start", ONE(D_OPTIONS) }, { "select", L"Select", ONE(D_SHARE) }, DS4_DPAD,
};
static const Input snesNunchuk[] = {
	{ "a", L"A", ONE(N_Z) }, { "b", L"B", ONE(W_A) }, { "x", L"X", ONE(N_C) }, { "y", L"Y", ONE(W_B) },
	{ "l", L"L", ONE(W_1) }, { "r", L"R", ONE(W_2) }, { "start", L"Start", ONE(W_PLUS) }, { "select", L"Select", ONE(W_MINUS) }, WII_DPAD,
};
static const Input snesClassic[] = {
	{ "a", L"A", ONE(C_A) }, { "b", L"B", ONE(C_B) }, { "x", L"X", ONE(C_X) }, { "y", L"Y", ONE(C_Y) },
	{ "l", L"L", ONE(C_L) }, { "r", L"R", ONE(C_R) }, { "start", L"Start", ONE(C_PLUS) }, { "select", L"Select", ONE(C_MINUS) }, CC_DPAD,
};
static const Input snesGameCube[] = {
	{ "a", L"A", ONE(G_X) }, { "b", L"B", ONE(G_A) }, { "x", L"X", ONE(G_Y) }, { "y", L"Y", ONE(G_B) },
	{ "l", L"L", ONE(G_L) }, { "r", L"R", ONE(G_R) }, { "start", L"Start", ONE(G_START) }, { "select", L"Select", ONE(G_Z) }, GC_DPAD,
};
SCHEMES4(snesSchemes, snesDs4, true, snesNunchuk, snesClassic, snesGameCube, 12);

/* C is OK in most games with menus, B cancels */
static const Input mdDs4[] = {
	{ "a", L"A", ONE(D_SQUARE) }, { "b", L"B", ONE(D_CIRCLE) }, { "c", L"C", ONE(D_CROSS) }, { "x", L"X", ONE(D_L1) }, { "y", L"Y", ONE(D_TRIANGLE) },
	{ "z", L"Z", ONE(D_R1) }, { "start", L"Start", ONE(D_OPTIONS) }, { "mode", L"Mode", ONE(D_SHARE) }, DS4_DPAD,
};
static const Input mdNunchuk[] = {
	{ "a", L"A", ONE(N_Z) }, { "b", L"B", ONE(W_B) }, { "c", L"C", ONE(W_A) }, { "x", L"X", ONE(N_C) }, { "y", L"Y", ONE(W_1) },
	{ "z", L"Z", ONE(W_2) }, { "start", L"Start", ONE(W_PLUS) }, { "mode", L"Mode", ONE(W_MINUS) }, WII_DPAD,
};
static const Input mdClassic[] = {
	{ "a", L"A", ONE(C_Y) }, { "b", L"B", ONE(C_B) }, { "c", L"C", ONE(C_A) }, { "x", L"X", ONE(C_L) }, { "y", L"Y", ONE(C_X) },
	{ "z", L"Z", ONE(C_R) }, { "start", L"Start", ONE(C_PLUS) }, { "mode", L"Mode", ONE(C_MINUS) }, CC_DPAD,
};
static const Input mdGameCube[] = {
	{ "a", L"A", ONE(G_B) }, { "b", L"B", ONE(G_A) }, { "c", L"C", ONE(G_X) }, { "x", L"X", ONE(G_L) }, { "y", L"Y", ONE(G_Y) },
	{ "z", L"Z", ONE(G_R) }, { "start", L"Start", ONE(G_START) }, { "mode", L"Mode", ONE(G_Z) }, GC_DPAD,
};
SCHEMES4(mdSchemes, mdDs4, true, mdNunchuk, mdClassic, mdGameCube, 12);

/* the Nunchuk scheme has the face buttons on the Remote's d-pad, so the PlayStation's d-pad has none */
static const Input psxNunchuk[] = {
	{ "cross", L"Cross", ONE(W_DOWN) }, { "circle", L"Circle", ONE(W_RIGHT) }, { "square", L"Square", ONE(W_LEFT) },
	{ "triangle", L"Triangle", ONE(W_UP) }, { "l1", L"L1", ONE(N_Z) }, { "r1", L"R1", ONE(W_A) }, { "l2", L"L2", ONE(N_C) },
	{ "r2", L"R2", ONE(W_B) }, { "start", L"Start", ONE(W_PLUS) }, { "select", L"Select", ONE(W_MINUS) }, NO_DPAD,
};
static const Input psxClassic[] = {
	{ "cross", L"Cross", ONE(C_B) }, { "circle", L"Circle", ONE(C_A) }, { "square", L"Square", ONE(C_Y) },
	{ "triangle", L"Triangle", ONE(C_X) }, { "l1", L"L1", ONE(C_L) }, { "r1", L"R1", ONE(C_R) }, { "l2", L"L2", ONE(C_ZL) },
	{ "r2", L"R2", ONE(C_ZR) }, { "start", L"Start", ONE(C_PLUS) }, { "select", L"Select", ONE(C_MINUS) }, CC_DPAD,
};
static const Input psxGameCube[] = {
	{ "cross", L"Cross", ONE(G_A) }, { "circle", L"Circle", ONE(G_X) }, { "square", L"Square", ONE(G_B) },
	{ "triangle", L"Triangle", ONE(G_Y) }, { "l1", L"L1", ONE(G_L) }, { "r1", L"R1", ONE(G_R) }, { "l2", L"L2", AND(G_Z, G_L) },
	{ "r2", L"R2", AND(G_Z, G_R) }, { "start", L"Start", ONE(G_START) }, { "select", L"Select", ONE(G_Z) }, GC_DPAD,
};
SCHEMES4(psxSchemes, psxClassic, false, psxNunchuk, psxClassic, psxGameCube, 14);

static const Input n64Nunchuk[] = {
	{ "a", L"A", ONE(W_A) }, { "b", L"B", ONE(W_B) }, { "z", L"Z", ONE(N_Z) }, { "l", L"L", ONE(W_1) }, { "r", L"R", ONE(N_C) },
	{ "start", L"Start", ONE(W_PLUS) }, { "c_up", L"C-Up", ONE(W_UP) }, { "c_down", L"C-Down", ONE(W_DOWN) },
	{ "c_left", L"C-Left", ONE(W_LEFT) }, { "c_right", L"C-Right", ONE(W_RIGHT) }, NO_DPAD,
};
static const Input n64Classic[] = {
	{ "a", L"A", ONE(C_B) }, { "b", L"B", ONE(C_Y) }, { "z", L"Z", ONE(C_ZL) }, { "l", L"L", ONE(C_L) }, { "r", L"R", OR(C_R, C_ZR) },
	{ "start", L"Start", ONE(C_PLUS) }, { "c_up", L"C-Up", ONE(C_RS_UP) }, { "c_down", L"C-Down", ONE(C_RS_DOWN) },
	{ "c_left", L"C-Left", ONE(C_RS_LEFT) }, { "c_right", L"C-Right", ONE(C_RS_RIGHT) }, CC_DPAD,
};
static const Input n64GameCube[] = {
	{ "a", L"A", ONE(G_A) }, { "b", L"B", ONE(G_B) }, { "z", L"Z", ONE(G_L) }, { "l", L"L", ONE(G_Z) }, { "r", L"R", ONE(G_R) },
	{ "start", L"Start", ONE(G_START) }, { "c_up", L"C-Up", ONE(G_C_UP) }, { "c_down", L"C-Down", ONE(G_C_DOWN) },
	{ "c_left", L"C-Left", ONE(G_C_LEFT) }, { "c_right", L"C-Right", ONE(G_C_RIGHT) }, GC_DPAD,
};
SCHEMES4(n64Schemes, n64Classic, false, n64Nunchuk, n64Classic, n64GameCube, 14);

int emulatorSchemes(int emu, bool gba, const Scheme **out)
{
	const Scheme *s = NULL;
	int n = 4;
	switch(emu)
	{
		case EMU_FCEU: s = nesSchemes; n = 5; break;
		case EMU_VBA: s = gba ? gbaSchemes : gbSchemes; n = 5; break;
		case EMU_SNES9X: s = snesSchemes; break;
		case EMU_GENPLUS: s = mdSchemes; break;
		case EMU_WIISX: s = psxSchemes; break;
		case EMU_NOT64: s = n64Schemes; break;
		default: return 0;
	}
	for(int i = 0; i < n; ++i)
		out[i] = &s[i];
	return n;
}

/* GameCube games in Nintendont, which reads these over Bluetooth. The sticks are the pad's (the right
   one the C-stick) on the DS4 and the Classic Controller. "Half press" held, L and R go halfway only,
   as on the pad before the click: a Classic Controller's own triggers are analog and don't need it.
   The DS4's face buttons are by the pad's shape, as in the PlayStation's GameCube page. */
#define GCN_CC(a, b, x, y, z, l, r, st, half, dpad) { \
	{ "a", L"A", ONE(a) }, { "b", L"B", ONE(b) }, { "x", L"X", ONE(x) }, { "y", L"Y", ONE(y) }, { "z", L"Z", ONE(z) }, \
	{ "l", L"L", ONE(l) }, { "r", L"R", ONE(r) }, { "start", L"Start", ONE(st) }, dpad, { "half", L"Half press", ONE(half) }, \
}
static const Input gcnDs4[] = GCN_CC(D_CROSS, D_SQUARE, D_CIRCLE, D_TRIANGLE, D_R1, D_L2, D_R2, D_OPTIONS, D_L1, DS4_DPAD);
static const Input gcnClassic[] = GCN_CC(C_A, C_B, C_X, C_Y, C_ZR, C_L, C_R, C_PLUS, C_ZL, CC_DPAD);
/* the Remote's d-pad is the C-stick, as the N64's C buttons are, so the pad's d-pad has none */
static const Input gcnNunchuk[] = {
	{ "a", L"A", ONE(W_A) }, { "b", L"B", ONE(W_B) }, { "x", L"X", ONE(W_1) }, { "y", L"Y", ONE(W_2) }, { "z", L"Z", ONE(W_MINUS) },
	{ "l", L"L", ONE(N_Z) }, { "r", L"R", ONE(N_C) }, { "start", L"Start", ONE(W_PLUS) },
	{ "c_up", L"C-stick Up", ONE(W_UP) }, { "c_down", L"C-stick Down", ONE(W_DOWN) },
	{ "c_left", L"C-stick Left", ONE(W_LEFT) }, { "c_right", L"C-stick Right", ONE(W_RIGHT) }, NO_DPAD,
};
static const Scheme gcnSchemes[] = {
	{ "ds4", L"DualShock 4", K_DS4, gcnDs4, 13, false },
	{ "nunchuk", L"Wii Remote + Nunchuk", K_NUNCHUK, gcnNunchuk, 16, false },
	{ "classic", L"Classic Controller", K_CLASSIC, gcnClassic, 13, false },
};

int gameCubeSchemes(const Scheme **out)
{
	const int n = sizeof(gcnSchemes) / sizeof(gcnSchemes[0]);
	for(int i = 0; i < n; ++i)
		out[i] = &gcnSchemes[i];
	return n;
}

/* Wii games: the DS4 as each controller the game reads, with fakemote's maps */
static const Input ds4Upright[] = {
	{ "a", L"A", ONE(D_CROSS) }, { "b", L"B", ONE(D_CIRCLE) }, { "1", L"1", ONE(D_TRIANGLE) }, { "2", L"2", ONE(D_SQUARE) },
	{ "plus", L"Plus", ONE(D_OPTIONS) }, { "minus", L"Minus", ONE(D_SHARE) }, { "home", L"Home", ONE(D_PS) }, DS4_DPAD,
};
static const Input ds4Nunchuk[] = {
	{ "a", L"A", ONE(D_CROSS) }, { "b", L"B", ONE(D_CIRCLE) }, { "1", L"1", ONE(D_TRIANGLE) }, { "2", L"2", ONE(D_SQUARE) },
	{ "plus", L"Plus", ONE(D_OPTIONS) }, { "minus", L"Minus", ONE(D_SHARE) }, { "home", L"Home", ONE(D_PS) }, DS4_DPAD,
	{ "c", L"C", ONE(D_L1) }, { "z", L"Z", ONE(D_R1) },
};
/* the d-pad as the Remote is held: fakemote turns the DS4's d-pad a quarter */
static const Input ds4Sideways[] = {
	{ "1", L"1", ONE(D_SQUARE) }, { "2", L"2", ONE(D_CROSS) }, { "a", L"A", ONE(D_CIRCLE) }, { "b", L"B", ONE(D_TRIANGLE) },
	{ "plus", L"Plus", ONE(D_OPTIONS) }, { "minus", L"Minus", ONE(D_SHARE) }, { "home", L"Home", ONE(D_PS) }, DS4_DPAD,
};
static const Input ds4Classic[] = {
	{ "a", L"a", ONE(D_CIRCLE) }, { "b", L"b", ONE(D_CROSS) }, { "x", L"x", ONE(D_TRIANGLE) }, { "y", L"y", ONE(D_SQUARE) },
	{ "l", L"L", ONE(D_L1) }, { "r", L"R", ONE(D_R1) }, { "zl", L"ZL", ONE(D_L2) }, { "zr", L"ZR", ONE(D_R2) },
	{ "plus", L"Plus", ONE(D_OPTIONS) }, { "minus", L"Minus", ONE(D_SHARE) }, { "home", L"Home", ONE(D_PS) }, DS4_DPAD,
};
/* Other VC titles read a Classic Controller too, with the OK button on a: Cross, as in the emulators.
   NES, Master System and TurboGrafx (a = A, 2 or I; b = B, 1 or II): the other on Square */
#define DS4_VC(face_b, face_x, face_y) \
	{ "a", L"a", ONE(D_CROSS) }, { "b", L"b", ONE(face_b) }, { "x", L"x", ONE(face_x) }, { "y", L"y", ONE(face_y) }, \
	{ "l", L"L", ONE(D_L1) }, { "r", L"R", ONE(D_R1) }, { "zl", L"ZL", ONE(D_L2) }, { "zr", L"ZR", ONE(D_R2) }, \
	{ "plus", L"Plus", ONE(D_OPTIONS) }, { "minus", L"Minus", ONE(D_SHARE) }, { "home", L"Home", ONE(D_PS) }, DS4_DPAD
static const Input ds4VcTwo[] = { DS4_VC(D_SQUARE, D_CIRCLE, D_TRIANGLE) };
/* SNES (a = A, b = B) and Mega Drive (a = C, b = B, y = A), and the Wii games (a = OK, b = back) */
static const Input ds4VcSwap[] = { DS4_VC(D_CIRCLE, D_TRIANGLE, D_SQUARE) };
/* an N64 VC title: the Classic Controller buttons it reads, by their N64 names (a = A, b = B, ZL = Z, + = Start) */
static const Input ds4N64[] = {
	{ "a", L"A", ONE(D_CROSS) }, { "b", L"B", ONE(D_SQUARE) }, { "zl", L"Z", ONE(D_L2) }, { "l", L"L", ONE(D_L1) },
	{ "r", L"R", OR(D_R1, D_R2) }, { "plus", L"Start", ONE(D_OPTIONS) }, { "home", L"Home", ONE(D_PS) }, DS4_DPAD,
};

static const Scheme wiiSchemeList[] = {
	{ "ds4_upright", L"DS4 as Wii Remote", K_DS4, ds4Upright, 11, false },
	{ "ds4_nunchuk", L"DS4 as Wii Remote + Nunchuk", K_DS4, ds4Nunchuk, 13, false },
	{ "ds4_sideways", L"DS4 as sideways Wii Remote", K_DS4, ds4Sideways, 11, false },
	{ "ds4_classic", L"DS4 as Classic Controller", K_DS4, ds4Classic, 15, false },
	{ "ds4_n64", L"DS4 as N64 Controller", K_DS4, ds4N64, 11, false },
	{ "ds4_classic", L"DS4 as Classic Controller", K_DS4, ds4VcTwo, 15, false },
	{ "ds4_classic", L"DS4 as Classic Controller", K_DS4, ds4VcSwap, 15, false },
};
enum { WU = 1, WN = 2, WS = 4, WC = 8, W64 = 16, WV2 = 32, WVS = 64 };

/* How a Virtual Console title's Classic Controller is laid out, by its ID's first letter */
static uint8_t vcClassic(char platform)
{
	switch(platform)
	{
		case 'N': return W64;
		case 'F': case 'L': case 'P': case 'Q': return WV2;// NES, Master System, TurboGrafx, its CDs
		case 'J': case 'M': return WVS;// SNES, Mega Drive
		default: return WC;// the C64: fakemote's own
	}
}

/* How each game is played (the plan's Wii & channel games sheet), by the first 3 characters of
   its ID. Games not listed get every scheme but the N64's. WC is the Classic Controller with OK on
   Cross (gameClassicMap) for these, and fakemote's own for games not listed, which get no launch hint. */
static const struct { char code[4]; uint8_t schemes; } wiiGames[] = {
	{ "RUU", WU | WN },		// Animal Crossing: City Folk
	{ "RCC", WU | WN },		// Cooking Mama: Cook Off
	{ "SF8", WS | WN },		// Donkey Kong Country Returns
	{ "RFB", WU | WN },		// Endless Ocean
	{ "RFE", WS | WN | WC },	// Fire Emblem: Radiant Dawn
	{ "RK5", WS },			// Kirby's Epic Yarn
	{ "SUK", WS },			// Kirby's Return to Dream Land
	{ "RMC", WS | WN | WC },	// Mario Kart Wii
	{ "RM8", WU | WS | WN },	// Mario Party 8
	{ "SSQ", WU | WS },		// Mario Party 9
	{ "RM3", WN },			// Metroid Prime 3
	{ "R3O", WU | WS },		// Metroid: Other M
	{ "SMN", WS | WN },		// New Super Mario Bros. Wii
	{ "RPB", WU | WS | WN },	// Pokemon Battle Revolution
	{ "RB4", WN | WC },		// Resident Evil 4
	{ "SOM", WU },			// Rhythm Heaven Fever
	{ "R5W", WN },			// Silent Hill: Shattered Memories
	{ "SNC", WN | WC },		// Sonic Colors
	{ "RMG", WN },			// Super Mario Galaxy
	{ "SB4", WN },			// Super Mario Galaxy 2
	{ "R8P", WU | WS },		// Super Paper Mario
	{ "RSB", WS | WN | WC },	// Super Smash Bros. Brawl
	{ "RZD", WN },			// Twilight Princess
	{ "ROD", WU | WS | WN },	// WarioWare: Smooth Moves
	{ "RFP", WU },			// Wii Fit Plus (the Balance Board's game: the Remote for its menus)
	{ "R64", WU | WS | WN },	// Wii Music
	{ "RHA", WU | WS | WN },	// Wii Play
	{ "RSP", WU | WN },		// Wii Sports
	{ "SX4", WN | WC },		// Xenoblade Chronicles
	{ "WRU", WS },			// BIT.TRIP RUNNER
	{ "WM8", WS },			// Bomberman Blast
	{ "WD9", WS | WN | WC },	// Castlevania: The Adventure ReBirth
	{ "WCV", WS | WC },		// Cave Story
	{ "WKT", WS | WC },		// Contra ReBirth
	{ "WFL", WS },			// Fluidity
	{ "WGD", WS | WN | WC },	// Gradius ReBirth
	{ "WR9", WS | WC },		// Mega Man 9
	{ "WRX", WS | WC },		// Mega Man 10
	{ "WBM", WU | WN },		// My Pokemon Ranch
	{ "WGS", WU },			// Phoenix Wright: Ace Attorney
	{ "WPS", WS | WC },		// Pokemon Rumble
	{ "WHP", WU | WN },		// Sexy Poker
	{ "WSN", WS },			// Sonic the Hedgehog 4: Episode I
	{ "WUN", WU },			// UNO
	{ "WGO", WU },			// World of Goo
};

int wiiSchemes(const char *id, bool vc, const Scheme **out)
{
	uint8_t mask = WU | WN | WS | WC;
	if(vc)
	{
		mask = vcClassic(id[0]);
		if(mask != W64)// N64: the Classic Controller only; the rest: sideways too
			mask |= WS;
	}
	else if(id[0] == 'H')// the system's channels: pointer and buttons
		mask = WU;
	else
	{
		for(unsigned i = 0; i < sizeof(wiiGames) / sizeof(wiiGames[0]); ++i)
			if(strncmp(id, wiiGames[i].code, 3) == 0)
			{
				mask = wiiGames[i].schemes;
				if(mask & WC)
					mask = (mask & ~WC) | WVS;
				break;
			}
	}
	int n = 0;
	for(unsigned i = 0; i < sizeof(wiiSchemeList) / sizeof(wiiSchemeList[0]); ++i)
		if(mask & (1 << i))
			out[n++] = &wiiSchemeList[i];
	return n;
}

/* fakemote's DS4 -> Classic Controller map (input_device.c), the other way round */
uint8_t ds4FromClassic(uint8_t b)
{
	static const uint8_t pairs[][2] = {
		{ C_A, D_CIRCLE }, { C_B, D_CROSS }, { C_X, D_TRIANGLE }, { C_Y, D_SQUARE },
		{ C_L, D_L1 }, { C_R, D_R1 }, { C_ZL, D_L2 }, { C_ZR, D_R2 },
		{ C_PLUS, D_OPTIONS }, { C_MINUS, D_SHARE }, { C_HOME, D_PS },
		{ C_UP, D_UP }, { C_DOWN, D_DOWN }, { C_LEFT, D_LEFT }, { C_RIGHT, D_RIGHT },
		{ C_RS_UP, D_RS_UP }, { C_RS_DOWN, D_RS_DOWN }, { C_RS_LEFT, D_RS_LEFT }, { C_RS_RIGHT, D_RS_RIGHT },
	};
	for(unsigned i = 0; i < sizeof(pairs) / sizeof(pairs[0]); ++i)
		if(pairs[i][0] == b)
			return pairs[i][1];
	return NONE;
}

/* fakemote's numbers for the DS4's buttons (embedded-game-controller's egc_gamepad_button_e), -1
   for none (the right stick's directions) */
static int ds4Egc(uint8_t b)
{
	static const struct { uint8_t btn; uint8_t egc; } egc[] = {
		{ D_CROSS, 0 /* SOUTH */ }, { D_CIRCLE, 1 /* EAST */ }, { D_SQUARE, 2 /* WEST */ }, { D_TRIANGLE, 3 /* NORTH */ },
		{ D_SHARE, 4 /* BACK */ }, { D_PS, 5 /* GUIDE */ }, { D_OPTIONS, 6 /* START */ },
		{ D_L3, 7 /* LEFT_STICK */ }, { D_R3, 8 /* RIGHT_STICK */ }, { D_L1, 9 /* LEFT_SHOULDER */ }, { D_R1, 10 /* RIGHT_SHOULDER */ },
		{ D_UP, 11 }, { D_DOWN, 12 }, { D_LEFT, 13 }, { D_RIGHT, 14 },
		{ D_R2, 16 /* RIGHT_PADDLE1 */ }, { D_L2, 17 /* LEFT_PADDLE1 */ }, { D_TOUCHPAD, 20 /* TOUCHPAD */ },
	};
	for(unsigned i = 0; i < sizeof(egc) / sizeof(egc[0]); ++i)
		if(egc[i].btn == b)
			return egc[i].egc;
	return -1;
}

/* A Classic Controller button as fakemote reports it (CLASSIC_CTRL_BUTTON_*), 0 for the right stick */
static uint16_t classicBits(uint8_t b)
{
	static const uint16_t bits[] = {// C_A .. C_RIGHT
		0x0010, 0x0040, 0x0008, 0x0020, 0x2000, 0x0200, 0x0080, 0x0004,// a b x y L R ZL ZR
		0x0400, 0x1000, 0x0800,// Plus Minus Home
		0x0001, 0x4000, 0x0002, 0x8000,// up down left right
	};
	return (b >= C_A && b <= C_RIGHT) ? bits[b - C_A] : 0;
}

/* A Wii Remote or Nunchuk button as Nintendont has it (WM_BUTTON_*, NUN_BUTTON_*) */
static uint16_t wiimoteBits(uint8_t b)
{
	static const uint16_t bits[] = {// W_A .. W_RIGHT, N_C, N_Z
		0x0008, 0x0004, 0x0002, 0x0001,// A B 1 2
		0x1000, 0x0010, 0x0080,// Plus Minus Home
		0x0800, 0x0400, 0x0100, 0x0200,// up down left right
		0x0040, 0x0020,
	};
	return (b >= W_A && b <= N_Z) ? bits[b - W_A] : 0;
}

void nintendontMap(const Scheme &s, const Assign *vals, uint16_t out[NIN_MAP_INPUTS])
{
	/* in the order of ninpadinput (Nintendont's CommonConfig.h) */
	static const char names[][8] = { "a", "b", "x", "y", "z", "l", "r", "start", "up", "down", "left", "right",
		"c_up", "c_down", "c_left", "c_right", "half" };
	memset(out, 0, NIN_MAP_INPUTS * sizeof(uint16_t));
	for(int i = 0; i < s.count; ++i)
	{
		if(vals[i].combo && vals[i].b[1] != NONE)
			continue;
		for(unsigned k = 0; k < sizeof(names) / sizeof(names[0]); ++k)
			if(strcmp(s.inputs[i].key, names[k]) == 0)
				for(int j = 0; j < 2; ++j)
					out[k] |= s.kind == K_NUNCHUK ? wiimoteBits(vals[i].b[j]) : classicBits(vals[i].b[j]);
	}
}

int ds4ClassicMap(const Assign *ds4, const Assign *classic, int count, uint8_t out[3 * DS4_MAP_MAX])
{
	enum { EGC_COUNT = 32, EGC_TOUCHPAD = 20 };
	uint16_t press[EGC_COUNT] = { 0 };
	bool used[EGC_COUNT] = { false };
	for(int i = 0; i < count; ++i)
	{
		const Assign &c = classic[i];
		uint16_t bits = classicBits(c.b[0]);
		if(c.combo)
			bits |= classicBits(c.b[1]);
		else if(bits == 0)// either of two, the first on the stick
			bits = classicBits(c.b[1]);
		if(ds4[i].combo && ds4[i].b[1] != NONE)
			continue;
		for(int k = 0; k < 2; ++k)
		{
			int e = ds4Egc(ds4[i].b[k]);
			if(e >= 0)
			{
				press[e] |= bits;
				used[e] = true;
			}
		}
	}
	/* the touchpad's click is a (OK) unless it has an input of its own, as fakemote has it,
	   whichever button a is on */
	if(!used[EGC_TOUCHPAD])
		press[EGC_TOUCHPAD] = classicBits(C_A);
	int n = 0;
	for(int e = 0; e < EGC_COUNT && n < DS4_MAP_MAX; ++e)
		if(press[e])
		{
			out[3 * n] = (uint8_t)e;
			out[3 * n + 1] = (uint8_t)(press[e] >> 8);
			out[3 * n + 2] = (uint8_t)press[e];
			++n;
		}
	return n;
}

/* ds4: one of the DS4_VC layouts */
static int layoutClassicMap(const Input *ds4, uint8_t out[3 * DS4_MAP_MAX])
{
	Assign pad[15], classic[15];
	for(int i = 0; i < 15; ++i)
	{
		pad[i] = ds4[i].def;
		/* ds4Classic: the same inputs in the same order, on fakemote's own buttons */
		classic[i].b[0] = classic[i].b[1] = NONE;
		classic[i].combo = false;
		for(uint8_t c = C_A; c <= C_RIGHT; ++c)
			if(ds4FromClassic(c) == ds4Classic[i].def.b[0])
				classic[i].b[0] = c;
	}
	return ds4ClassicMap(pad, classic, 15, out);
}

int vcClassicMap(char platform, uint8_t out[3 * DS4_MAP_MAX])
{
	const uint8_t layout = vcClassic(platform);
	if(layout != WV2 && layout != WVS)
		return 0;
	return layoutClassicMap(layout == WV2 ? ds4VcTwo : ds4VcSwap, out);
}

int gameClassicMap(uint8_t out[3 * DS4_MAP_MAX])
{
	return layoutClassicMap(ds4VcSwap, out);
}

int wiiClassicMap(const Scheme &s, const Assign *vals, uint8_t out[3 * DS4_MAP_MAX])
{
	/* the pages' inputs are named after the Classic Controller's buttons */
	static const struct { char key[6]; uint8_t b; } names[] = {
		{ "a", C_A }, { "b", C_B }, { "x", C_X }, { "y", C_Y }, { "l", C_L }, { "r", C_R }, { "zl", C_ZL }, { "zr", C_ZR },
		{ "plus", C_PLUS }, { "minus", C_MINUS }, { "home", C_HOME },
		{ "up", C_UP }, { "down", C_DOWN }, { "left", C_LEFT }, { "right", C_RIGHT },
	};
	Assign classic[MAX_INPUTS];
	for(int i = 0; i < s.count; ++i)
	{
		classic[i].b[0] = classic[i].b[1] = NONE;
		classic[i].combo = false;
		for(unsigned k = 0; k < sizeof(names) / sizeof(names[0]); ++k)
			if(strcmp(s.inputs[i].key, names[k].key) == 0)
				classic[i].b[0] = names[k].b;
	}
	int n = ds4ClassicMap(vals, classic, s.count, out);
	/* the N64 page has no Minus: it stays on Share, as in fakemote's layout, unless Share is used */
	const int share = ds4Egc(D_SHARE);
	bool free = strcmp(s.key, "ds4_n64") == 0 && n < DS4_MAP_MAX;
	for(int i = 0; i < n; ++i)
		free = free && out[3 * i] != share;
	if(free)
	{
		out[3 * n] = share;
		out[3 * n + 1] = (uint8_t)(classicBits(C_MINUS) >> 8);
		out[3 * n + 2] = (uint8_t)classicBits(C_MINUS);
		++n;
	}
	return n;
}

const Scheme *wiiMapScheme(int which)
{
	return &wiiSchemeList[which == WII_MAP_NUNCHUK ? 1 : which == WII_MAP_SIDEWAYS ? 2 : 0];
}

void wiiButtonMap(int which, const Assign *vals, uint8_t out[WII_MAP_BUTTONS])
{
	/* 1 + the bit of WIIMOTE_BUTTON_* (fakemote's wiimote.h) */
	static const struct { char key[6]; uint8_t press, side; } names[] = {
		{ "2", 1, 1 }, { "1", 2, 2 }, { "b", 3, 3 }, { "a", 4, 4 }, { "minus", 5, 5 }, { "home", 8, 8 }, { "plus", 13, 13 },
		{ "z", 6, 6 }, { "c", 7, 7 },
		/* sideways, the page's d-pad is as the Remote is held: its own is a quarter round */
		{ "left", 9, 12 }, { "right", 10, 11 }, { "down", 11, 9 }, { "up", 12, 10 },
	};
	const Scheme &s = *wiiMapScheme(which);
	memset(out, 0, WII_MAP_BUTTONS);
	for(int i = 0; i < s.count; ++i)
	{
		if(vals[i].combo && vals[i].b[1] != NONE)
			continue;
		uint8_t press = 0;
		for(unsigned k = 0; k < sizeof(names) / sizeof(names[0]); ++k)
			if(strcmp(s.inputs[i].key, names[k].key) == 0)
				press = which == WII_MAP_SIDEWAYS ? names[k].side : names[k].press;
		for(int k = 0; k < 2; ++k)
		{
			int e = ds4Egc(vals[i].b[k]);
			if(e >= 0 && e < WII_MAP_BUTTONS)
				out[e] = press;
		}
	}
	/* the touchpad's click is A unless it has an input of its own, as fakemote has it */
	if(out[20] == 0)
		out[20] = 4;
}

Assign defaultAssign(const Scheme &s, int input)
{
	Assign a = s.inputs[input].def;
	if(s.fromClassic)
	{
		a.b[0] = ds4FromClassic(a.b[0]);
		a.b[1] = ds4FromClassic(a.b[1]);
	}
	return a;
}

const char *btnKey(uint8_t b)
{
	return b < BTN_COUNT ? btns[b].key : btns[NONE].key;
}

const wchar_t *btnName(uint8_t b)
{
	return b < BTN_COUNT ? btns[b].name : btns[NONE].name;
}

uint8_t btnFromKey(const std::string &key)
{
	for(int i = 0; i < BTN_COUNT; ++i)
		if(strcasecmp(key.c_str(), btns[i].key) == 0)
			return (uint8_t)i;
	return NONE;
}

std::string assignToString(const Assign &a)
{
	if(a.b[0] == NONE)
		return btnKey(NONE);
	std::string s = btnKey(a.b[0]);
	if(a.b[1] != NONE)
	{
		s += a.combo ? "+" : "/";
		s += btnKey(a.b[1]);
	}
	return s;
}

bool assignFromString(const std::string &s, Assign &a)
{
	a.b[0] = a.b[1] = NONE;
	a.combo = false;
	if(s.empty())
		return false;
	if(strcasecmp(s.c_str(), btnKey(NONE)) == 0)
		return true;
	size_t sep = s.find_first_of("+/");
	a.b[0] = btnFromKey(s.substr(0, sep));
	if(a.b[0] == NONE)
		return false;
	if(sep != std::string::npos)
	{
		a.b[1] = btnFromKey(s.substr(sep + 1));
		a.combo = s[sep] == '+' && a.b[1] != NONE;
	}
	return true;
}

std::wstring assignText(const Assign &a)
{
	if(a.b[0] == NONE)
		return btnName(NONE);
	std::wstring s = btnName(a.b[0]);
	if(a.b[1] != NONE)
	{
		s += a.combo ? L" + " : L" / ";
		s += btnName(a.b[1]);
	}
	return s;
}

void assignButton(Assign *vals, int count, int idx, uint8_t b)
{
	for(int i = 0; i < count; ++i)
	{
		if(i == idx)
			continue;
		Assign &v = vals[i];
		if(v.b[0] != b && v.b[1] != b)
			continue;
		if(v.combo)
			v.b[0] = v.b[1] = NONE;
		else if(v.b[0] == b)
			v.b[0] = v.b[1];
		v.b[1] = NONE;
		v.combo = false;
	}
	vals[idx].b[0] = b;
	vals[idx].b[1] = NONE;
	vals[idx].combo = false;
}

}
