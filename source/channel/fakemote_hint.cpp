#include <ogc/isfs.h>
#include <string.h>
#include <strings.h>
#include "fakemote_hint.hpp"
#include "gecko/gecko.hpp"
#include "menu/controls_maps.hpp"

#define HINT_PATH "/shared2/sys/ds4wiibt.hnt"
#define LOG_PATH "/shared2/sys/ds4wiibt.log"
#define HINT_BASE_SIZE 16
#define HINT_WII_SIZE (ctl::WII_MAPS * ctl::WII_MAP_BUTTONS)
#define HINT_MAX_SIZE (HINT_BASE_SIZE + 1 + 3 * FMHINT_MAP_MAX + HINT_WII_SIZE)

static u8 hintBuf[(HINT_MAX_SIZE + 31) & ~31] ATTRIBUTE_ALIGN(32);
static u8 readBuf[(HINT_MAX_SIZE + 31) & ~31] ATTRIBUTE_ALIGN(32);

bool FakemoteHint_Set(u8 start, u8 hold, u8 ios, u64 title, const u8 *classicMap, u8 classicCount, const u8 *wiiMaps)
{
	if(classicCount > FMHINT_MAP_MAX)
		classicCount = FMHINT_MAP_MAX;
	s32 size = HINT_BASE_SIZE;
	memset(hintBuf, 0, sizeof(hintBuf));
	memcpy(hintBuf, "FMHT", 4);
	hintBuf[4] = 1;
	if(classicMap != NULL && classicCount > 0)
	{
		/* version 2: the game's own buttons after the 16 bytes */
		hintBuf[4] = 2;
		hintBuf[HINT_BASE_SIZE] = classicCount;
		memcpy(hintBuf + HINT_BASE_SIZE + 1, classicMap, 3 * classicCount);
		size = HINT_BASE_SIZE + 1 + 3 * classicCount;
	}
	if(wiiMaps != NULL)
	{
		/* version 3: the Wii Remote's too, after the list (empty if there is none) */
		hintBuf[4] = 3;
		if(size == HINT_BASE_SIZE)
			++size;
		memcpy(hintBuf + size, wiiMaps, HINT_WII_SIZE);
		size += HINT_WII_SIZE;
	}
	hintBuf[5] = start;
	hintBuf[6] = hold;
	hintBuf[7] = ios;
	for(int i = 0; i < 8; ++i)
		hintBuf[8 + i] = (u8)(title >> (56 - 8 * i));

	/* the same hint already there: leave the NAND alone */
	s32 fd = ISFS_Open(HINT_PATH, ISFS_OPEN_READ);
	if(fd >= 0)
	{
		s32 got = ISFS_Read(fd, readBuf, sizeof(readBuf));
		ISFS_Close(fd);
		if(got == size && memcmp(readBuf, hintBuf, size) == 0)
		{
			gprintf("fakemote hint: already %u/%u/IOS %u/%016llx/%u buttons%s\n", start, hold, ios, title, classicCount, wiiMaps != NULL ? ", Wii Remote maps" : "");
			return true;
		}
		ISFS_Delete(HINT_PATH);
	}
	s32 ret = ISFS_CreateFile(HINT_PATH, 0, 3, 3, 3);
	if(ret < 0)
	{
		gprintf("fakemote hint: create failed %d\n", ret);
		return false;
	}
	fd = ISFS_Open(HINT_PATH, ISFS_OPEN_WRITE);
	if(fd < 0)
	{
		gprintf("fakemote hint: open failed %d\n", fd);
		ISFS_Delete(HINT_PATH);
		return false;
	}
	ret = ISFS_Write(fd, hintBuf, size);
	ISFS_Close(fd);
	if(ret != size)
	{
		gprintf("fakemote hint: write failed %d\n", ret);
		ISFS_Delete(HINT_PATH);
		return false;
	}
	gprintf("fakemote hint: %u/%u/IOS %u/%016llx/%u buttons%s\n", start, hold, ios, title, classicCount, wiiMaps != NULL ? ", Wii Remote maps" : "");
	return true;
}

void FakemoteHint_Clear(void)
{
	s32 fd = ISFS_Open(HINT_PATH, ISFS_OPEN_READ);
	if(fd < 0)
		return;
	ISFS_Close(fd);
	s32 ret = ISFS_Delete(HINT_PATH);
	gprintf("fakemote hint: deleted (%d)\n", ret);
}

void FakemoteHint_Log(bool enable)
{
	s32 fd = ISFS_Open(LOG_PATH, ISFS_OPEN_READ);
	if(fd >= 0)
		ISFS_Close(fd);
	if(enable && fd < 0)
		ISFS_CreateFile(LOG_PATH, 0, 3, 3, 3);
	else if(!enable && fd >= 0)
		ISFS_Delete(LOG_PATH);
}

/* The DS4's default per title, from the controller plan (Wii & channel games sheet).
   Matched on the first 3 characters, so every region gets it. Titles not listed keep
   fakemote's own choice: guitar and MotionPlus games, the Homebrew Channel (whatever it
   starts runs under its title, and homebrew stays as it is) and Friivolution. */
struct GameHint {
	char code[4];
	u8 start, hold;
};

#define NUNCHUK  FMHINT_START_NUNCHUK, FMHINT_HOLD_UPRIGHT
#define CLASSIC  FMHINT_START_CLASSIC, FMHINT_HOLD_UPRIGHT
#define SIDEWAYS FMHINT_START_WIIMOTE, FMHINT_HOLD_SIDEWAYS
#define AUTO     FMHINT_START_WIIMOTE, FMHINT_HOLD_AUTO
#define UPRIGHT  FMHINT_START_WIIMOTE, FMHINT_HOLD_UPRIGHT
#define N64      FMHINT_START_CLASSIC_N64, FMHINT_HOLD_UPRIGHT

static const GameHint gameHints[] = {
	/* Nunchuk */
	{"RUU", NUNCHUK},	// Animal Crossing: City Folk
	{"RCC", NUNCHUK},	// Cooking Mama: Cook Off
	{"SF8", NUNCHUK},	// Donkey Kong Country Returns
	{"RFB", NUNCHUK},	// Endless Ocean
	{"RM3", NUNCHUK},	// Metroid Prime 3
	{"RB4", NUNCHUK},	// Resident Evil 4
	{"R5W", NUNCHUK},	// Silent Hill: Shattered Memories
	{"RMG", NUNCHUK},	// Super Mario Galaxy
	{"SB4", NUNCHUK},	// Super Mario Galaxy 2
	{"RZD", NUNCHUK},	// Twilight Princess
	{"RSP", NUNCHUK},	// Wii Sports
	{"WBM", NUNCHUK},	// My Pokemon Ranch
	{"WHP", NUNCHUK},	// Sexy Poker
	/* Classic Controller */
	{"RFE", CLASSIC},	// Fire Emblem: Radiant Dawn
	{"RMC", CLASSIC},	// Mario Kart Wii
	{"SNC", CLASSIC},	// Sonic Colors
	{"RSB", CLASSIC},	// Super Smash Bros. Brawl
	{"SX4", CLASSIC},	// Xenoblade Chronicles
	{"WD9", CLASSIC},	// Castlevania: The Adventure ReBirth
	{"WCV", CLASSIC},	// Cave Story
	{"WKT", CLASSIC},	// Contra ReBirth
	{"WGD", CLASSIC},	// Gradius ReBirth
	{"WR9", CLASSIC},	// Mega Man 9
	{"WRX", CLASSIC},	// Mega Man 10
	{"WPS", CLASSIC},	// Pokemon Rumble
	/* Wii Remote held sideways */
	{"RK5", SIDEWAYS},	// Kirby's Epic Yarn
	{"SUK", SIDEWAYS},	// Kirby's Return to Dream Land
	{"SMN", SIDEWAYS},	// New Super Mario Bros. Wii
	{"WRU", SIDEWAYS},	// BIT.TRIP RUNNER
	{"WM8", SIDEWAYS},	// Bomberman Blast
	{"WFL", SIDEWAYS},	// Fluidity
	{"WSN", SIDEWAYS},	// Sonic 4: Episode I
	/* Wii Remote, turned by whether the game wants the pointer */
	{"RM8", AUTO},		// Mario Party 8
	{"SSQ", AUTO},		// Mario Party 9
	{"R3O", AUTO},		// Metroid: Other M
	{"RPB", AUTO},		// Pokemon Battle Revolution
	{"R8P", AUTO},		// Super Paper Mario
	{"ROD", AUTO},		// WarioWare: Smooth Moves
	{"R64", AUTO},		// Wii Music
	{"RHA", AUTO},		// Wii Play
	/* Wii Remote, upright */
	{"SOM", UPRIGHT},	// Rhythm Heaven Fever
	{"WGS", UPRIGHT},	// Phoenix Wright: Ace Attorney
	{"WUN", UPRIGHT},	// UNO
	{"WGO", UPRIGHT},	// World of Goo
	{"RFP", UPRIGHT},	// Wii Fit Plus
	{"HAC", UPRIGHT},	// Mii Channel
	{"HAF", UPRIGHT},	// Forecast Channel
	{"HAG", UPRIGHT},	// News Channel
	{"HAJ", UPRIGHT},	// Everybody Votes Channel
	{"HAP", UPRIGHT},	// Check Mii Out Channel
	{"HAT", UPRIGHT},	// Nintendo Channel
	{"HAV", UPRIGHT},	// Today and Tomorrow Channel
	{"HAY", UPRIGHT},	// Photo Channel
	{"HCD", UPRIGHT},	// Photo Prints Channel
	{"HCH", UPRIGHT},	// Food Channel
	{"HCI", UPRIGHT},	// Wii Room
	{"HCJ", UPRIGHT},	// Wii Speak Channel
	{"HCM", UPRIGHT},	// Kirby TV Channel
	/* N64 Virtual Console: Classic Controller laid out like an N64 pad */
	{"NAA", N64},		// Super Mario 64
	{"NAB", N64},		// Mario Kart 64
	{"NAC", N64},		// Ocarina of Time
	{"NAD", N64},		// Star Fox 64
	{"NAE", N64},		// Paper Mario
	{"NAF", N64},		// F-Zero X
	{"NAH", N64},		// Yoshi's Story
	{"NAI", N64},		// Wave Race 64
	{"NAK", N64},		// Pokemon Snap
	{"NAL", N64},		// Super Smash Bros.
	{"NAM", N64},		// Kirby 64
	{"NAR", N64},		// Majora's Mask
	{"NAT", N64},		// Mario Tennis
	{"NAU", N64},		// Mario Golf
	{"NAZ", N64},		// Mario Party 2
};

bool FakemoteHint_ForGame(const char *id, const FakemoteMaps &maps)
{
	if(id == NULL || strlen(id) < 4)
	{
		FakemoteHint_Clear();
		return false;
	}
	const u8 *wii = maps.hasWii ? maps.wii : NULL;
	/* the lower half of the title ID is the game ID, for discs and channels alike */
	u32 low = (u8)id[0] << 24 | (u8)id[1] << 16 | (u8)id[2] << 8 | (u8)id[3];
	for(u32 i = 0; i < sizeof(gameHints) / sizeof(gameHints[0]); ++i)
	{
		if(strncmp(id, gameHints[i].code, 3) != 0)
			continue;
		if(maps.classicCount > 0)
			return FakemoteHint_Set(gameHints[i].start, gameHints[i].hold, 0, low, maps.classic, maps.classicCount, wii);
		/* an N64 title keeps fakemote's N64 layout. The rest get WiiFlow's Classic Controller
		   buttons, however they start: the DS4 can be switched to a Classic Controller in game */
		u8 map[3 * ctl::DS4_MAP_MAX];
		int count = gameHints[i].start == FMHINT_START_CLASSIC_N64 ? 0 : ctl::gameClassicMap(map);
		return FakemoteHint_Set(gameHints[i].start, gameHints[i].hold, 0, low, map, count, wii);
	}
	/* not listed: it starts as fakemote chooses, with the buttons it has saved */
	if(maps.classicCount > 0 || wii != NULL)
		return FakemoteHint_Set(FMHINT_START_STOCK, FMHINT_HOLD_UPRIGHT, 0, low, maps.classic, maps.classicCount, wii);
	FakemoteHint_Clear();
	return false;
}

bool FakemoteHint_ForVC(const char *id, const u8 *classicMap, u8 classicCount, const FakemoteMaps &maps)
{
	if(id == NULL || strlen(id) < 4)
	{
		FakemoteHint_Clear();
		return false;
	}
	u32 low = (u8)id[0] << 24 | (u8)id[1] << 16 | (u8)id[2] << 8 | (u8)id[3];
	if(maps.classicCount > 0)
	{
		classicMap = maps.classic;
		classicCount = maps.classicCount;
	}
	return FakemoteHint_Set(id[0] == 'N' ? FMHINT_START_CLASSIC_N64 : FMHINT_START_CLASSIC, FMHINT_HOLD_UPRIGHT, 0, low, classicMap, classicCount, maps.hasWii ? maps.wii : NULL);
}

int FakemoteHint_Emulator(const char *dolPath)
{
	/* in the order of the FMEMU_ values */
	static const char *const names[] = { "fceu", "snes9x", "vbagx", "genplus", "wiisx", "not64" };
	if(dolPath == NULL)
		return FMEMU_NONE;
	const char *name = strrchr(dolPath, '/');
	/* apps/<emulator>/boot.dol: the folder names it */
	if(name && strcasecmp(name + 1, "boot.dol") == 0)
	{
		const char *dir = name;
		while(dir > dolPath && dir[-1] != '/' && dir[-1] != ':')
			--dir;
		name = dir;
	}
	else
		name = name ? name + 1 : dolPath;
	for(u32 i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
		if(strncasecmp(name, names[i], strlen(names[i])) == 0)
			return (int)i;
	return FMEMU_NONE;
}

bool FakemoteHint_IsEmulator(const char *dolPath)
{
	return FakemoteHint_Emulator(dolPath) != FMEMU_NONE;
}
