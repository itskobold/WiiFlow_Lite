/* What runs around starting WiiFlow and starting a game: the USB drive it needs, the welcome
   message of the very first start, and the disc in the drive (a Wii or GameCube game, a
   DVD-Video for the DVD player, or neither). */

#include <malloc.h>
#include <string.h>
#include <ogc/lwp_watchdog.h>
#include "menu.hpp"
#include "devicemounter/usbstorage.h"
#include "loader/disc.h"
#include "loader/wdvd.h"
#include "loader/sys.h"
#include "fileOps/fileOps.h"

extern s16 m_errorLblMessage;
extern s16 m_welcomeLblPage;
extern s16 m_welcomeLblHint;
extern s16 m_errorLblIcon;

/* ------------------------------------------------------------------ the USB drive */

/* The drive is there and answers: a mounted partition alone doesn't say so, it stays mounted
   after the drive is pulled out. A drive found gone has its partitions unmounted; remount then
   looks for it again (plugged back in, or in for the first time). */
bool CMenu::_usbDrivePresent(bool remount)
{
	if(isWiiVC)
		return true;// no USB drive there
	if(DeviceHandle.IsInserted(USB1))
	{
		static u8 sector[4096] ATTRIBUTE_ALIGN(32);// a sector of any drive (512 or 4096 bytes)
		const DISC_INTERFACE *usb = DeviceHandle.GetUSBInterface();
		if(usb->isInserted() && usb->readSectors(0, 1, sector))
			return true;
		gprintf("USB drive gone: unmounting it\n");
		MusicPlayer.CloseSoundscape();// its file is on the drive
		DeviceHandle.UnMountAllUSB();
		USBStorage2_Deinit();
	}
	if(!remount)
		return false;
	DeviceHandle.SetMountUSB(true);
	DeviceHandle.MountAllUSB(2);
	if(!DeviceHandle.IsInserted(USB1))
		return false;
	MusicPlayer.SetSoundscape(_soundscapePath().c_str());// again, if it stopped with the drive
	return true;
}

/* WiiFlow needs its USB drive (saves, themes, games): while it isn't there, say so and look for
   it again each time A is pressed. backAllowed: B (or Home) gives up, as a game's start can;
   WiiFlow's own start can't. True once the drive is there. */
bool CMenu::_requireUsb(bool backAllowed)
{
	if(_usbDrivePresent(true))
		return true;
	SetupInput();
	_hideWaitMessage();
	wstringEx msg = _t("usbreq1", L"The USB drive isn't connected.\n\nConnect it, then press A to try again.");
	if(backAllowed)
	{
		msg.append(L"\n");
		msg.append(_t("usbreq2", L"B: back"));
	}
	m_btnMgr.setText(m_errorLblMessage, msg);
	_showError();
	gprintf("USB drive needed: waiting for it\n");
	bool found = false;
	while(!m_exit)
	{
		_mainLoopCommon();
		if(BTN_A_PRESSED)
		{
			_shortcutClick();
			m_btnMgr.setText(m_errorLblMessage, _t("usbreq3", L"Looking for the USB drive..."));
			for(int i = 0; i < 3; ++i)// shown before the search holds the screen
				_mainLoopCommon();
			if(_usbDrivePresent(true))
			{
				found = true;
				break;
			}
			m_btnMgr.setText(m_errorLblMessage, msg);
		}
		else if(backAllowed && (BTN_B_PRESSED || BTN_HOME_PRESSED))
		{
			_shortcutClick();
			break;
		}
	}
	_hideError(false);
	return found;
}

/* ------------------------------------------------------------------ the welcome message */

/* <themes folder>/message.txt as pages: \n (or a line break) a new line, \p (or \f) a new
   page, \t a tab (4 spaces), \\ a backslash. Empty pages are left out. */
static vector<wstringEx> welcomePages(const char *path)
{
	vector<wstringEx> pages;
	u32 size = 0;
	u8 *buf = fsop_ReadFile(path, &size);
	if(buf == NULL)
		return pages;
	string text((const char *)buf, size);
	MEM2_free(buf);
	if(text.compare(0, 3, "\xEF\xBB\xBF") == 0)// a UTF-8 byte order mark
		text.erase(0, 3);
	vector<string> raw(1);
	for(size_t i = 0; i < text.size(); ++i)
	{
		char c = text[i];
		if(c == '\r')
			continue;
		if(c == '\f')
		{
			raw.push_back(string());
			continue;
		}
		if(c == '\\' && i + 1 < text.size())
		{
			char e = text[i + 1];
			if(e == 'n') { raw.back() += '\n'; ++i; continue; }
			if(e == 'p' || e == 'f') { raw.push_back(string()); ++i; continue; }
			if(e == 't') { raw.back() += "    "; ++i; continue; }
			if(e == '\\') { raw.back() += '\\'; ++i; continue; }
		}
		raw.back() += c;
	}
	for(size_t p = 0; p < raw.size(); ++p)
	{
		string &s = raw[p];
		size_t a = s.find_first_not_of(" \n\t");
		if(a == string::npos)
			continue;
		size_t b = s.find_last_not_of(" \n\t");
		wstringEx page;
		page.fromUTF8(s.substr(a, b - a + 1));
		pages.push_back(page);
	}
	return pages;
}

/* The welcome message, on the very first start only ([GENERAL] welcome_shown, which the
   settings' "Restore welcome message" clears): A the next page (closing it on the last), B the
   page before. The text is the user's message.txt in the themes folder (dir_themes_lite); without
   one, a one-line welcome of WiiFlow's own. It's private: never log it. */
void CMenu::_welcome(void)
{
	if(m_cfg.getBool("GENERAL", "welcome_shown", false))
		return;
	vector<wstringEx> pages = welcomePages(fmt("%s/message.txt", m_themeDir.c_str()));
	if(pages.empty())// no message.txt (or an empty one): a short one of WiiFlow's own
		pages.push_back(_t("welcome0", L"Welcome to WiiFlow Lite!"));
	SetupInput();
	_hideWaitMessage();
	_setBg("WELCOME/BG", "ERROR/BG");
	m_btnMgr.show(m_errorLblMessage);
	m_btnMgr.show(m_welcomeLblHint);
	if(pages.size() > 1)
		m_btnMgr.show(m_welcomeLblPage);
	size_t page = 0;
	bool update = true;
	while(!m_exit)
	{
		if(update)
		{
			wstringEx hint;
			if(page > 0)
			{
				hint.append(_t("welcome4", L"B: previous page"));
				hint.append(L" / ");
			}
			hint.append(page + 1 < pages.size() ? _t("welcome2", L"A: next page") : _t("welcome3", L"A: close"));
			m_btnMgr.setText(m_errorLblMessage, pages[page]);
			m_btnMgr.setText(m_welcomeLblHint, hint);
			if(pages.size() > 1)
				m_btnMgr.setText(m_welcomeLblPage, wfmt(_fmt("welcome1", L"Page %i of %i"), (int)page + 1, (int)pages.size()));
			update = false;
		}
		_mainLoopCommon();
		if(BTN_A_PRESSED)
		{
			_shortcutClick();
			if(page + 1 >= pages.size())
				break;
			++page;
			update = true;
		}
		else if(BTN_B_PRESSED && page > 0)
		{
			_shortcutClick();
			--page;
			update = true;
		}
	}
	m_btnMgr.hide(m_errorLblMessage);
	m_btnMgr.hide(m_welcomeLblPage);
	m_btnMgr.hide(m_welcomeLblHint);
	if(!m_exit)
	{
		m_cfg.setBool("GENERAL", "welcome_shown", true);
		m_cfg.save();
	}
}

/* ------------------------------------------------------------------ the disc in the drive */

#define DVD_SECTOR 2048

static bool dvdRead(u8 *buf, u32 sector, u32 count)
{
	return WDVD_UnencryptedRead(buf, count * DVD_SECTOR, (u64)sector * DVD_SECTOR) == 0;
}

/* A DVD-Video: an ISO 9660 file system (the UDF bridge every DVD-Video has) with a VIDEO_TS
   folder at its top. Read through the cIOS's DVD mode, which a disc that isn't a Wii or
   GameCube disc is read in. */
static bool discIsDvdVideo(void)
{
	u8 *buf = (u8 *)memalign(32, 32 * DVD_SECTOR);
	if(buf == NULL)
		return false;
	bool video = false;
	u32 rootLba = 0, rootLen = 0;
	/* the primary volume descriptor, among those from sector 16 */
	for(u32 s = 16; s < 32 && rootLba == 0; ++s)
	{
		if(!dvdRead(buf, s, 1) || memcmp(buf + 1, "CD001", 5) != 0)
			break;
		if(buf[0] == 255)
			break;// the set's terminator
		if(buf[0] == 1)
		{
			const u8 *root = buf + 156;// the root directory's record
			rootLba = root[2] | (root[3] << 8) | (root[4] << 16) | ((u32)root[5] << 24);
			rootLen = root[10] | (root[11] << 8) | (root[12] << 16) | ((u32)root[13] << 24);
		}
	}
	if(rootLba != 0 && rootLen != 0)
	{
		u32 secs = min((rootLen + DVD_SECTOR - 1) / DVD_SECTOR, 32u);
		if(dvdRead(buf, rootLba, secs))
		{
			u32 end = secs * DVD_SECTOR;
			for(u32 pos = 0; pos < end && !video;)
			{
				u8 len = buf[pos];
				if(len == 0)// the rest of this sector is empty
				{
					pos = (pos / DVD_SECTOR + 1) * DVD_SECTOR;
					continue;
				}
				if(pos + len > end || len < 34)
					break;
				u8 idLen = buf[pos + 32];
				const char *id = (const char *)buf + pos + 33;
				if((buf[pos + 25] & 2) != 0 && idLen >= 8 && strncasecmp(id, "VIDEO_TS", 8) == 0
					&& (idLen == 8 || id[8] == ';' || id[8] == '.'))
					video = true;
				pos += len;
			}
		}
	}
	free(buf);
	gprintf("Disc in the drive: %s\n", video ? "DVD-Video" : rootLba != 0 ? "a data disc" : "not ISO 9660");
	return video;
}

/* A preferred language for the DVD's sound or subtitles, as the player's argument */
static string dvdLanguage(Config &cfg, const char *key, const char *arg)
{
	string lang = cfg.getString("DVD", key, "en");
	return string(arg) + (lang.empty() ? "en" : lang);
}

/* Whatever starts the disc in the drive (the main menu's disc button, the source menu's Read
   Disc) comes here: a Wii or GameCube disc starts as it always has (the USB drive needed, as
   for any game), a DVD-Video plays in WiiFlow's DVD player, and any other disc is refused.
   configHeld: B held, the game's settings first. */
void CMenu::_launchDiscTray(bool configHeld)
{
	u64 pressed = gettime();
	u32 cover = 0;
	WDVD_GetCoverStatus(&cover);
	if(!(cover & 0x2))
	{
		_error(_t("main8", L"No disc in drive!"));
		return;
	}
	_showWaitMessage();
	TempLoadIOS();// switch to cIOS if using IOS58 and not in neek2o: its DVD mode reads any disc
	Disc_Open(false);// a disc that isn't a Wii or GameCube disc fails here, read in DVD mode then
	bool game = Disc_IsWii() == 0 || Disc_IsGC() == 0;
	if(game)
	{
		_hideWaitMessage();
		if(!_requireUsb(true))
			return;
		dir_discHdr hdr;
		memset(&hdr, 0, sizeof(dir_discHdr));
		memcpy(&hdr.id, "dvddvd", 6);// this must be set for neek2o
		_launchWii(&hdr, true, configHeld);
		_hideWaitMessage();// only back here if it didn't boot
		return;
	}
	if(discIsDvdVideo())
	{
		/* WiiFlow's own DVD player (resources/dvd_player), a program of its own beside the
		   booters: it is too big to be part of WiiFlow's. It returns to WiiFlow when done. */
		string player = fmt("%s/dvd_player.dol", m_binsDir.c_str());
		_hideWaitMessage();
		if(!fsop_FileExist(player.c_str()))
		{
			_error(_t("discdvd3", L"This is a DVD, but WiiFlow's DVD player is missing (bins/dvd_player.dol)."));
			return;
		}
		vector<string> args;
		args.push_back("warm=1");// the disc has just been read: the player takes it over as it spins
		string data = fmt("%s/dvd", m_cacheDir.c_str());// the discs' keys and the player's log
		fsop_MakeFolder(data.c_str());
		args.push_back("data=" + data);
		args.push_back(dvdLanguage(m_cfg, "audio_language", "alang="));
		args.push_back(dvdLanguage(m_cfg, "subtitle_language", "slang="));
		if(Log_Enabled())// logsync: line by line, finds a hang but slows the start
			args.push_back(m_cfg.getBool("DEBUG", "dvd_log_sync", false) ? "logsync=1" : "log=1");
		gprintf("DVD-Video: starting %s, %u ms after the button\n", player.c_str(),
			(u32)ticks_to_millisecs(gettime() - pressed));
		_launchHomebrew(player.c_str(), args);
		return;// only back here if it didn't start
	}
	_hideWaitMessage();
	_error(_t("discbad", L"This disc can't be played.\nOnly Wii and GameCube games and DVD-Video discs can."));
}
