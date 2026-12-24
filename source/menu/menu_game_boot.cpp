
#include <fcntl.h>
#include <stdarg.h>
#include <ogc/machine/processor.h>
#include <ogc/lwp_watchdog.h>

#include "menu.hpp"
#include "banner/BannerWindow.hpp"
#include "types.h"
#include "booter/external_booter.hpp"
#include "channel/channel_launcher.h"
#include "channel/channels.h"
#include "channel/nand.hpp"
#include "channel/fakemote_hint.hpp"
#include "menu/controls_maps.hpp"
#include "channel/identify.h"
#include "devicemounter/DeviceHandler.hpp"
#include "devicemounter/sdhc.h"
#include "devicemounter/usbstorage.h"
#include "gc/gc.hpp"
#include "homebrew/homebrew.h"
#include "loader/alt_ios.h"
#include "loader/wdvd.h"
#include "loader/playlog.h"
#include "loader/wbfs.h"
#include "loader/wip.h"
#include "loader/frag.h"
#include "fatfile_frag.h"
#include "loader/fst.h"
#include "loader/cios.h"
#include "loader/nk.h"
#include "memory/memory.h"
#include "network/gcard.h"

static void setLanguage(int l)
{
	if (l > 0 && l <= 10)
		configbytes[0] = l - 1;
	else
		configbytes[0] = 0xCD;
}

static int GetLanguage(const char *lang)
{
	if (strncmp(lang, "JP", 2) == 0) return CONF_LANG_JAPANESE;
	else if (strncmp(lang, "EN", 2) == 0) return CONF_LANG_ENGLISH;
	else if (strncmp(lang, "DE", 2) == 0) return CONF_LANG_GERMAN;
	else if (strncmp(lang, "FR", 2) == 0) return CONF_LANG_FRENCH;
	else if (strncmp(lang, "ES", 2) == 0) return CONF_LANG_SPANISH;
	else if (strncmp(lang, "IT", 2) == 0) return CONF_LANG_ITALIAN;
	else if (strncmp(lang, "NL", 2) == 0) return CONF_LANG_DUTCH;
	else if (strncmp(lang, "ZHTW", 4) == 0) return CONF_LANG_TRAD_CHINESE;
	else if (strncmp(lang, "ZH", 2) == 0) return CONF_LANG_SIMP_CHINESE;
	else if (strncmp(lang, "KO", 2) == 0) return CONF_LANG_KOREAN;
	
	return CONF_LANG_ENGLISH; // Default to EN
}

/* The drive a game is on, from its path ("usb1:/wbfs/..."). With [WII] or [GAMECUBE] partition=8 the list
   holds the games of the SD and USB 1 together, and 8 itself is no drive (2026-12-17). */
static u8 _partitionOfPath(const char *path, u8 partition)
{
	if(partition != 8)
		return partition;
	for(u8 i = SD; i <= USB8; i++)
	{
		size_t n = strlen(DeviceName[i]);
		if(strncasecmp(path, DeviceName[i], n) == 0 && path[n] == ':')
			return i;
	}
	return SD;
}

static u8 GetRequestedGameIOS(dir_discHdr *hdr)
{
	u8 IOS = 0;

	DeviceHandle.OpenWBFS(currentPartition);
	wbfs_disc_t *disc = WBFS_OpenDisc((u8*)&hdr->id, hdr->path);
	if(disc != NULL)
	{
		void *titleTMD = NULL;
		u32 tmd_size = wbfs_extract_file(disc, (char*)"TMD", &titleTMD);
		if(titleTMD != NULL)
		{
			if(tmd_size > 0x18B)
				IOS = *((u8*)titleTMD + 0x18B);
			MEM2_free(titleTMD);
		}
		WBFS_CloseDisc(disc);
	}
	WBFS_Close();
	return IOS;
}

void CMenu::directlaunch(const char *GameID)// from boot arg for wii game only
{
	m_directLaunch = true;
	u8 chantypes = m_cfg.getUInt(CHANNEL_DOMAIN, "channels_type", CHANNELS_REAL);
	m_cfg.setUInt(CHANNEL_DOMAIN, "channels_type", CHANNELS_EMU);
	m_current_view = COVERFLOW_WII | COVERFLOW_GAMECUBE | COVERFLOW_CHANNEL;
	_loadList();
	m_cfg.setUInt(CHANNEL_DOMAIN, "channels_type", chantypes);
	
	for(u32 i = 0; i < m_gameList.size(); i++)
	{
		if(strncasecmp(GameID, m_gameList[i].id, 6) == 0)
		{
			_launch(&m_gameList[i]); // Launch will exit wiiflow
			break;
		}
	}
	
	_error(wfmt(_fmt("errgame1", L"Cannot find the game with ID: %s"), GameID));
}

/* is the title on the real NAND with its boot content (not a wad2bin/SD menu stub)? */
static bool _realNandTitleInstalled(u64 titleId)
{
	u32 size = 0;
	if(ES_GetStoredTMDSize(titleId, &size) < 0 || size < 0x208)
		return false;
	signed_blob *stmd = (signed_blob *)MEM2_memalign(32, (size + 31) & ~31);
	if(stmd == NULL)
		return false;
	bool installed = false;
	if(ES_GetStoredTMD(titleId, stmd, size) >= 0)
	{
		tmd *t = (tmd *)SIGNATURE_PAYLOAD(stmd);
		for(u32 i = 0; i < t->num_contents; ++i)
		{
			if(t->contents[i].index != t->boot_index)
				continue;
			char path[ISFS_MAXPATH] ATTRIBUTE_ALIGN(32);
			snprintf(path, sizeof(path), "/title/%08x/%08x/content/%08x.app", TITLE_UPPER(titleId), TITLE_LOWER(titleId), t->contents[i].cid);
			s32 fd = ISFS_Open(path, ISFS_OPEN_READ);
			if(fd >= 0)
			{
				installed = true;
				ISFS_Close(fd);
			}
			break;
		}
	}
	MEM2_free(stmd);
	return installed;
}

/* A channel started from the emu nand launched a title (Reset restarting it, or one channel opening
   another): the booter's hook (PatchChannelRelaunch) went back here by the System Menu. Start the title
   again from the emu nand, as the Wii would have, or from the real nand if only it has the title.
   Returns only when neither has it. */
void CMenu::relaunchTitle(u64 titleId)
{
	u32 hi = TITLE_UPPER(titleId), lo = TITLE_LOWER(titleId);
	char id[5] = {0};
	memcpy(id, &lo, 4);
	gprintf("Relaunching %08x-%08x (%s)\n", hi, lo, id);

	m_directLaunch = true;
	u32 view = m_current_view;
	m_current_view = COVERFLOW_CHANNEL;
	u8 chantypes = m_cfg.getUInt(CHANNEL_DOMAIN, "channels_type", CHANNELS_REAL);
	m_cfg.setUInt(CHANNEL_DOMAIN, "channels_type", CHANNELS_EMU);
	m_gameList.clear();
	_loadChannelList();// also points the nand handler at the emu nand
	m_cacheList.Clear();
	m_cfg.setUInt(CHANNEL_DOMAIN, "channels_type", chantypes);

	dir_discHdr hdr;
	bool found = false;
	for(u32 i = 0; i < m_gameList.size() && !found; ++i)
	{
		if(m_gameList[i].type == TYPE_EMUCHANNEL && m_gameList[i].settings[0] == hi && m_gameList[i].settings[1] == lo)
		{
			memcpy(&hdr, &m_gameList[i], sizeof(dir_discHdr));
			found = true;
		}
	}
	/* titles the channels list leaves out (hidden ones like WiiLink's Address Settings, VC listed with plugins) */
	int emuPart = found ? -1 : _FindEmuPart(EMU_NAND, false);
	if(emuPart >= 0)
	{
		const char *tmdPath = fmt("%s:%s/title/%08x/%08x/content/title.tmd", DeviceName[emuPart],
			_nandPath(EMU_NAND, m_cfg.getString(CHANNEL_DOMAIN, "current_emunand")).c_str(), hi, lo);
		if(fsop_FileExist(tmdPath))
		{
			memset(&hdr, 0, sizeof(dir_discHdr));
			memcpy(hdr.id, id, 4);
			hdr.settings[0] = hi;
			hdr.settings[1] = lo;
			hdr.type = TYPE_EMUCHANNEL;
			found = true;
		}
	}
	if(found)
	{
		m_relaunching = true;
		_launch(&hdr);// returns only if it couldn't start
		m_relaunching = false;
	}
	else if(_realNandTitleInstalled(titleId))
	{
		gprintf("Not on the emu nand: launching it from the real nand\n");
		m_gcfg1.save(true);
		m_gcfg2.save(true);
		m_cfg.save(true);
		cleanup();
		ShutdownBeforeExit();
		WII_Initialize();
		WII_LaunchTitle(titleId);
		Sys_Exit();
	}
	else
		gprintf("Not installed on either nand\n");

	m_gameList.clear();
	m_current_view = view;
	m_directLaunch = false;
}

void CMenu::_launchShutdown()
{
	CoverFlow.clear();
	if(!m_directLaunch)
		_showWaitMessage();
	exitHandler(PRIILOADER_DEF); //Making wiiflow ready to boot something
}

/* A Wii game's launch after "cIOS slot chosen", step by step, in /tmp/wftrace.txt through ISFS: once
   NAND emulation is on that's the emuNAND's tmp folder (sd:/nands/<name>/tmp), which outlasts a crash
   that loses the SD log (the SD is unmounted around enabling emulation). first: start the file anew. */
static void _launchTrace(bool first, const char *fmt, ...)
{
	if(!Log_Enabled())
		return;
	static char path[32] ATTRIBUTE_ALIGN(32) = "/tmp/wftrace.txt";
	static char line[160] ATTRIBUTE_ALIGN(32);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	gprintf("Trace: %s", line);
	if(first)
		ISFS_Delete(path);
	s32 fd = ISFS_Open(path, ISFS_OPEN_RW);
	if(fd < 0 && ISFS_CreateFile(path, 0, 3, 3, 3) >= 0)
		fd = ISFS_Open(path, ISFS_OPEN_RW);
	if(fd < 0)
		return;
	ISFS_Seek(fd, 0, SEEK_END);
	ISFS_Write(fd, line, strlen(line));
	ISFS_Close(fd);
}

/* Virtual SD card (d2x FAT module, sdemu.c): the image in a folder on the saves emuNAND's USB partition, as
   files sd.000, sd.001 ... (FAT32 holds under 4 GB per file), whose sectors the cIOS reads and writes in place
   of the SD slot for a game set to use it ([<game ID>] virtual_sd=yes, optional per-game virtual_sd_dir in
   gameconfig2, falling back to [WII] virtual_sd_dir, e.g. usb1:/VIRTUAL SD/_DLC).
   Builds the header and the image's runs of USB sectors for NandHandle.Set_SdImage. Returns the number of runs,
   or below 0: -1 no memory, -2 not 512 byte sectors, -3 no image or a bad file size, -4 fragments not read,
   -5 too many runs, -6 a bad card size. */
static u32 vsdHdr[3] ATTRIBUTE_ALIGN(32);// flags (1 = writable), card sectors, runs
static char vsdLog[160] ATTRIBUTE_ALIGN(32);
static int _prepareVirtualSd(const char *dir, bool writable)
{
	if(USBStorage2_GetSectorSize() != 512)
		return -2;
	int ret = -1;
	u32 partCount = 0;
	FragList *all = (FragList *)MEM2_lo_alloc(sizeof(FragList));
	FragList *one = (FragList *)MEM2_lo_alloc(sizeof(FragList));
	if(all == NULL || one == NULL)
		goto out;
	frag_init(all, MAX_FRAG);
	ret = 0;
	for(u32 i = 0; i < 100; i++)
	{
		char fname[256];
		struct stat st;
		snprintf(fname, sizeof(fname), "%s/sd.%03u", dir, i);
		if(stat(fname, &st) != 0)
			break;
		partCount++;
	}
	if(partCount > 0)
		m_vid.setWaitProgress(0.f);
	for(u32 i = 0; i < partCount && ret == 0; i++)
	{
		char fname[256];
		struct stat st;
		snprintf(fname, sizeof(fname), "%s/sd.%03u", dir, i);
		if(stat(fname, &st) != 0)
			break;
		/* whole 512 KB units, so every file ends on a cluster boundary */
		if(st.st_size <= 0 || (st.st_size & 0x7FFFF) != 0)
			ret = -3;
		else
		{
			frag_init(one, MAX_FRAG);
			if(_FAT_get_fragments(fname, &_frag_append, one) != 0 || one->size != (u32)(st.st_size >> 9))
				ret = -4;
			else if(frag_concat(all, one) != 0)
				ret = -5;
		}
		if(ret == 0)
			m_vid.setWaitProgress((float)(i + 1) / (float)partCount);
	}
	if(ret == 0)
	{
		if(all->num == 0)
			ret = -3;
		else if(all->num > 512)
			ret = -5;
		else if(all->size < 0x8000 || (all->size & 1023) != 0)// SDSC (<= 2 GB) or SDHC (> 2 GB), whole 512 KB units
			ret = -6;
	}
	if(ret == 0)
	{
		/* the runs as the FAT module takes them: offset, sector, count (a Fragment) */
		u32 len = all->num * sizeof(Fragment);
		Fragment *runs = (Fragment *)MEM2_alloc((len + 31) & ~31);
		if(runs == NULL)
			ret = -1;
		else
		{
			memcpy(runs, all->frag, len);
			DCFlushRange(runs, (len + 31) & ~31);
			vsdHdr[0] = writable ? 1 : 0;
			vsdHdr[1] = all->size;
			vsdHdr[2] = all->num;
			/* the log, by the FAT module's name for the mounted USB partition ("1:") */
			const char *rel = strchr(dir, ':');
			snprintf(vsdLog, sizeof(vsdLog), "1:%s/sdemu.log", rel != NULL ? rel + 1 : "/");
			NandHandle.Set_SdImage(vsdHdr, runs, len, Log_Enabled() ? vsdLog : NULL);
			ret = all->num;
		}
	}
out:
	if(ret < 0)
		m_vid.setWaitProgress(-1.f);
	if(all != NULL)
		MEM2_lo_free(all);
	if(one != NULL)
		MEM2_lo_free(one);
	return ret;
}

/* SYSCONF's BT.DINF: the count and data of the paired controllers, registered[10], and active[4], the
   address each player slot last had. Returns the data (a conf_pads), or NULL if it isn't there */
static u8 *_pairedControllers(u8 *conf)
{
	static const char name[] = "BT.DINF";
	const u32 nameLen = sizeof(name) - 1;
	if(memcmp(conf, "SCv0", 4) != 0 || memcmp(conf + 0x3FFC, "SCed", 4) != 0)
		return NULL;
	u16 count = *(u16 *)(conf + 4);
	for(u32 i = 0; i < count && 6 + i * 2 + 2 <= 0x4000; ++i)
	{
		u16 off = *(u16 *)(conf + 6 + i * 2);
		/* a big array: (type 1 << 5 | name length - 1), name, u16 size - 1, data */
		if(off + 1 + nameLen + 2 + 0x461 > 0x3FFC || conf[off] != ((1 << 5) | (nameLen - 1))
			|| memcmp(conf + off + 1, name, nameLen) != 0)
			continue;
		if(*(u16 *)(conf + off + 1 + nameLen) != 0x460)
			return NULL;
		return conf + off + 1 + nameLen + 2;
	}
	return NULL;
}

/* Games (the SDK, and libogc's WPAD too) give a controller that connects the slot holding its address,
   and only fall back to the first free slot, so player 2 came back as player 2 with player 1's slot
   empty. Emptying active[] makes the slots go in connection order; the game writes them again as
   controllers connect. Returns whether changed. */
static bool _clearPlayerSlots(u8 *conf, const void *)
{
	const u32 entry = sizeof(conf_pad_device);
	u8 *pads = _pairedControllers(conf);
	if(pads == NULL)
		return false;
	u8 *active = pads + 1 + CONF_PAD_MAX_REGISTERED * entry;
	bool used = false;
	for(u32 b = 0; b < CONF_PAD_MAX_ACTIVE * entry && !used; ++b)
		used = active[b] != 0;
	if(used)
		memset(active, 0, CONF_PAD_MAX_ACTIVE * entry);
	return used;
}

/* A newly synced controller (arg: a conf_pad_device) first in registered[], as the Wii Menu adds one:
   the oldest goes when there are ten already. Returns whether changed. */
static bool _addController(u8 *conf, const void *arg)
{
	const u32 entry = sizeof(conf_pad_device);
	const conf_pad_device *pad = (const conf_pad_device *)arg;
	u8 *pads = _pairedControllers(conf);
	if(pads == NULL || pads[0] > CONF_PAD_MAX_REGISTERED)
		return false;
	for(u32 i = 0; i < pads[0]; ++i)
	{
		if(memcmp(pads + 1 + i * entry, pad->bdaddr, sizeof(pad->bdaddr)) == 0)
			return false;
	}
	if(pads[0] < CONF_PAD_MAX_REGISTERED)
		pads[0]++;
	memmove(pads + 1 + entry, pads + 1, (pads[0] - 1) * entry);
	memcpy(pads + 1, pad, entry);
	return true;
}

/* Edits the real NAND's SYSCONF, and the channels and saves emuNANDs' (a game on one reads its own).
   edit returns whether it changed anything: only then is a file written. */
void CMenu::_editSysconfs(bool (*edit)(u8 *conf, const void *arg), const void *arg, const char *what)
{
	u8 *conf = (u8 *)memalign(32, 0x4000);
	u8 *check = (u8 *)memalign(32, 0x4000);
	if(conf == NULL || check == NULL)
	{
		free(conf);
		free(check);
		return;
	}
	if(!NandHandle.EmulationEnabled())
	{
		char path[32] ATTRIBUTE_ALIGN(32) = "/shared2/sys/SYSCONF";
		s32 fd = ISFS_Open(path, ISFS_OPEN_READ);
		s32 got = fd >= 0 ? ISFS_Read(fd, conf, 0x4000) : fd;
		if(fd >= 0)
			ISFS_Close(fd);
		if(got == 0x4000 && edit(conf, arg))
		{
			fd = ISFS_Open(path, ISFS_OPEN_WRITE);
			s32 put = fd >= 0 ? ISFS_Write(fd, conf, 0x4000) : fd;
			if(fd >= 0)
				ISFS_Close(fd);
			/* read back: a SYSCONF write that didn't land whole is put right at once */
			fd = ISFS_Open(path, ISFS_OPEN_READ);
			s32 back = fd >= 0 ? ISFS_Read(fd, check, 0x4000) : fd;
			if(fd >= 0)
				ISFS_Close(fd);
			bool ok = put == 0x4000 && back == 0x4000 && memcmp(conf, check, 0x4000) == 0;
			if(!ok && (fd = ISFS_Open(path, ISFS_OPEN_WRITE)) >= 0)
			{
				ISFS_Write(fd, conf, 0x4000);
				ISFS_Close(fd);
			}
			gprintf("%s on the NAND: %s (write %d, read back %d)\n", what, ok ? "yes" : "retried", put, back);
		}
		else
			gprintf("%s on the NAND: %s\n", what, got == 0x4000 ? "no change needed" : "SYSCONF not read");
	}
	string roots[2] = { _channelsNandRoot(), _savesNandRoot() };
	for(int n = 0; n < 2; ++n)
	{
		if(roots[n].empty() || (n == 1 && strcasecmp(roots[0].c_str(), roots[1].c_str()) == 0))
			continue;
		string emuPath = roots[n] + "/shared2/sys/SYSCONF";
		FILE *f = fopen(emuPath.c_str(), "rb");
		bool got = f != NULL && fread(conf, 1, 0x4000, f) == 0x4000;
		if(f != NULL)
			fclose(f);
		if(got && edit(conf, arg))
		{
			f = fopen(emuPath.c_str(), "r+b");
			bool ok = f != NULL && fwrite(conf, 1, 0x4000, f) == 0x4000;
			if(f != NULL)
				fclose(f);
			gprintf("%s on %s: %s\n", what, roots[n].c_str(), ok ? "yes" : "write failed");
		}
	}
	free(conf);
	free(check);
}

/* before a game starts with the controllers turned off */
void CMenu::_freePlayerSlots(void)
{
	_editSysconfs(_clearPlayerSlots, NULL, "Player slots freed");
}

/* A controller synced with the red SYNC buttons (Sys_SyncPressed) works at once, its key kept by the
   Bluetooth module. SYSCONF has to list it too: WiiFlow, the Wii Menu and games turn away one that isn't
   there. Done here and not as it pairs, which is in an interrupt */
void CMenu::_savePairings(void)
{
	int press = Sys_SyncPressed();
	if(press != SYNC_NONE)
		gprintf("SYNC button: %s\n", press == SYNC_SEARCHING ? "looking for controllers"
			: (press == SYNC_HELD ? "held, ignored" : "already looking, or not ready"));
	static const char *const news[] = { "calls", "connected", "gone", "gone before it was connected",
		"turned away, not paired", "turned away, no player slot free", "turned away, still connected" };
	WPADLinkEvent link;
	while(WPAD_GetLinkEvent(&link))
		gprintf("Controller %02x:%02x:%02x:%02x:%02x:%02x %s (player %d, %02x)\n", link.bdaddr[0], link.bdaddr[1],
			link.bdaddr[2], link.bdaddr[3], link.bdaddr[4], link.bdaddr[5], news[link.what], link.chan + 1, link.reason);
	/* with NAND emulation on, the NAND can't be reached: they wait */
	if(NandHandle.EmulationEnabled())
		return;
	conf_pad_device pad;
	while(WPAD_GetNewPairing(&pad))
	{
		gprintf("Controller %02x:%02x:%02x:%02x:%02x:%02x paired (%.63s)\n", pad.bdaddr[0], pad.bdaddr[1],
			pad.bdaddr[2], pad.bdaddr[3], pad.bdaddr[4], pad.bdaddr[5], pad.name);
		_editSysconfs(_addController, &pad, "Controller added");
	}
}

void CMenu::_launch(const dir_discHdr *hdr)
{
	gprintf("Launch: %.6s pressed\n", hdr->id);
	/* a game needs the USB drive (its saves): it may have been pulled out since WiiFlow started.
	   Homebrew apps don't; a channel's Reset restarting it (m_relaunching) doesn't ask again */
	if(hdr->type != TYPE_HOMEBREW && !m_relaunching && !_requireUsb(true))
		return;
	/* a Riivolution mod that can't start: say why while the menus are still there */
	if(_riivMod(hdr) != NULL && !_riivModReady(hdr, NULL))
		return;
	if(_gameApp(hdr) != NULL && !_gameAppReady(hdr, NULL))
		return;
	/* a game with a game app, or the app: its own save on the NAND (menu_saves.cpp) */
	if(!_prepareSave(hdr))
		return;
	/* the saves drive (USB) for what saves there, a channel's save from it (menu_saves.cpp) */
	if(!_prepareUsbSaves(hdr))
		return;

	/* the controllers are turned off as a game starts (not reconnected by it), so any can be
	   player 1; not for homebrew, nor when a channel's Reset restarts it (relaunchTitle), where
	   they reconnect as before. [GENERAL] controllers_off_on_launch=no keeps them connected */
	bool controllersOff = !m_relaunching && hdr->type != TYPE_HOMEBREW
		&& m_cfg.getBool("GENERAL", "controllers_off_on_launch", true);
	Sys_SetControllersOff(controllersOff);
	/* and the player slots go in the order they reconnect (_freePlayerSlots) */
	if(controllersOff && m_cfg.getBool("GENERAL", "player_slots_by_connection", true))
		_freePlayerSlots();

	dir_discHdr launchHdr;
	memcpy(&launchHdr, hdr, sizeof(dir_discHdr));
	m_gameList.clear();// we no longer need entire gamelist now that we got the header that we need.
	
	MusicPlayer.Stop();
	m_gcfg2.load(fmt("%s/" GAME_SETTINGS2_FILENAME, m_settingsDir.c_str()));

	/* change to current game's partition */
	switch(launchHdr.type)
	{
		case TYPE_CHANNEL:
		case TYPE_EMUCHANNEL:
			currentPartition = m_cfg.getInt(CHANNEL_DOMAIN, "partition", 1);
			break;
		case TYPE_HOMEBREW:
			currentPartition = m_cfg.getInt(HOMEBREW_DOMAIN, "partition", 1);
			break;
		case TYPE_GC_GAME:
			currentPartition = _partitionOfPath(launchHdr.path, m_cfg.getInt(GC_DOMAIN, "partition", 1));
			break;
		case TYPE_WII_GAME:
			currentPartition = _partitionOfPath(launchHdr.path, m_cfg.getInt(WII_DOMAIN, "partition", 1));
			break;
		default:
			int romsPartition = m_plugin.GetRomPartition(m_plugin.GetPluginPosition(launchHdr.settings[0]));
			if(romsPartition < 0)
				romsPartition = m_cfg.getInt(PLUGIN_DOMAIN, "partition", 0);
			currentPartition = romsPartition;
			break;
	}

	/* Get Banner Title for Playlog */
	/* (not for a Riivolution mod or game app: they start as homebrew, which deletes the play log again) */
	if((launchHdr.type == TYPE_WII_GAME && _riivMod(&launchHdr) == NULL && _gameApp(&launchHdr) == NULL) || launchHdr.type == TYPE_CHANNEL || launchHdr.type == TYPE_EMUCHANNEL)
	{
		NANDemuView = launchHdr.type == TYPE_EMUCHANNEL;
		CurrentBanner.ClearBanner();
		if(launchHdr.type == TYPE_CHANNEL || launchHdr.type == TYPE_EMUCHANNEL)
		{
			u64 chantitle = TITLE_ID(launchHdr.settings[0],launchHdr.settings[1]);
			ChannelHandle.GetBanner(chantitle);
		}
		else if(launchHdr.type == TYPE_WII_GAME)
			_extractBnr(&launchHdr);
		u8 banner_title[84];
		memset(banner_title, 0, 84);
		if(CurrentBanner.IsValid())
			CurrentBanner.GetName(banner_title, GetLanguage(m_loc.getString(m_curLanguage, "gametdb_code", "EN").c_str()));
		if(Playlog_Update(launchHdr.id, banner_title) < 0)
			Playlog_Delete();
		CurrentBanner.ClearBanner();
	}

	gprintf("Launching game %s\n", launchHdr.id);
	if(launchHdr.type == TYPE_EMUCHANNEL)
		gprintf("from emu nand\n");
	else if(launchHdr.type == TYPE_CHANNEL)
		gprintf("from real nand\n");

	/* Lets boot that shit */
	if(_riivMod(&launchHdr) != NULL)
		_launchRiivolutionMod(&launchHdr);
	else if(_gameApp(&launchHdr) != NULL)
		_launchGameApp(&launchHdr);
	else if(launchHdr.type == TYPE_WII_GAME)
		_launchWii(&launchHdr, false);
	else if(launchHdr.type == TYPE_GC_GAME)
		_launchGC(&launchHdr, false);
	else if(launchHdr.type == TYPE_CHANNEL || launchHdr.type == TYPE_EMUCHANNEL)
		_launchChannel(&launchHdr);
	else if(launchHdr.type == TYPE_PLUGIN)
		_launchPlugin(&launchHdr);
	else if(launchHdr.type == TYPE_HOMEBREW)
	{
		const char *bootpath = fmt("%s/boot.dol", launchHdr.path);
		if(!fsop_FileExist(bootpath))
			bootpath = fmt("%s/boot.elf", launchHdr.path);
		if(fsop_FileExist(bootpath))
		{
			m_cfg.setString(HOMEBREW_DOMAIN, _posKey("current_item"), strrchr(launchHdr.path, '/') + 1);
			vector<string> arguments = _getMetaXML(bootpath);
			gprintf("launching homebrew app\n");
			_launchHomebrew(bootpath, arguments);
		}
	}
	// if we make it here it means the launch failed.
	//Exit WiiFlow, no game booted...
	Sys_SetControllersOff(false);
	cleanup();// cleanup and clear memory
	ShutdownBeforeExit();// unmount devices and close inputs. launch game failed.
	Sys_Exit();
}

void CMenu::_launchPlugin(dir_discHdr *hdr)
{
	if(strcmp(hdr->id, "PLUGIN") != 0)
	{
		strncpy(m_plugin.PluginMagicWord, fmt("%08x", hdr->settings[0]), 8);
		string gcfg1Key = sfmt("%s/%s", m_platform.getString("PLUGINS", m_plugin.PluginMagicWord).c_str(), hdr->id);
		m_gcfg1.setInt("PLAYCOUNT_PLUGINS", gcfg1Key, m_gcfg1.getInt("PLAYCOUNT_PLUGINS", gcfg1Key, 0) + 1);
		m_gcfg1.setUInt("LASTPLAYED_PLUGINS", gcfg1Key, time(NULL));
	}

	/* get dol name and name length for music plugin */
	const char *plugin_dol_name = m_plugin.GetDolName(hdr->settings[0]);
	u8 plugin_dol_len = strlen(plugin_dol_name);
	
	/* check if music player plugin, if so set wiiflow's bckgrnd music player to play this song or playlist */
	if(plugin_dol_len == 5 && strcasecmp(plugin_dol_name, "music") == 0)
	{
		if(strstr(hdr->path, ".pls") == NULL && strstr(hdr->path, ".m3u") == NULL)
			MusicPlayer.LoadFile(hdr->path, false);
		else
		{
			m_music_info = m_cfg.getBool("GENERAL", "display_music_info", false);
			MusicPlayer.InitPlaylist(m_cfg, hdr->path, currentPartition);// maybe error msg if trouble loading playlist
		}
		return;
	}
	
	/* the game's own controller mappings, if any were saved (before hdr->path is cut below:
	   a game without an ID is known by its file) */
	string ctrlArg;
	u8 ds4Map[3 * ctl::DS4_MAP_MAX];
	u8 ds4Count = 0;
	bool ctrlSaved = _launchControls(hdr, ctrlArg, ds4Map, ds4Count);

	/* get title from hdr */
	u32 title_len_no_ext = 0;
	const char *title = CoverFlow.getFilenameId(hdr);// with extension
	
	/* get path from hdr */
	// example rom path - dev:/roms/super mario bros.zip
	// example scummvm path - kq1-coco3		
	const char *path = NULL;
	if(strchr(hdr->path, ':') != NULL)//it's a rom path
	{
		// if there's extension get length of title without extension
		if(strchr(hdr->path, '.') != NULL)
			title_len_no_ext = strlen(title) - strlen(strrchr(title, '.'));
		// get path
		*strrchr(hdr->path, '/') = '\0'; //cut title off end of path
		path = strchr(hdr->path, '/') + 1; //cut dev:/ off of path
	}
	else // it's a scummvm game
		path = hdr->path;// kq1-coco3

	/* get device */
	const char *device = (currentPartition == 0 ? "sd" : (DeviceHandle.GetFSType(currentPartition) == PART_FS_NTFS ? "ntfs" : "usb"));
	
	/* get loader */
	// the loader arg was used and added to plugin mods that fix94 made.
	// it was used because postloader 4 also used the wiiflow plugins and the emus needed to know which loader to return to.
	// the wiimednafen plugin mod still requires this loader arg. most others don't use it.
	const char *loader = fmt("%s:/%s/WiiFlowLoader.dol", device, strchr(m_pluginsDir.c_str(), '/') + 1);

	/* set arguments */
	vector<string> arguments = m_plugin.CreateArgs(device, path, title, loader, title_len_no_ext, hdr->settings[0]);
	/* after the plugin's own: the emulators read them by position */
	if(ctrlSaved)
		arguments.push_back(ctrlArg);
	/* and the user's folder, for those that save on the drive */
	const string savesArg = _savesArg(hdr->settings[0]);
	if(!savesArg.empty())
		arguments.push_back(savesArg);
	
	/* find plugin dol - it does not have to be in dev:/wiiflow/plugins */
	const char *plugin_file = plugin_dol_name; // try full path
	if(strchr(plugin_file, ':') == NULL || !fsop_FileExist(plugin_file)) // if not found try wiiflow plugin folder
	{
		plugin_file = fmt("%s/%s", m_pluginsDir.c_str(), plugin_dol_name);
		if(!fsop_FileExist(plugin_file)) // not found - try device search
		{
			for(u8 i = SD; i < MAXDEVICES; ++i)
			{
				plugin_file = fmt("%s:/%s", DeviceName[i], plugin_dol_name);
				if(fsop_FileExist(plugin_file))
					break;
			}
		}
	}
	
	/* date fixes for specific plugins */
	if(hdr->settings[0] == 1414875969) //wiituka
		settime(637962048000000000);// Aug 16, 2022
	
	/* the emulators start a DS4 as a Classic Controller (fakemote's launch hint). The hint is
	   for whatever runs next, any title (ES names none after the IOS reload) and any IOS
	   (IOS58's kernel doesn't report its slot); WiiFlow deletes it at startup, before its own
	   IOS reload, and for every other launch. Other plugins keep fakemote's own choice */
	bool emulator = FakemoteHint_IsEmulator(plugin_file);
	if(emulator)
	{
		NandHandle.Init_ISFS();
		/* the DS4's buttons are WiiFlow's, saved or default, where it has any (_launchControls) */
		if(!FakemoteHint_Set(FMHINT_START_CLASSIC, FMHINT_HOLD_UPRIGHT, 0, 0, ds4Map, ds4Count))
			FakemoteHint_Clear();
	}

	/* launch plugin with args */
	gprintf("launching plugin app\n");
	_launchHomebrew(plugin_file, arguments, emulator);
}

/* keepFakemoteHint: the caller has set fakemote's launch hint for what this starts;
   without it the hint goes, and the controllers do what fakemote does by itself */
void CMenu::_launchHomebrew(const char *filepath, vector<string> arguments, bool keepFakemoteHint)
{
	/* clear coverflow, start wiiflow wait animation, set exit handler */	
	_launchShutdown();
	m_gcfg1.save(true);
	m_gcfg2.save(true);
	m_cfg.save(true);

	Playlog_Delete();

	/* load boot.dol into memory and load app_booter.bin into memory */
	bool ret = (LoadHomebrew(filepath) && LoadAppBooter(fmt("%s/app_booter.bin", m_binsDir.c_str())));
	if(ret == false)
	{
		_error(_t("errgame14", L"app_booter.bin not found!"));
		return;
	}
	/* no more error msgs - remove btns and sounds */
	cleanup(); 

	if(!keepFakemoteHint)
	{
		NandHandle.Init_ISFS();
		FakemoteHint_Clear();
	}

	AddBootArgument(filepath);
	for(u32 i = 0; i < arguments.size(); ++i)
	{
		if(strlen(arguments[i].c_str()) != arguments[i].size())
			gprintf("app argument: <%u bytes of binary data>\n", (u32)arguments[i].size());
		else
			gprintf("app argument: %s\n", arguments[i].c_str());
		AddBootArgument(arguments[i].c_str(), arguments[i].size());// keeps NUL bytes (FRIIV_CFG)
	}

	ShutdownBeforeExit();// before launching homebrew or plugin dol
	NandHandle.Patch_AHB();
	IOS_ReloadIOS(58);
	WII_Initialize();
	BootHomebrew();
	Sys_Exit();
}

vector<string> CMenu::_getMetaXML(const char *bootpath)
{
	char *meta_buf = NULL;
	vector<string> args;
	char meta_path[200];
	char *p;
	char *e, *end;
	struct stat st;
	
	/* load meta.xml */
	
	p = strrchr(bootpath, '/');
	snprintf(meta_path, sizeof(meta_path), "%.*smeta.xml", p ? p-bootpath+1 : 0, bootpath);

	if (stat(meta_path, &st) != 0)
		return args;
	if (st.st_size > 64*1024)
		return args;

	meta_buf = (char *) MEM2_alloc(st.st_size + 1);// +1 so that the buf is 0 terminated
	if (!meta_buf)
		return args;
	memset(meta_buf, 0, st.st_size + 1);
	
	int fd = open(meta_path, O_RDONLY);
	if (fd < 0)
	{
		MEM2_free(meta_buf); 
		meta_buf = NULL; 
		return args;
	}
	read(fd, meta_buf, st.st_size);
	close(fd);

	/* strip comments */

	p = meta_buf;
	int len;
	while (p && *p) 
	{
		p = strstr(p, "<!--");
		if (!p) 
			break;
		e = strstr(p, "-->");
		if (!e) 
		{
			*p = 0; // terminate
			break;
		}
		e += 3;
		len = strlen(e);
		memmove(p, e, len + 1); // +1 for 0 termination
	}
	
	/* parse meta */

	if (strstr(meta_buf, "<app") && strstr(meta_buf, "</app>") && strstr(meta_buf, "<arguments>") && strstr(meta_buf, "</arguments>"))
	{
		p = strstr(meta_buf, "<arguments>");
		end = strstr(meta_buf, "</arguments>");

		do 
		{
			p = strstr(p, "<arg>");
			if (!p) 
				break;
				
			p += 5; //strlen("<arg>");
			e = strstr(p, "</arg>");
			if (!e) 
				break;

			string arg(p, e-p);
			args.push_back(arg);
			p = e + 6;
		} 
		while (p < end);
	}

	MEM2_free(meta_buf); 
	meta_buf = NULL; 
	return args;
}

/* The loader a GameCube game on a drive starts in: its own choice, or the default */
u8 CMenu::_gcLoader(const char *id)
{
	const bool loaded = m_gcfg2.loaded();// not on the game page
	if(!loaded)
		m_gcfg2.load(fmt("%s/" GAME_SETTINGS2_FILENAME, m_settingsDir.c_str()));
	u8 loader = min(m_gcfg2.getUInt(id, "gc_loader", 0), ARRAY_SIZE(CMenu::_GCLoader) - 1u);
	if(!loaded)
		m_gcfg2.unload();
	return (loader == 0) ? min(m_cfg.getUInt(GC_DOMAIN, "default_loader", 1), ARRAY_SIZE(CMenu::_GlobalGCLoaders) - 1u) : loader-1;
}

/* project slippi is a mod of nintendont to play patched version of smash bros melee */
bool CMenu::_gcSlippi(const char *id)
{
	return m_cfg.getBool(GC_DOMAIN, "use_slippi", false) && strncasecmp(id, "GAL", 3) == 0;
}

void CMenu::_launchGC(dir_discHdr *hdr, bool disc)
{
	/* note for a disc boot hdr->id is set to the disc id before _launchGC is called */
	const char *id = hdr->id;
	
	/* Get loader choice*/
	u8 loader = _gcLoader(id);
	
	if(disc)
		loader = NINTENDONT;

	/* Check if loader installed */
	if((loader == NINTENDONT && !m_nintendont_installed) || (loader == DEVOLUTION && !m_devo_installed))
	{
		_error(_t("errgame11", L"GameCube Loader not found! Can't launch game."));
		return;
	}

	/* fakemote's own choice for the controllers, but in Nintendont (below) */
	NandHandle.Init_ISFS();
	FakemoteHint_Clear();
	
	/* Set game path */
	char path[256];
	if(disc)
		strcpy(path, "di");
	else
		strcpy(path, hdr->path);
	path[255] = '\0';
		
	if(loader == NINTENDONT && !disc)// Check if game has multi Discs
	{
		char disc2Path[256];
		strcpy(disc2Path, path);
		disc2Path[255] = '\0';
		*strrchr(disc2Path, '/') = '\0';
		strcat(disc2Path, "/disc2.iso");
		// note fst extracted /boot.bin paths will not have disc2.iso
		if(fsop_FileExist(disc2Path))
		{
			SetupInput();
			_setBg("PROMPT/BG");
			m_btnMgr.show(m_promptLblQuestion);
			m_btnMgr.show(m_promptBtnChoice1);
			m_btnMgr.show(m_promptBtnChoice2);
			m_btnMgr.setText(m_promptLblQuestion, _t("discq", L"This game has multiple discs. Please select the disc to launch."));
			m_btnMgr.setText(m_promptBtnChoice1, _t("disc1", L"Disc 1"));
			m_btnMgr.setText(m_promptBtnChoice2, _t("disc2", L"Disc 2"));
			int choice = -1;
			while(!m_exit)
			{
				_mainLoopCommon();
				if(BTN_UP_PRESSED)
					m_btnMgr.up();
				else if(BTN_DOWN_PRESSED)
					m_btnMgr.down();
				else if(BTN_A_PRESSED)
				{
					if(m_btnMgr.selected(m_promptBtnChoice1))
					{
						choice = 0;
						break;
					}
					else if(m_btnMgr.selected(m_promptBtnChoice2))
					{
						choice = 1;
						break;
					}
				}
			}
			m_btnMgr.hide(m_promptLblQuestion);
			m_btnMgr.hide(m_promptBtnChoice1);
			m_btnMgr.hide(m_promptBtnChoice2);
			if(choice < 0)
				return;
			if(choice == 1)
				snprintf(path, sizeof(path), "%s", disc2Path);
		}
	}
	
	/* clear coverflow, start wiiflow wait animation, set exit handler */	
	_launchShutdown();
	
	m_gcfg1.setInt("PLAYCOUNT", id, m_gcfg1.getInt("PLAYCOUNT", id, 0) + 1);
	m_gcfg1.setUInt("LASTPLAYED", id, time(NULL));

	if(has_enabled_providers() && _initNetwork() == 0)
		add_game_to_card(id);

	/* Get game settings */
	u8 GClanguage = min(m_gcfg2.getUInt(id, "language", 0), ARRAY_SIZE(CMenu::_GClanguages) - 1u);
	GClanguage = (GClanguage == 0) ? min(m_cfg.getUInt(GC_DOMAIN, "game_language", 0), ARRAY_SIZE(CMenu::_GlobalGClanguages) - 1u) : GClanguage-1;
	// language selection only works for PAL games. E and J are always set to english.
	if(id[3] == 'E' || id[3] == 'J')
		GClanguage = 1; //=english
		
	u8 videoMode = min(m_gcfg2.getUInt(id, "video_mode", 0), ARRAY_SIZE(CMenu::_GCvideoModes) - 1u);
	videoMode = (videoMode == 0) ? min(m_cfg.getUInt(GC_DOMAIN, "video_mode", 0), ARRAY_SIZE(CMenu::_GlobalGCvideoModes) - 1u) : videoMode-1;

	bool widescreen = m_gcfg2.getBool(id, "widescreen", false);
	bool activity_led = m_gcfg2.getBool(id, "led", false);
	
	if(loader == NINTENDONT)
	{
		/* might add here - if not a disc use path to check for disc2.iso - if so then we need to prompt disc 1 or disc 2? */
		u8 emuMC = min(m_gcfg2.getUInt(id, "emu_memcard", 0), ARRAY_SIZE(CMenu::_NinEmuCard) - 1u);
		emuMC = (emuMC == 0) ? m_cfg.getUInt(GC_DOMAIN, "emu_memcard", 1) : emuMC - 1;
		
		// these 3 settings have global defaults in wfl main config
		bool cc_rumble = m_gcfg2.testOptBool(id, "cc_rumble", m_cfg.getBool(GC_DOMAIN, "cc_rumble", false));
		bool native_ctl = m_gcfg2.testOptBool(id, "native_ctl", m_cfg.getBool(GC_DOMAIN, "native_ctl", false));
		bool wiiu_widescreen = m_gcfg2.testOptBool(id, "wiiu_widescreen", m_cfg.getBool(GC_DOMAIN, "wiiu_widescreen", false));

		bool deflicker = m_gcfg2.getBool(id, "deflicker", false);
		bool tri_arcade = m_gcfg2.getBool(id, "triforce_arcade", false);
		bool ipl = m_gcfg2.getBool(id, "skip_ipl", false);
		bool bba = m_gcfg2.getBool(id, "bba_emu", false);
		bool patch_pal50 = m_gcfg2.getBool(id, "patch_pal50", false);
		bool NIN_Debugger = (m_gcfg2.getInt(id, "debugger", 0) == 2);
		bool cheats = m_gcfg2.getBool(id, "cheat", false);
		
		s8 vidscale = m_gcfg2.getInt(id, "nin_width", 127);
		if(vidscale == 127)
			vidscale = m_cfg.getInt(GC_DOMAIN, "nin_width", 0);
		s8 vidoffset = m_gcfg2.getInt(id, "nin_pos", 127);
		if(vidoffset == 127)
			vidoffset = m_cfg.getInt(GC_DOMAIN, "nin_pos", 0);
		u8 netprofile = 0;
		if(!IsOnWiiU())
			netprofile = m_gcfg2.getUInt(id, "net_profile", 0);
		bool use_slippi = _gcSlippi(id);
		gprintf("use slippi %s\n", use_slippi ? "yes" : "no");

		/* the game's controller buttons, for the user's Nintendont and for fakemote */
		u16 padMaps[2 * ctl::NIN_MAP_INPUTS];
		u8 ds4Map[3 * ctl::DS4_MAP_MAX];
		u8 ds4Count = 0;
		_launchGCControls(id, padMaps, ds4Map, ds4Count);

		/* configs no longer needed */
		m_gcfg1.save(true);
		m_gcfg2.save(true);
		m_cfg.save(true);

		bool ret = (Nintendont_GetLoader(use_slippi) && LoadAppBooter(fmt("%s/app_booter.bin", m_binsDir.c_str())));
		if(ret == false)
		{
			_error(_t("errgame14", L"app_booter.bin not found!"));
			return;
		}
		
		/* no more error msgs - remove btns and sounds */
		cleanup();
		
		/* a DS4 is a Classic Controller in Nintendont, with the game's buttons */
		if(!use_slippi)
		{
			NandHandle.Init_ISFS();
			if(!FakemoteHint_Set(FMHINT_START_CLASSIC, FMHINT_HOLD_UPRIGHT, 0, 0, ds4Map, ds4Count))
				FakemoteHint_Clear();
		}

		//GameID for Video mode when booting a Disc
		memcpy((u8*)Disc_ID, id, 6);
		DCFlushRange((u8*)Disc_ID, 6);
		
		/* set nintendont conifg options */
		u32 n_config = 0;
		n_config |= NIN_CFG_AUTO_BOOT;
		if(Log_Enabled())
			n_config |= NIN_CFG_LOG;

		if(DeviceHandle.PathToDriveType(path) != SD)
			n_config |= NIN_CFG_USB;

		char CheatPath[256];
		CheatPath[0] = '\0';// set NULL in case cheats are off
		if(cheats)
		{
			n_config |= NIN_CFG_CHEAT_PATH;
			n_config |= NIN_CFG_CHEATS;
			
			//use wiiflow cheat folder if is a disc or is on same partition as game folder
			if(disc || strncasecmp(m_cheatDir.c_str(), DeviceName[currentPartition], strlen(DeviceName[currentPartition])) == 0)
				snprintf(CheatPath, sizeof(CheatPath), "%s/%s", m_cheatDir.c_str(), fmt("%s.gct", id));
			else
			{
				/* Generate Game Cheat path - usb1:/games/title [id]/ */
				char GC_Path[256];
				strcpy(GC_Path, path);
				GC_Path[255] = '\0';
				if(strcasestr(path, "boot.bin") != NULL)//usb1:/games/title [id]/sys/boot.bin
				{
					*strrchr(GC_Path, '/') = '\0'; //erase /boot.bin
					*(strrchr(GC_Path, '/')+1) = '\0'; //erase sys folder
				}
				else //usb1:/games/title [id]/game.iso
					*(strrchr(GC_Path, '/')+1) = '\0'; //erase game.iso
			
				// copy cheat file from wiiflow cheat folder to Game folder
				char GC_game_dir[strlen(GC_Path) + 11];
				snprintf(GC_game_dir, sizeof(GC_game_dir), "%s%s.gct", GC_Path, id);
				fsop_CopyFile(fmt("%s/%s.gct", m_cheatDir.c_str(), id), GC_game_dir, NULL, NULL);
				//might add err msg here if copy error
			}
		}

		if(NIN_Debugger && IsOnWiiU() == false) //wii only
			n_config |= NIN_CFG_OSREPORT;

		if(native_ctl && IsOnWiiU() == false) //wii only
			n_config |= NIN_CFG_NATIVE_SI;

		if(wiiu_widescreen && IsOnWiiU() == true) //wii u vwii only
			n_config |= NIN_CFG_WIIU_WIDE;

		if(widescreen)
			n_config |= NIN_CFG_FORCE_WIDE;

		if(activity_led && IsOnWiiU() == false) //wii only
			n_config |= NIN_CFG_LED;

		if(tri_arcade)
			n_config |= NIN_CFG_ARCADE_MODE;

		if(cc_rumble)
			n_config |= NIN_CFG_BIT_CC_RUMBLE;

		if(ipl)
			n_config |= NIN_CFG_SKIP_IPL;

		if(bba)
			n_config |= NIN_CFG_BBA_EMU;

		/* set memcard options */
		if(emuMC > 0 || IsOnWiiU() == true) //force memcardemu for wii u vwii
			n_config |= NIN_CFG_MEMCARDEMU;

		if(emuMC > 1)
			n_config |= NIN_CFG_MC_MULTI;

		/* the memory cards on the saves drive (USB); _prepareSave checked it's there, and
		   Nintendont refuses to start without it */
		string slotBCard, slotACard;
		if((n_config & NIN_CFG_MEMCARDEMU) && _usbSavesOn())
		{
			n_config |= NIN_CFG_SAVES_USB;
			slotBCard = m_gcfg2.getString(id, "slot_b_card", "");
			/* a modified disc image (titles.ini gives it a parent game) gets its own card, as its
			   ID's first 4 characters are often the original's */
			TitleDB db;
			db.load(fmt("%s/" TITLEDB_FILENAME, m_settingsDir.c_str()));
			const TitleDB::Entry *entry = db.find("GAMECUBE", string(id, strnlen(id, 6)));
			if(entry != NULL && !entry->parent.empty())
				slotACard = string(id, strnlen(id, 6));
		}
			
		/* set nintendont video options */
		u32 n_videomode = 0;
		
		/* if video is not already forced and patch pal50 or deflicker are on then force to game video mode */
		if(videoMode == 0 && (patch_pal50 || deflicker))
		{
			if(id[3] == 'E' || id[3] == 'J')
				videoMode = 2; //NTSC 480i
			else if (CONF_GetEuRGB60() > 0)
				videoMode = 3; //PAL 480i
			else
				videoMode = 1; //PAL 576i
		}
		
		/* auto or forced */
		if(videoMode == 0)
			n_videomode |= NIN_VID_AUTO;
		else
			n_videomode |= NIN_VID_FORCE;

		// patch_pal50 only works on pal50 games forced to mpal, NTSC, or progressive.
		if(patch_pal50)
			n_videomode |= NIN_VID_PATCH_PAL50;

		// videomode must be forced to set deflicker
		if(deflicker)
			n_videomode |= NIN_VID_FORCE_DF;
			
		// progressive only works with NTSC - Nintendont auto forces to NTSC if progressive on
		if(videoMode == 5)
		{
			n_config |= NIN_CFG_FORCE_PROG;
			n_videomode |= NIN_VID_PROG;
		}

		// rmode and rmode_reg are set by Nintendont
		switch (videoMode)//if 0 nothing is forced
		{
			case 1:// PAL50
				n_videomode |= NIN_VID_FORCE_PAL50;
				break;
			case 2:// PAL60 480i
				n_videomode |= NIN_VID_FORCE_PAL60;
				break;
			case 3:// NTSC 480i
				n_videomode |= NIN_VID_FORCE_NTSC;
				break;
			case 4:// MPAL
				n_videomode |= NIN_VID_FORCE_MPAL;
				break;
		}

		Nintendont_SetOptions(path, id, CheatPath, GClanguage, n_config, n_videomode, vidscale, vidoffset, netprofile,
			slotBCard.c_str(), slotACard.c_str(), (_savesPath() + "/GameCube").c_str(), padMaps);
		ShutdownBeforeExit();// before launching nintendont
		NandHandle.Patch_AHB();
		IOS_ReloadIOS(58);
		BootHomebrew(); //regular dol
	}
	else // loader == DEVOLUTION
	{
		// devolution does not allow force video
		// ignore video setting choice and use game region always
		if(id[3] =='E' || id[3] =='J')// if game is NTSC then video is based on console video
		{
			if(CONF_GetVideo() == CONF_VIDEO_PAL)// get console video
				videoMode = 2; //PAL 480i 60hz
			else
				videoMode = 3; //NTSC 480i 60hz
		}
		else
			videoMode = 1; //PAL 528i 50hz

		bool memcard_emu = m_gcfg2.testOptBool(id, "devo_memcard_emu", m_cfg.getBool(GC_DOMAIN, "devo_memcard_emu", false));
		
		/* configs no longer needed */
		m_gcfg1.save(true);
		m_gcfg2.save(true);
		m_cfg.save(true);

		/* remove btns and sounds */
		cleanup();

		DEVO_GetLoader(m_dataDir.c_str());
		DEVO_SetOptions(path, id, videoMode, GClanguage, memcard_emu, widescreen, activity_led, m_use_wifi_gecko);
		ShutdownBeforeExit();// before launching devolution
		NandHandle.Patch_AHB();
		IOS_ReloadIOS(58);
		DEVO_Boot();
	}
	Sys_Exit();
}

/* used to load gameconfig.txt and cheats .gct */
bool CMenu::_loadFile(u8 * &buffer, u32 &size, const char *path, const char *file)
{
	u32 fileSize = 0;
	u8 *fileBuf = fsop_ReadFile(file == NULL ? path : fmt("%s/%s", path, file), &fileSize);
	if(fileBuf == NULL)
		return false;

	if(buffer != NULL)
		MEM2_free(buffer);
	buffer = fileBuf;
	size = fileSize;
	return true;
}

/* before the IOS reload of a launch: the sounds, banner and covers aren't needed any more. From here on
   a launch that fails shows its error (theme and fonts stay for that) and WiiFlow ends, see _launch */
void CMenu::_freeForLaunch()
{
	_stopGameSoundThread();
	_stopSounds();
	m_gameSound.FreeMemory();
	m_banner.DeleteBanner();
	CoverFlow.clear();
}

/* used by wii and channel games to load the cIOS to use for the game */
/* plugins, apps, and gamecube games don't use cIOS */
/* forceReload: reload the cIOS even when WiiFlow already runs on it, so its fakemote reads the
   launch hint just written (it reads it once, as the IOS starts) */
int CMenu::_loadGameIOS(u8 gameIOS, int userIOS, const char *id, bool RealNAND_Channels, bool forceReload)
{
	gprintf("Game ID %s requested IOS %d.\n", id, gameIOS);
	if(!userIOS)
		gprintf("User selected %d\n", userIOS);
	else
		gprintf("User selected AUTO\n");
	
	// this if seems to have been used if wiiflow was in neek2o mode
	// or cios 249 is a stub and wiiflow runs on ios58
	if(RealNAND_Channels && IOS_GetType(mainIOS) == IOS_TYPE_STUB)
	{
		/* doesn't use cIOS so we don't check userIOS */
		_freeForLaunch();
		bool ret = loadIOS(gameIOS, false);//load game requested IOS and do not remount sd and USB 
		if(has_enabled_providers() || m_use_wifi_gecko)
			_initAsyncNetwork();// needed after IOS change
		if(ret == false)
		{
			_error(wfmt(_fmt("errgame4", L"Couldn't load IOS %i"), gameIOS));
			return LOAD_IOS_FAILED;
		}
		return LOAD_IOS_SUCCEEDED;
	}	
	
	u8 slot = 0;

	// check if the user wants to use a specific cios and if it's installed.
	if(userIOS && _installed_cios.find(userIOS) != _installed_cios.end())
		slot = userIOS;
	else // auto find a cios base match
	{
		// Workaround for SpongeBobs Boating Bash
		if(strncasecmp(id, "SBV", 3) == 0)
		{
			slot = _cios_base[gameIOS];// try the games'IOS 53
			if(!slot)
				slot = _cios_base[58];
			if(!slot && !IsOnWiiU())
				slot = _cios_base[38];
		}
		else
			slot = _cios_base[gameIOS];
		if(!slot)// no direct match so we get the first cios with a greater base
		{
			for(CIOSItr itr = _cios_base.begin(); itr != _cios_base.end(); itr++)
			{
				if(itr->first > gameIOS && itr->first >= 56)//compare bases
				{
					slot = itr->second;// set to cios slot
					break;
				}
			}
		}
	}
	if(!slot)// shouldn't happen but just in case
		slot = mainIOS;// set to wiiflow's cios
	gprintf("cIOS slot %d chosen.\n", slot);

	// now we reload to this cios slot if we need to
	if(slot != CurrentIOS.Version || forceReload)
	{
		_freeForLaunch();
		bool ret = reloadIOS(slot, true);//load cIOS requested and then remount sd and USB devices
		if(has_enabled_providers() || m_use_wifi_gecko)
			_initAsyncNetwork();// always seem to do netinit after changing IOS
		if(ret == false)
		{
			_error(wfmt(_fmt("errgame4", L"Couldn't load IOS %i"), slot));
			return LOAD_IOS_FAILED;
		}
		return LOAD_IOS_SUCCEEDED;
	}
	return LOAD_IOS_NOT_NEEDED;
}

/* WiiConnect24 doesn't download without a clock of its own. IOS reads it from the real NAND as it
   starts, and it's missing there until something has set it, so channels are given the console's */
static void setWC24Clock(void)
{
	static char path[] ATTRIBUTE_ALIGN(32) = "/dev/net/kd/time";
	static u32 in[8] ATTRIBUTE_ALIGN(32);
	static u32 out[8] ATTRIBUTE_ALIGN(32);

	s32 fd = IOS_Open(path, 0);
	if(fd < 0)
	{
		gprintf("WiiConnect24 clock: open %d\n", fd);
		return;
	}
	memset(out, 0, sizeof(out));
	s32 ret = IOS_Ioctl(fd, 0x14, NULL, 0, out, sizeof(out));// get universal time
	if(ret >= 0 && (s32)out[0] < 0)
	{
		memset(in, 0, sizeof(in));
		memset(out, 0, sizeof(out));
		in[1] = (u32)time(NULL);// 64 bit seconds since 1970
		in[2] = 1;
		ret = IOS_Ioctl(fd, 0x15, in, 12, out, sizeof(out));// set universal time
		gprintf("WiiConnect24 clock: set, %d\n", ret < 0 ? ret : (s32)out[0]);
	}
	else
		gprintf("WiiConnect24 clock: %s, %d\n", ret < 0 ? "not read" : "already set", ret);
	IOS_Close(fd);
}

void CMenu::_launchChannel(dir_discHdr *hdr)
{
	/* clear coverflow, start wiiflow wait animation, set exit handler */	
	_launchShutdown();

	NANDemuView = hdr->type == TYPE_EMUCHANNEL;
	string id = string(hdr->id);
	u64 gameTitle = TITLE_ID(hdr->settings[0],hdr->settings[1]);
	const bool vcTitle = (u32)(gameTitle >> 32) == 0x00010001 && _vcPlatform(hdr) != NULL;
	m_gcfg1.setInt("PLAYCOUNT", id, m_gcfg1.getInt("PLAYCOUNT", id, 0) + 1); 
	m_gcfg1.setUInt("LASTPLAYED", id, time(NULL));

	bool hbc = false;
	if(gameTitle == HBC_OHBC || gameTitle == HBC_LULZ || gameTitle == HBC_108 || gameTitle == HBC_JODI || gameTitle == HBC_HAXX)
		hbc = true;

	/* the homebrew channel hangs at its splash screen under nand emulation, so an emu nand copy
	   launches the one installed on the real nand instead (the same one, if it's there) */
	if(hbc && NANDemuView)
	{
		static const u64 hbcTitles[] = { HBC_OHBC, HBC_LULZ, HBC_108, HBC_JODI, HBC_HAXX };
		u32 tmdSize;
		u64 realHbc = 0;
		if(ES_GetStoredTMDSize(gameTitle, &tmdSize) >= 0)
			realHbc = gameTitle;
		for(u8 i = 0; realHbc == 0 && i < ARRAY_SIZE(hbcTitles); ++i)
			if(ES_GetStoredTMDSize(hbcTitles[i], &tmdSize) >= 0)
				realHbc = hbcTitles[i];
		if(realHbc == 0)
		{
			_error(_t("errgame20", L"The Homebrew Channel isn't installed on the Wii's NAND!"));
			return;
		}
		gameTitle = realHbc;
		NANDemuView = false;
	}
		
	/* WII_Launch is used only for launching real nand channels */
	/* note: no patches, cheats, or cIOS settings allowed */
	bool WII_Launch = (m_gcfg2.getBool(id, "custom", false) && !NANDemuView);
	if(WII_Launch || (hbc && !NANDemuView))
	{
		/* configs no longer needed */
		m_gcfg1.save(true);
		m_gcfg2.save(true);
		m_cfg.save(true);
		cleanup();//no more error messages we can now cleanup
		ShutdownBeforeExit();// before wii_launch channel
		WII_Initialize();
		WII_LaunchTitle(gameTitle);
	}
		
	/* use_dol = true to use the channels dol or false to use the old apploader method to boot channel */
	bool use_dol = !m_gcfg2.getBool(id, "apploader", false);
	bool use_led = m_gcfg2.getBool(id, "led", false);

	int language = min(m_gcfg2.getUInt(id, "language", 0), ARRAY_SIZE(CMenu::_languages) - 1u);
	language = (language == 0) ? min(m_cfg.getUInt("GENERAL", "game_language", 0), ARRAY_SIZE(CMenu::_languages) - 1u) : language;

	bool vipatch = m_gcfg2.getBool(id, "vipatch", false);
	bool countryPatch = m_gcfg2.getBool(id, "country_patch", false);

	u8 videoMode = min(m_gcfg2.getUInt(id, "video_mode", 0), ARRAY_SIZE(CMenu::_VideoModes) - 1u);
	videoMode = (videoMode == 0) ? min(m_cfg.getUInt("GENERAL", "video_mode", 0), ARRAY_SIZE(CMenu::_GlobalVideoModes) - 1u) : videoMode - 1;
	
	u8 patchVidMode = min(m_gcfg2.getUInt(id, "patch_video_modes", 0), ARRAY_SIZE(CMenu::_vidModePatch) - 1u);

	s8 aspectRatio = min(m_gcfg2.getUInt(id, "aspect_ratio", 0), ARRAY_SIZE(CMenu::_AspectRatio) - 1) - 1;// -1,0,1

	int fix480pVal = m_gcfg2.getOptBool(id, "fix480p", 2);
	bool fix480p = fix480pVal == 0 ? false : (fix480pVal == 1 ? true : m_cfg.getBool(WII_DOMAIN, "fix480p", false));

	u8 wiiuWidescreen = min(m_gcfg2.getUInt(id, "widescreen_wiiu", 0), ARRAY_SIZE(CMenu::_WidescreenWiiu) - 1u);

	u8 deflicker = min(m_gcfg2.getUInt(id, "deflicker_wii", 0), ARRAY_SIZE(CMenu::_DeflickerOptions) - 1u);
	deflicker = (deflicker == 0) ? min(m_cfg.getUInt("GENERAL", "deflicker_wii", 0), ARRAY_SIZE(CMenu::_GlobalDeflickerOptions) - 1u) : deflicker - 1;
	
	u8 videoWidth = min(m_gcfg2.getUInt(id, "video_width", 0), ARRAY_SIZE(CMenu::_VideoWidths) - 1u);
	videoWidth = (videoWidth == 0) ? min(m_cfg.getUInt("GENERAL", "video_width", 0), ARRAY_SIZE(CMenu::_GlobalVideoWidths) - 1u) : videoWidth-1;

	u8 private_server = m_gcfg2.getUInt(id, "private_server", 0);
	string server_addr = "";
	if(private_server > 2)
	{
		vector<string> custom_servers = stringToVector(m_cfg.getString("custom_servers", "servers"), '|');
		server_addr = m_cfg.getString("custom_servers", fmt("%s_url", custom_servers[private_server - 3]), "");
	}

	u32 returnTo = 0;
	const char *rtrn = m_cfg.getString("GENERAL", "returnto").c_str();
	if(strlen(rtrn) == 4)
		returnTo = rtrn[0] << 24 | rtrn[1] << 16 | rtrn[2] << 8 | rtrn[3];

	/* get debugger selected - 0(off), 1(gecko), 2(OSReport) */
	/* gecko requires a hooktype */
	/* Operating System (OS) Report patches every fwrite() in main dol to send debug info. no hooktype is needed. */
	/* 2(OSReport) fwrite() patch is not patched for channels. not sure if it can be */
	debuggerselect = m_gcfg2.getInt(id, "debugger", 0);

	bool cheat = m_gcfg2.getBool(id, "cheat", false);
	hooktype = (u32) m_gcfg2.getInt(id, "hooktype", 0);
	if((cheat || debuggerselect == 1) && hooktype == 0)// cheats or gecko debugger enabled, set hooktype (0)auto to (1)vbi
		hooktype = 1;
	else if(!cheat && debuggerselect != 1)
		hooktype = 0;
	
	u8 *cheatFile = NULL;
	u32 cheatSize = 0;
	if(cheat)
		_loadFile(cheatFile, cheatSize, m_cheatDir.c_str(), fmt("%s.gct", id.c_str()));
		
	/* note: no .wip or gameconfig.txt support for channels. not sure why */

	if(has_enabled_providers() && _initNetwork() == 0)
		add_game_to_card(id.c_str());

	int userIOS = m_gcfg2.getInt(id, "ios", 0);
	u32 gameIOS = ChannelHandle.GetRequestedIOS(gameTitle);
	
	//interesting - there is only a global option for nand emulation - no per game choice
	int emulate_mode = min(max(0, m_cfg.getInt(CHANNEL_DOMAIN, "emulation", 1)), (int)ARRAY_SIZE(CMenu::_NandEmu) - 1);
	
	bool useNK2o = m_gcfg2.getBool(id, "useneek", false);//if not in neek2o and use neek is set

	if(NANDemuView)
	{
		/* copy real NAND sysconf, settings.txt, & RFL_DB.dat if you want to, they are replaced if they already exist */
		NandHandle.PreNandCfg(m_cfg.getBool(CHANNEL_DOMAIN, "real_nand_miis", false)
									&& !m_cfg.getBool(CHANNEL_DOMAIN, "emunand_miis_only", false),// the other way: _miisToNand
								m_cfg.getBool(CHANNEL_DOMAIN, "real_nand_config", false));
		//m_cfg.setBool(CHANNEL_DOMAIN, "real_nand_miis", false); 
		//m_cfg.setBool(CHANNEL_DOMAIN, "real_nand_config", false);
	}

	bool wantRelaunchHook = m_cfg.testOptBool(CHANNEL_DOMAIN, "relaunch_hook", true);

	string gameVsdDir = NANDemuView ? m_gcfg2.getString(id, "virtual_sd_dir", "") : "";
	bool vsdWanted = NANDemuView && (m_gcfg2.getBool(id, "virtual_sd", false) || !gameVsdDir.empty());
	string vsdDir = vsdWanted ? (!gameVsdDir.empty() ? gameVsdDir : m_cfg.getString(WII_DOMAIN, "virtual_sd_dir", "")) : "";
	bool vsdWrites = vsdWanted && m_cfg.getBool(WII_DOMAIN, "virtual_sd_writes", true);
	int chanEmuPart = NANDemuView ? _FindEmuPart(EMU_NAND, false) : -1;

	/* configs no longer needed */
	m_gcfg1.save(true);
	m_gcfg2.save(true);
	m_cfg.save(true);

	/* launch via neek2o */
	if(NANDemuView)
	{
		if(useNK2o)
		{
			if(!Load_Neek2o_Kernel())
			{
				_error(_t("errneek1", L"Cannot launch neek2o. Verify your neek2o setup"));//kernal.bin not found
				return;
			}
			else 
			{
				const char *nkrtrn = NULL;
				if(IsOnWiiU())
					nkrtrn = "HCVA";// Return to WiiU system channel
				else
					nkrtrn = "NK2O";
				u32 nkreturnTo = nkrtrn[0] << 24 | nkrtrn[1] << 16 | nkrtrn[2] << 8 | nkrtrn[3];
				cleanup();
				ShutdownBeforeExit();// before using neek2o to launch a channel
				if(IsOnWiiU())
					Launch_nk(gameTitle, NandHandle.Get_NandPath(), ((u64)(0x00010002) << 32) | (nkreturnTo & 0xFFFFFFFF));
				else
					Launch_nk(gameTitle, NandHandle.Get_NandPath(), ((u64)(0x00010001) << 32) | (nkreturnTo & 0xFFFFFFFF));
				while(1) usleep(500);
			}
		}
	}

	/* load external booter bins */
	if(ExternalBooter_LoadBins(m_binsDir.c_str()) == false)
	{
		_error(_t("errgame16", L"Missing ext_loader.bin or ext_booter.bin!"));
		return;
	}

	/* how a DS4 starts this channel (fakemote's launch hint, on the real NAND: NAND emulation
	   isn't on yet); the IOS it runs on reads it as it starts */
	NandHandle.Init_ISFS();
	bool fakemoteHint;
	FakemoteMaps savedMaps;
	_savedWiiMaps(hdr, savedMaps);
	if(vcTitle)
	{
		u8 vcMap[3 * ctl::DS4_MAP_MAX];
		int vcCount = ctl::vcClassicMap(id[0], vcMap);
		fakemoteHint = FakemoteHint_ForVC(id.c_str(), vcMap, vcCount, savedMaps);
	}
	else
		fakemoteHint = FakemoteHint_ForGame(id.c_str(), savedMaps);

	/* load selected cIOS if necessary */
	if(_loadGameIOS(gameIOS, userIOS, id.c_str(), !NANDemuView, fakemoteHint) == LOAD_IOS_FAILED)
	{
		/* error message already shown */
		return;
	}

	/* if d2x cios patch returnto */
	bool smLaunchSet = false;
	if(CurrentIOS.Type == IOS_TYPE_D2X && returnTo != 0)
	{
		if(D2X_PatchReturnTo(returnTo) >= 0)
		{
			memset(&returnTo, 0, sizeof(u32));//Already patched - no need for giantpune patch in external booter
			smLaunchSet = true;
		}
	}

	/* An emu nand channel that launches a title itself (Reset restarting it, or one channel opening
	   another) would leave NAND emulation: d2x keeps it across ES_LaunchTitle only for disc games, so
	   the title would start from the real NAND. The booter hooks the channel's ES_LaunchTitle to launch
	   the System Menu instead, which Priiloader turns back into WiiFlow, and relaunchTitle() starts the
	   title again from here. The hook passes on the channel's own ticket view, so d2x has to launch the
	   System Menu itself (or the return-to channel, which has to lead back to WiiFlow too).
	   [CHANNELS] relaunch_hook=no turns it off. */
	bool relaunchHook = false;
	if(NANDemuView && CurrentIOS.Type == IOS_TYPE_D2X && wantRelaunchHook)
	{
		relaunchHook = smLaunchSet || D2X_SetSystemMenuLaunch(((u64)1 << 32) | 2) >= 0;
		gprintf("Relaunch hook %s\n", relaunchHook ? "on" : "off (d2x refused the System Menu launch)");
	}


	/* virtual SD card for this channel: only with a d2x cIOS and emuNAND on USB, image on the same partition */
	int vsdRuns = 0;
	if(vsdWanted && !(NANDemuView && CurrentIOS.Type == IOS_TYPE_D2X))
		vsdRuns = -8;
	else if(vsdWanted)
	{
		bool samePart = chanEmuPart > SD && strncasecmp(vsdDir.c_str(), DeviceName[chanEmuPart], strlen(DeviceName[chanEmuPart])) == 0
			&& vsdDir.c_str()[strlen(DeviceName[chanEmuPart])] == ':';
		if(!samePart)
			vsdRuns = -7;
		else
			vsdRuns = _prepareVirtualSd(vsdDir.c_str(), vsdWrites);
		gprintf("Virtual SD card %s for %s: %d run(s)%s\n", vsdDir.c_str(), id.c_str(), vsdRuns, vsdRuns < 0 ? " (not used)" : "");
	}

	// nand emulation not available with hermes cios
	// waninkoko cios rev14 started nand emulation (must be on root of device)
	// waninkoko cios rev18 added full nand emulation
	// rev21 and d2x cios added path support
	if(NANDemuView)
	{
		setWC24Clock();

		/* Enable our Emu NAND */
		MusicPlayer.CloseSoundscape();// its file is on the drive
		DeviceHandle.UnMountAll();
		if(emulate_mode == 1)
			NandHandle.Set_FullMode(true);
		else
			NandHandle.Set_FullMode(false);
		if(NandHandle.Enable_Emu() < 0)
		{
			NandHandle.Disable_Emu();
			_error(_t("errgame5", L"Enabling emu failed!"));
			return;
		}
		if(chanEmuPart == SD || vsdRuns > 0)
			DeviceHandle.MountAllUSB(4);
		else
			DeviceHandle.MountAll();
	}
	
	cleanup();//no more error messages we can now cleanup
	
	if(wiiuWidescreen > 0 && IsOnWiiU())
	{
		write32(0xd8006a0, wiiuWidescreen == 2 ? 0x30000004 : 0x30000002);
		mask32(0xd8006a8, 0, 2);
	}

	setLanguage(language);// set configbyte[0] for external booter
	ocarina_load_code(cheatFile, cheatSize);// copy to address used by external booter
	if(cheatFile != NULL)
		MEM2_free(cheatFile);
	NandHandle.Patch_AHB(); /* Identify maybe uses it so keep AHBPROT disabled */
	PatchIOS(true,  isWiiVC); /* Patch cIOS for everything */
	Identify(gameTitle);// identify title with E-Ticket Service (ES) module

	ExternalBooter_ChannelSetup(gameTitle, use_dol, relaunchHook);
	WiiFlow_ExternalBooter(videoMode, vipatch, countryPatch, patchVidMode, aspectRatio, private_server, server_addr.c_str(), 
							videoWidth, fix480p, deflicker, 0, TYPE_CHANNEL, use_led);

	Sys_Exit();
}

void CMenu::_launchWii(dir_discHdr *hdr, bool dvd, bool disc_cfg)
{
	if(dvd)
	{
		TempLoadIOS();// switch to cIOS if using IOS58 and not in neek2o
		/* Open Disc */
		if(Disc_Open(true) < 0)
		{
			_error(_t("wbfsoperr2", L"Disc_Open failed"));
			Sys_Exit();
		}
		/* Check disc */
		if(Disc_IsWii() < 0)
		{
			if(Disc_IsGC() < 0) 
			{
				_error(_t("errgame9", L"This is not a Wii or GC disc"));
				Sys_Exit();
			}
			else // GC disc
			{
				if(!m_nintendont_installed)
				{
					_error(_t("errgame12", L"Nintendont not found! Can't launch GC Disc."));
					return;
				}
				/* Read GC disc header to get id*/
				Disc_ReadGCHeader(&gc_hdr);
				memcpy(hdr->id, gc_hdr.id, 6);
				
				/* set game type */
				hdr->type = TYPE_GC_GAME;
				
				/* load game configs - gameconfig2.ini */
				m_gcfg2.load(fmt("%s/" GAME_SETTINGS2_FILENAME, m_settingsDir.c_str()));
				
				/* go to game settings menu if wanted to make changes */
				if(disc_cfg)
					_configGCGame(hdr, dvd);
				
				/* prepare to launch GC disc */
				MusicPlayer.Stop();
				currentPartition = _partitionOfPath(hdr->path, m_cfg.getInt(GC_DOMAIN, "partition", 1));
				_launchGC(hdr, dvd);
				return;
			}
		}
		else // Wii disc
		{
			/* Read Wii disc header to get id */
			Disc_ReadHeader(&wii_hdr);
			memcpy(hdr->id, wii_hdr.id, 6);
			
			/* set game type */
			hdr->type = TYPE_WII_GAME;
			
			/* load game configs - gameconfig2.ini */
			m_gcfg2.load(fmt("%s/" GAME_SETTINGS2_FILENAME, m_settingsDir.c_str()));
			
			/* go to game settings menu if wanted to make changes */
			if(disc_cfg)
				_configGame(hdr, dvd);
			
			/* prepare to launch Wii disc */
			MusicPlayer.Stop();
			currentPartition = _partitionOfPath(hdr->path, m_cfg.getInt(WII_DOMAIN, "partition", 1));
		}
	}
	
	/* clear coverflow, start wiiflow wait animation, set exit handler */	
	_launchShutdown();
	string id(hdr->id);
	GameKeys keys;
	_gameKeys(hdr, keys);
	const string &cfg = keys.key;// its settings: its ID, or a game app's own key
	string path(hdr->path);// empty if a dvd
	m_gcfg1.setInt("PLAYCOUNT", cfg, m_gcfg1.getInt("PLAYCOUNT", cfg, 0) + 1);
	m_gcfg1.setUInt("LASTPLAYED", cfg, time(NULL));
	
	bool use_led = m_gcfg2.getBool(cfg, "led", false);
	bool JustDanceGame = true;
	if(!wcsstr(hdr->title, L"Just Dance"))
		JustDanceGame = false;
	
	int language = min(m_gcfg2.getUInt(cfg, "language", 0), ARRAY_SIZE(CMenu::_languages) - 1u);
	language = (language == 0) ? min(m_cfg.getUInt("GENERAL", "game_language", 0), ARRAY_SIZE(CMenu::_languages) - 1u) : language;

	bool vipatch = m_gcfg2.getBool(cfg, "vipatch", false);
	bool countryPatch = m_gcfg2.getBool(cfg, "country_patch", false);

	u8 videoMode = min(m_gcfg2.getUInt(cfg, "video_mode", 0), ARRAY_SIZE(CMenu::_VideoModes) - 1u);
	videoMode = (videoMode == 0) ? min(m_cfg.getUInt("GENERAL", "video_mode", 0), ARRAY_SIZE(CMenu::_GlobalVideoModes) - 1u) : videoMode-1;

	u8 patchVidMode = min(m_gcfg2.getUInt(cfg, "patch_video_modes", 0), ARRAY_SIZE(CMenu::_vidModePatch) - 1u);

	s8 aspectRatio = min(m_gcfg2.getUInt(cfg, "aspect_ratio", 0), ARRAY_SIZE(CMenu::_AspectRatio) - 1u) - 1;

	int fix480pVal = m_gcfg2.getOptBool(cfg, "fix480p", 2);
	bool fix480p = fix480pVal == 0 ? false : (fix480pVal == 1 ? true : m_cfg.getBool(WII_DOMAIN, "fix480p", false));

	u8 wiiuWidescreen = min(m_gcfg2.getUInt(cfg, "widescreen_wiiu", 0), ARRAY_SIZE(CMenu::_WidescreenWiiu) - 1u);

	u8 deflicker = min(m_gcfg2.getUInt(cfg, "deflicker_wii", 0), ARRAY_SIZE(CMenu::_DeflickerOptions) - 1u);
	deflicker = (deflicker == 0) ? min(m_cfg.getUInt("GENERAL", "deflicker_wii", 0), ARRAY_SIZE(CMenu::_GlobalDeflickerOptions) - 1u) : deflicker-1;

	u8 videoWidth = min(m_gcfg2.getUInt(cfg, "video_width", 0), ARRAY_SIZE(CMenu::_VideoWidths) - 1u);
	videoWidth = (videoWidth == 0) ? min(m_cfg.getUInt("GENERAL", "video_width", 0), ARRAY_SIZE(CMenu::_GlobalVideoWidths) - 1u) : videoWidth-1;
	
	u8 private_server = m_gcfg2.getUInt(cfg, "private_server", 0);
	string server_addr = "";
	if(private_server > 2)
	{
		vector<string> custom_servers = stringToVector(m_cfg.getString("custom_servers", "servers"), '|');
		server_addr = m_cfg.getString("custom_servers", fmt("%s_url", custom_servers[private_server - 3]), "");
	}

	u32 returnTo = 0;
	const char *rtrn = m_cfg.getString("GENERAL", "returnto").c_str();
	if(strlen(rtrn) == 4)
		returnTo = rtrn[0] << 24 | rtrn[1] << 16 | rtrn[2] << 8 | rtrn[3];
	
	/* get debugger selected - 0(off), 1(gecko), 2(OSReport) */
	/* gecko requires a hooktype */
	/* Operating System (OS) Report patches every fwrite() in main dol to send debug info. no hooktype is needed. */
	debuggerselect = m_gcfg2.getInt(cfg, "debugger", 0); // debuggerselect is defined in fst.h
	
	/* not sure why we disable debugger if it's Prince of Persia: The Forgotten Sands */
	/* there's wip patches for this game in apploader.c */
	if((id == "RPWE41" || id == "RPWZ41" || id == "SPXP41") && debuggerselect == 1) // Prince of Persia: The Forgotten Sands
		debuggerselect = 0;
		
	bool cheat = m_gcfg2.getBool(cfg, "cheat", false);	
	hooktype = (u32)m_gcfg2.getInt(cfg, "hooktype", 0); // hooktype is defined in patchcode.h
	if((cheat || debuggerselect == 1) && hooktype == 0)// cheats or gecko debugger enabled, set hooktype (0)auto to (1)vbi
		hooktype = 1;
	else if(!cheat && debuggerselect != 1)
		hooktype = 0;
	const bool appBoot = !m_appCodes.empty();// a game app's codes (menu_game_apps.cpp)
	if(appBoot)
	{
		cheat = true;
		hooktype = 7;// AXNextFrame, as the Brawl mod loaders set
	}

	load_wip_patches((u8 *)m_wipDir.c_str(), (u8 *) &id);

	u8 *cheatFile = NULL;
	u8 *gameconfig = NULL;
	u32 cheatSize = 0, gameconfigSize = 0;
	if(cheat)
		_loadFile(cheatFile, cheatSize, appBoot ? m_appCodes.c_str() : m_cheatDir.c_str(), fmt("%s.gct", id.c_str()));
	if(appBoot)
		_loadFile(gameconfig, gameconfigSize, m_appCodes.c_str(), "gc.txt");
	else
		_loadFile(gameconfig, gameconfigSize, m_txtCheatDir.c_str(), "gameconfig.txt");
	if(appBoot && (cheatFile == NULL || gameconfig == NULL))
	{
		_error(wfmt(L"%s/%s.gct, gc.txt?", m_appCodes.c_str(), id.c_str()));
		return;
	}

	if(has_enabled_providers() && _initNetwork() == 0)
		add_game_to_card(id.c_str());

	int userIOS = m_gcfg2.getInt(cfg, "ios", 0);
	int gameIOS = dvd ? userIOS : GetRequestedGameIOS(hdr);
	
	setLanguage(language);

	string gameVsdDir = appBoot ? m_appCard : !dvd ? m_gcfg2.getString(cfg, "virtual_sd_dir", "") : "";
	bool vsdWanted = !dvd && (m_gcfg2.getBool(cfg, "virtual_sd", false) || !gameVsdDir.empty());
	string vsdDir = vsdWanted ? (!gameVsdDir.empty() ? gameVsdDir : m_cfg.getString(WII_DOMAIN, "virtual_sd_dir", "")) : "";
	bool vsdWrites = vsdWanted && m_cfg.getBool(WII_DOMAIN, "virtual_sd_writes", true);

	/* emunand gamesave setup if necessary */
	u8 emulate_mode = min(m_gcfg2.getUInt(cfg, "emulate_save", 0), ARRAY_SIZE(CMenu::_SaveEmu) - 1u);
	u8 gameEmuMode = emulate_mode;
	if(emulate_mode == 0)// default then use global
		emulate_mode = min(max(0, m_cfg.getInt(WII_DOMAIN, "save_emulation", 0)), (int)ARRAY_SIZE(CMenu::_GlobalSaveEmu) - 1);
	else
		emulate_mode--;
	if(appBoot || (vsdWanted && emulate_mode == 0))
	{
		emulate_mode = 2;// virtual SD requires NAND emulation on USB (Full)
		gameEmuMode = 3;
	}
		
	int savesEmuPart = -1;// the saves emuNAND's partition, for the virtual SD card
	if(emulate_mode && !dvd)
	{
		int emuPart = _FindEmuPart(SAVES_NAND, true);
		savesEmuPart = emuPart;
		if(emuPart < 0)//if savepartition is unusable
		{
			_hideWaitMessage();
			_error(_t("errgame13", L"EmuNAND for gamesave not found! Using real NAND."));
			emulate_mode = 0;
			_showWaitMessage();
		}
		else // partition is good so now check if save exists on savesnand
		{
			bool need_config = false;
			bool need_miis = false;
			const char *emuPath = NandHandle.Get_NandPath();
			
			char basepath[MAX_FAT_PATH];
			snprintf(basepath, sizeof(basepath), "%s:%s", DeviceName[emuPart], emuPath);
			
			char testpath[strlen(basepath) + 42];
			
			// does not check to see if actual tmd exist just if the folder exist
			if(!_checkSave(id, SAVES_NAND))//if save is not on saves emunand
			{
				/* still use savesnand to create a new save on the savesnand */
				/* make savesnand folders in case they don't already exist */
				NandHandle.CreatePath("%s/import", basepath);
				NandHandle.CreatePath("%s/meta", basepath);
				NandHandle.CreatePath("%s/shared1", basepath);
				NandHandle.CreatePath("%s/shared2", basepath);
				NandHandle.CreatePath("%s/sys", basepath);
				NandHandle.CreatePath("%s/title", basepath);
				NandHandle.CreatePath("%s/ticket", basepath);
				NandHandle.CreatePath("%s/tmp", basepath);
				NandHandle.CreateTitleTMD(hdr);//setup emunand for wii gamesave
			}
			else
				NandHandle.CreateTitleTMD(hdr);// its title.tmd, if only the save was put there (menu_saves.cpp)
			/* check if saves emulation is set to full per this game in case the global default is not full */
			if(gameEmuMode == 3)// if is then we need to make sure the savesnand contains mii's and config files
			{
				//check config files
				snprintf(testpath, sizeof(testpath), "%s/shared2/sys/SYSCONF", basepath);
				if(!fsop_FileExist(testpath))
					need_config = true;
				snprintf(testpath, sizeof(testpath), "%s/title/00000001/00000002/data/setting.txt", basepath);
				if(!fsop_FileExist(testpath))
					need_config = true;
				// Check Mii's
				snprintf(testpath, sizeof(testpath), "%s/shared2/menu/FaceLib/RFL_DB.dat", basepath);
				if(!fsop_FileExist(testpath))
					need_miis = true;
					
				NandHandle.PreNandCfg(need_miis, need_config);//copy to emunand if needed
			}
			if(appBoot)
			{
				/* the selected saves emuNAND's controllers, settings and Miis, as they are now */
				static const char *shared[] = { "/shared2/sys/SYSCONF", "/title/00000001/00000002/data/setting.txt", "/shared2/menu/FaceLib/RFL_DB.dat" };
				string from = _savesNandRoot();
				for(u32 i = 0; i < ARRAY_SIZE(shared) && !from.empty(); ++i)
				{
					string file = from + shared[i];
					if(fsop_FileExist(file.c_str()) && !fsop_CopyFile(file.c_str(), sfmt("%s%s", basepath, shared[i]).c_str(), NULL, NULL))
						gprintf("Game app NAND: %s not copied\n", shared[i]);
				}
			}
		}
	}
	else
		emulate_mode = 0;//sets to off if we are launching a DVD game

	// this is a temporary region change of real nand(rn) if 'tempregionrn' is set true.
	// added by overjoy but he never added a gamesettings option. must be set by editing wiiflow_lite.ini.
	// when gamesave emulation set to full it doesn't use real nand, only full emunand emulation.
	// if I understand this, the real nand configs are changed in memory here.
	// and the games dol is patched in the external booter to stop it from changing the config files.
	// honestly though i don't understand the need for this.
	bool patchregion = false;
	if(emulate_mode <= 1 && m_cfg.getBool("GENERAL", "tempregionrn", false))
	{
		gprintf("Temp region change applied\n");
		// change real nand region to game ID[3] region. is reset when you turn wii off.
		patchregion = NandHandle.Do_Region_Change(id, true);
	}
	
	/* save and close config files */
	m_gcfg1.save(true);
	m_gcfg2.save(true);
	m_cfg.save(true);

	/* load external booter bin files */
	if(ExternalBooter_LoadBins(m_binsDir.c_str()) == false)
	{
		_error(_t("errgame16", L"Missing ext_loader.bin or ext_booter.bin!"));
		return;
	}

	/* how a DS4 starts this game (fakemote's launch hint, on the real NAND: NAND emulation isn't
	   on yet); the cIOS reads it as it starts, so it is reloaded for a hint */
	NandHandle.Init_ISFS();
	FakemoteMaps savedMaps;
	_savedWiiMaps(hdr, savedMaps);
	bool fakemoteHint = FakemoteHint_ForGame(id.c_str(), savedMaps);

	/* load selected cIOS if necessary */
	if(!dvd)
	{
		if(_loadGameIOS(gameIOS, userIOS, id.c_str(), false, fakemoteHint) == LOAD_IOS_FAILED)
		{
			/* error message already shown */
			return;
		}
	}
	else if(fakemoteHint)
		reloadIOS(CurrentIOS.Version, true);

	/* handle frag_list for .wbfs files only. Before NAND emulation is enabled: on an SD emuNAND the cIOS
	   then holds the SD, WiiFlow can't mount it again, and a game on the SD would have no fragment list */
	bool wbfs_partition = false;
	if(!dvd)
	{
		DeviceHandle.OpenWBFS(currentPartition);
		wbfs_partition = (DeviceHandle.GetFSType(currentPartition) == PART_FS_WBFS);// if USB device formatted to WBFS
		/* if not WBFS formatted get fragmented list. */
		/* if SD card (currentPartition == 0) set sector size to 512 (0x200) */
		if(emulate_mode)
			_launchTrace(false, "fragment list next (partition %d, wbfs %d)\n", currentPartition, wbfs_partition);
		if(!wbfs_partition && get_frag_list((u8 *)id.c_str(), (char*)path.c_str(), currentPartition == 0 ? 0x200 : USBStorage2_GetSectorSize()) < 0)
		{
			if(emulate_mode)
				_launchTrace(false, "fragment list FAILED\n");
			Sys_Exit();// failed to get frag list
		}
		WBFS_Close();
		if(emulate_mode)
			_launchTrace(false, "fragment list done\n");
	}

	/* virtual SD card for this game: only with a d2x cIOS and the saves emuNAND on USB, image on the same partition */
	int vsdRuns = 0;// 0: not set for this game; -8: set, but no d2x cIOS or no NAND emulation
	if(vsdWanted && !(emulate_mode && CurrentIOS.Type == IOS_TYPE_D2X))
		vsdRuns = -8;
	else if(vsdWanted)
	{
		bool samePart = savesEmuPart > SD && strncasecmp(vsdDir.c_str(), DeviceName[savesEmuPart], strlen(DeviceName[savesEmuPart])) == 0
			&& vsdDir.c_str()[strlen(DeviceName[savesEmuPart])] == ':';
		if(!samePart)
			vsdRuns = -7;
		else
			vsdRuns = _prepareVirtualSd(vsdDir.c_str(), vsdWrites);
		gprintf("Virtual SD card %s for %s: %d run(s)%s\n", vsdDir.c_str(), id.c_str(), vsdRuns, vsdRuns < 0 ? " (not used)" : "");
		_launchTrace(false, "virtual SD card %s: %d run(s)\n", vsdDir.c_str(), vsdRuns);
	}
	if(appBoot && vsdRuns <= 0)// without its card the game would use the real one with its image
	{
		_error(wfmt(L"Virtual SD card %s: %d", vsdDir.c_str(), vsdRuns));
		return;
	}
	
	/* if d2x cios patch returnto and enable emu nand */
	/* hermes cios can be used for wii games but does not have nand emulation support */
	/* waninkoko cios have some nand emulation support */
	if(CurrentIOS.Type == IOS_TYPE_D2X)
	{
		if(returnTo != 0 && !m_directLaunch && D2X_PatchReturnTo(returnTo) >= 0)
			memset(&returnTo, 0, sizeof(u32));//Already patched - no need for giantpune patch in external booter
		
		if(emulate_mode)
		{
			/* Enable our Emu NAND */
			MusicPlayer.CloseSoundscape();// its file is on the drive
			DeviceHandle.UnMountAll();
			if(emulate_mode == 2)
				NandHandle.Set_FullMode(true);
			else
				NandHandle.Set_FullMode(false);
			s32 emuRet = NandHandle.Enable_Emu();
			_launchTrace(true, "%s: Enable_Emu(%s, full %d) = %d\n", id.c_str(), NandHandle.Get_NandPath(), emulate_mode == 2, emuRet);
			/* in the emuNAND's trace too (the line before emulation went to the real NAND's tmp) */
			if(vsdWanted)
				_launchTrace(false, "virtual SD card %s: %d run(s), cIOS answer %d\n", vsdDir.c_str(),
					vsdRuns, vsdRuns > 0 ? NandHandle.Get_SdImageResult() : 0);
			if(emuRet < 0)
			{
				NandHandle.Disable_Emu();
				/* the SD back, so this is in wiiflow.log (what was logged since UnMountAll too) */
				DeviceHandle.MountAll();
				gprintf("Saves emuNAND %s (full mode %d) couldn't be enabled: %d\n", NandHandle.Get_NandPath(), emulate_mode == 2, emuRet);
				_error(_t("errgame6", L"Enabling emu after reload failed!"));
				Sys_Exit();
			}
			/* an emuNAND on the SD, or a virtual SD card: the cIOS holds/redirects the SD slot now
			   (mounting SD via /dev/sdio/sdhc deadlocks ehci-module <-> fat-module when virtual SD is active),
			   so only the USB drives; nothing from here on needs the SD */
			if(savesEmuPart == SD || vsdRuns > 0)
				DeviceHandle.MountAllUSB(4);
			else
				DeviceHandle.MountAll();
			_launchTrace(false, "devices remounted: sd %d usb1 %d\n", DeviceHandle.IsInserted(SD), DeviceHandle.IsInserted(USB1));
			gprintf("Saves emuNAND %s enabled (full mode %d)\n", NandHandle.Get_NandPath(), emulate_mode == 2);
		}
	}
	
	/* no more error msgs - clear btns and snds  and stop wait animation */
	cleanup();

	/* move cheats for external booter */
	if(cheatFile != NULL)
	{
		ocarina_load_code(cheatFile, cheatSize);
		MEM2_free(cheatFile);
	}
	
	/* move gameconfig for external booter */
	if(gameconfig != NULL)
	{
		app_gameconfig_load(id.c_str(), gameconfig, gameconfigSize);
		MEM2_free(gameconfig);
	}
	
	/* if on a wiiu set its widescreen to users choice */
	if(wiiuWidescreen > 0 && IsOnWiiU())
	{
		write32(0xd8006a0, wiiuWidescreen == 2 ? 0x30000004 : 0x30000002);
		mask32(0xd8006a8, 0, 2);
	}
	
	ExternalBooter_WiiGameSetup(wbfs_partition, dvd, patchregion, JustDanceGame, id.c_str());
	if(emulate_mode)
	{
		ExternalBooter_SetTrace(Log_Enabled());
		_launchTrace(false, "external booter next\n");
	}
	WiiFlow_ExternalBooter(videoMode, vipatch, countryPatch, patchVidMode, aspectRatio, private_server, server_addr.c_str(), 
							videoWidth, fix480p, deflicker, returnTo, TYPE_WII_GAME, use_led);

	Sys_Exit();
}
