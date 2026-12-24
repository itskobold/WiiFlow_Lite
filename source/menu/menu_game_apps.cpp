/* Game apps: homebrew launchers that play one Wii game, listed with the Wii games.

   Project+ is the example: its Homebrew Channel app (apps/project+) loads Super Smash Bros. Brawl
   from the disc or USB itself, with its own codes. Each listed Wii game whose ID starts with an
   app's ID gets one more entry, next to the game: a copy of the game's header, so the banner and
   game info are the game's, marked with settings[0] = GAME_APP_MAGIC and settings[1] = index in
   m_gameApps. Launching it starts the app's boot.dol (or boot.elf) with its meta.xml arguments,
   exactly as the Homebrew Channel would. "{game}" in an argument becomes the path of the game's
   image, for a launcher that can use it instead of the disc: CTGP-R's takes disc={game}.

   [WII] game_apps lists them: "folder:ID[:title]|...", default "project+:RSBE01:Project+".
   The folder is looked for under apps/ on every device; the title defaults to the folder name.
   An app's own cover is "<ID6>_<folder>.png" in the box or front cover folder; without one the
   entry shows its game's cover. [WII] game_apps= (empty) lists none.

   WiiFlow can start the game with an app's codes itself, without the app: [APP_<FOLDER>] (upper case)
   codes=<folder with <ID6>.gct and gc.txt>. The app's files are then on a virtual SD card, in
   virtual_sd_dir on the saves emuNAND's drive, so the game (its image on the real card) and the mod
   don't share the SD slot. That needs NAND emulation: nand=<name> is an emuNAND of its own next to
   the saves one, so the plain game's save stays apart.

   Settings: an app WiiFlow starts itself has the game's loader settings, under its own key
   ("<ID6>_<folder>", _gameKeys). They don't reach a homebrew app; CTGP-R's page (_configCtgpr)
   changes some of its own instead, in its ctgpr/config.ini. */
#include <string.h>
#include <strings.h>

#include "menu.hpp"
#include "types.h"
#include "channel/nand.hpp"
#include "channel/fakemote_hint.hpp"

#define GAME_APPS_DEFAULT	"project+:RSBE01:Project+"

/* The app's boot file on the first device that has it, or "" */
static string findAppBoot(const string &folder)
{
	for(u8 d = SD; d < MAXDEVICES; ++d)
	{
		if(!DeviceHandle.IsInserted(d))
			continue;
		const char *names[] = { "boot.dol", "boot.elf" };
		for(u8 n = 0; n < 2; ++n)
		{
			string path = sfmt("%s:/apps/%s/%s", DeviceName[d], folder.c_str(), names[n]);
			if(fsop_FileExist(path.c_str()))
				return path;
		}
	}
	return string();
}

void CMenu::_addGameApps(size_t firstGame)
{
	size_t lastGame = m_gameList.size();
	if(lastGame == firstGame)
		return;
	vector<string> list = stringToVector(m_cfg.getString(WII_DOMAIN, "game_apps", GAME_APPS_DEFAULT), '|');
	size_t firstApp = m_gameApps.size();
	for(size_t i = 0; i < list.size(); ++i)
	{
		vector<string> parts = stringToVector(list[i], ':');
		if(parts.size() < 2 || parts[0].empty() || parts[1].empty() || parts[1].size() > 6)
			continue;
		GameAppEntry app;
		app.folder = parts[0];
		app.id = parts[1];
		app.title = parts.size() > 2 && !parts[2].empty() ? parts[2] : parts[0];
		m_gameApps.push_back(app);
	}

	u32 added = 0;
	for(size_t a = firstApp; a < m_gameApps.size(); ++a)
	{
		const GameAppEntry &app = m_gameApps[a];
		if(findAppBoot(app.folder).empty())
			continue;// not installed: no entry
		for(size_t g = firstGame; g < lastGame; ++g)
		{
			const dir_discHdr &game = m_gameList[g];
			if(game.type != TYPE_WII_GAME || game.settings[0] == RIIV_MOD_MAGIC || game.settings[0] == GAME_APP_MAGIC
				|| strncasecmp(game.id, app.id.c_str(), app.id.size()) != 0)
				continue;
			dir_discHdr entry = game;
			entry.settings[0] = GAME_APP_MAGIC;
			entry.settings[1] = a;
			memset(entry.title, 0, sizeof(entry.title));
			for(size_t c = 0; c < app.title.size() && c + 1 < sizeof(entry.title) / sizeof(entry.title[0]); ++c)
				entry.title[c] = (unsigned char)app.title[c];
			entry.index = m_gameList.size();
			m_gameList.push_back(entry);
			added++;
			break;// one entry per app, even with the game listed twice
		}
	}
	if(added > 0)
		gprintf("Game apps: %u entries\n", added);
}

const CMenu::GameAppEntry *CMenu::_gameApp(const dir_discHdr *hdr)
{
	if(hdr == NULL || hdr->type != TYPE_WII_GAME || hdr->settings[0] != GAME_APP_MAGIC || hdr->settings[1] >= m_gameApps.size())
		return NULL;
	return &m_gameApps[hdr->settings[1]];
}

/* The folder of the codes WiiFlow starts this app's game with, or "": it starts the app */
string CMenu::_gameAppCodes(const GameAppEntry *app)
{
	if(app == NULL)
		return string();
	string section = "APP_" + upperCase(app->folder);
	return m_cfg.has(section, "codes") ? m_cfg.getString(section, "codes") : string();
}

/* the name of the emuNAND it plays from then */
string CMenu::_gameAppNand(const dir_discHdr *hdr)
{
	return m_cfg.getString("APP_" + upperCase(_gameApp(hdr)->folder), "nand", lowerCase(string(hdr->id, 4)) + "app");
}

/* "<ID6>_<folder>" when that art exists, else NULL: the game's cover */
const char *CMenu::_gameAppCoverName(const dir_discHdr *hdr)
{
	const GameAppEntry *app = _gameApp(hdr);
	if(app == NULL)
		return NULL;
	const char *name = fmt("%.6s_%s", hdr->id, app->folder.c_str());
	if(fsop_FileExist(fmt("%s/%s.png", m_boxPicDir.c_str(), name)) || fsop_FileExist(fmt("%s/%s.png", m_picDir.c_str(), name)))
		return name;
	return NULL;
}

/* _gameAppCoverName for the cover loader thread: no shared fmt() buffers */
bool CMenu::_gameAppCoverNameBuf(const dir_discHdr *hdr, char *buf, size_t size)
{
	const GameAppEntry *app = _gameApp(hdr);
	if(app == NULL)
		return false;
	snprintf(buf, size, "%.6s_%s", hdr->id, app->folder.c_str());
	char path[MAX_FAT_PATH];
	snprintf(path, sizeof(path), "%s/%s.png", m_boxPicDir.c_str(), buf);
	if(fsop_FileExist(path))
		return true;
	snprintf(path, sizeof(path), "%s/%s.png", m_picDir.c_str(), buf);
	return fsop_FileExist(path);
}

/* Can this entry be started? Shows why not. boot (may be NULL) gets the app's boot file. */
bool CMenu::_gameAppReady(const dir_discHdr *hdr, string *boot)
{
	const GameAppEntry *app = _gameApp(hdr);
	string path = app == NULL ? string() : findAppBoot(app->folder);
	if(path.empty())
	{
		_error(wfmt(_fmt("errgapp1", L"App not found! Put it in apps/%s."), app == NULL ? "" : app->folder.c_str()));
		return false;
	}
	if(boot != NULL)
		*boot = path;
	return true;
}

/* CTGP-R's settings file, on the device its app is on, or "" (CTGP-R writes it as it first starts) */
string CMenu::_ctgprConfigFile(const GameAppEntry *app)
{
	string boot = app == NULL ? string() : findAppBoot(app->folder);
	if(boot.empty())
		return string();
	string path = boot.substr(0, boot.find(':')) + ":/ctgpr/config.ini";
	return fsop_FileExist(path.c_str()) ? path : string();
}

/* Where the value of [section] key is in an ini file's text: false if it isn't there. Not
   Config, which would drop the file's comments and order. */
static bool findIniValue(const string &text, const char *section, const char *key, size_t &from, size_t &len)
{
	bool in = false;
	for(size_t pos = 0; pos < text.size(); )
	{
		size_t end = text.find_first_of("\r\n", pos);
		if(end == string::npos)
			end = text.size();
		string line = text.substr(pos, end - pos);
		size_t eq = line.find('=');
		if(!line.empty() && line[0] == '[')
			in = line.compare(1, line.find(']') - 1, section) == 0;
		else if(in && eq != string::npos && line[0] != '#')
		{
			size_t keyEnd = line.find_last_not_of(" \t", eq == 0 ? 0 : eq - 1);
			if(keyEnd != string::npos && line.compare(0, keyEnd + 1, key) == 0)
			{
				size_t val = line.find_first_not_of(" \t", eq + 1);
				if(val == string::npos)
					return false;
				from = pos + val;
				len = line.find_last_not_of(" \t") + 1 - val;
				return true;
			}
		}
		pos = end + 1;
	}
	return false;
}

static string iniValue(const string &text, const char *section, const char *key)
{
	size_t from, len;
	return findIniValue(text, section, key, from, len) ? text.substr(from, len) : string();
}

static const struct { const char *section, *key; } ctgprSwitches[] = {
	{ "ctgpr", "remove_deflicker_480p" },
	{ "ctgpr", "remove_glow_blur" },
};
/* video_mode's values, and the names WiiFlow has for them */
static const struct { const char *val, *id; const wchar_t *text; } ctgprVideo[] = {
	{ "-1", "viddef", L"Default" },
	{ "0", "vidntsc", L"NTSC" },
	{ "1", "vidp50", L"PAL 50Hz" },
	{ "5", "vidp60", L"PAL 60Hz" },
};

static u8 ctgprVideoIndex(const string &conf)
{
	string val = iniValue(conf, "video", "video_mode");
	for(u8 i = 0; i < ARRAY_SIZE(ctgprVideo); ++i)
		if(val == ctgprVideo[i].val)
			return i;
	return 0;
}

void CMenu::_showConfigCtgpr(const string &conf, const GameKeys &keys)
{
	_setBg("GAME_SETTINGS/BG");
	_hideConfigButtons();
	for(u8 i = 0; i < ARRAY_SIZE(m_gameSettingsLblUser); ++i)
		if(m_gameSettingsLblUser[i] != -1)
			m_btnMgr.show(m_gameSettingsLblUser[i]);
	m_btnMgr.setText(m_gameSettingsLblTitle, _t("cfgg1", L"Settings"));
	m_btnMgr.show(m_gameSettingsLblTitle);
	m_btnMgr.show(m_gameSettingsBtnBack);

	m_btnMgr.setText(m_configLbl1, _t("cfgg58", L"Adult only"));
	m_btnMgr.setText(m_configBtn1, m_gcfg1.has(keys.adult(), keys.key) && m_gcfg1.testOptBool(keys.adult(), keys.key, false) ? _t("yes", L"Yes") : _t("no", L"No"));
	m_btnMgr.show(m_configLbl1);
	m_btnMgr.show(m_configBtn1);

	/* only what this version of CTGP-R has in its file */
	if(!iniValue(conf, "video", "video_mode").empty())
	{
		u8 v = ctgprVideoIndex(conf);
		m_btnMgr.setText(m_configLbl2, _t("cfgg2", L"Video mode"));
		m_btnMgr.setText(m_configLbl2Val, _t(ctgprVideo[v].id, ctgprVideo[v].text));
		m_btnMgr.show(m_configLbl2);
		m_btnMgr.show(m_configLbl2Val);
		m_btnMgr.show(m_configBtn2M);
		m_btnMgr.show(m_configBtn2P);
	}
	const s16 lbls[] = { m_configLbl3, m_configLbl4 }, btns[] = { m_configBtn3, m_configBtn4 };
	m_btnMgr.setText(m_configLbl3, _t("cfgctgpr1", L"Remove 480p deflicker"));
	m_btnMgr.setText(m_configLbl4, _t("cfgctgpr2", L"Remove glow blur"));
	for(u8 i = 0; i < ARRAY_SIZE(ctgprSwitches); ++i)
	{
		string val = iniValue(conf, ctgprSwitches[i].section, ctgprSwitches[i].key);
		if(val.empty())
			continue;
		m_btnMgr.setText(btns[i], val == "yes" ? _t("yes", L"Yes") : _t("no", L"No"));
		m_btnMgr.show(lbls[i]);
		m_btnMgr.show(btns[i]);
	}
}

/* CTGP-R's settings: some of its own, saved to its file as the page is left */
void CMenu::_configCtgpr(const dir_discHdr *hdr)
{
	GameKeys keys;
	_gameKeys(hdr, keys);
	const string file = _ctgprConfigFile(_gameApp(hdr));
	string conf;
	if(!file.empty())
	{
		u32 size = 0;
		u8 *data = fsop_ReadFile(file.c_str(), &size);
		if(data != NULL)
		{
			conf.assign((const char *)data, size);
			free(data);
		}
	}
	const string before = conf;
	size_t from, len;
	_showConfigCtgpr(conf, keys);
	while(!m_exit)
	{
		_mainLoopCommon();
		if(BTN_B_PRESSED)
		{
			_shortcutClick();
			break;
		}
		else if(BTN_HOME_PRESSED)// the Home menu on top of this one
		{
			_shortcutClick();
			_hideConfigGame();
			if(_homeFromMenu())
				break;
			_showConfigCtgpr(conf, keys);
		}
		else if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(m_gameSettingsBtnBack))
				break;
			if(m_btnMgr.selected(m_configBtn1))
			{
				if(m_gcfg1.has(keys.adult(), keys.key) && m_gcfg1.testOptBool(keys.adult(), keys.key, false))
					m_gcfg1.remove(keys.adult(), keys.key);
				else
					m_gcfg1.setBool(keys.adult(), keys.key, true);
			}
			else if(m_btnMgr.selected(m_configBtn2M) || m_btnMgr.selected(m_configBtn2P))
			{
				const u8 n = ARRAY_SIZE(ctgprVideo);
				u8 v = (ctgprVideoIndex(conf) + (m_btnMgr.selected(m_configBtn2P) ? 1 : n - 1)) % n;
				if(findIniValue(conf, "video", "video_mode", from, len))
					conf.replace(from, len, ctgprVideo[v].val);
			}
			else if(m_btnMgr.selected(m_configBtn3) || m_btnMgr.selected(m_configBtn4))
			{
				u8 i = m_btnMgr.selected(m_configBtn3) ? 0 : 1;
				if(findIniValue(conf, ctgprSwitches[i].section, ctgprSwitches[i].key, from, len))
					conf.replace(from, len, conf.compare(from, len, "yes") == 0 ? "no" : "yes");
			}
			else
				continue;
			_showConfigCtgpr(conf, keys);
		}
	}
	_hideConfigGame();
	if(conf != before && !fsop_WriteFile(file.c_str(), conf.data(), conf.size()))
		_error(wfmt(_fmt("errgapp3", L"Couldn't save %s"), file.c_str()));
}

/* CTGP-R (the ctgpr-msc fork) logs into ctgpr-disc.log on the SD card if the file is there, up to its size */
static void ctgprLog(bool enable)
{
	const char *path = "sd:/ctgpr-disc.log";
	if(!enable)
		fsop_deleteFile(path);
	else if(!fsop_FileExist(path))
	{
		string blank(256 * 1024, ' ');
		fsop_WriteFile(path, blank.data(), blank.size());
	}
}

/* Called from _launch with the menus already shut down: does not return when it works. */
void CMenu::_launchGameApp(dir_discHdr *hdr)
{
	string boot;
	if(!_gameAppReady(hdr, &boot))
		return;
	m_appCodes = _gameAppCodes(_gameApp(hdr));
	if(!m_appCodes.empty())
	{
		string section = "APP_" + upperCase(_gameApp(hdr)->folder);
		m_appCard = m_cfg.getString(section, "virtual_sd_dir");
		m_appNand = _gameAppNand(hdr);
		gprintf("Game app: codes %s, SD card %s, NAND %s\n", m_appCodes.c_str(), m_appCard.c_str(), m_appNand.c_str());
		_launchWii(hdr, false);
		return;
	}
	vector<string> arguments = _getMetaXML(boot.c_str());
	const string placeholder("{game}");
	for(size_t i = 0; i < arguments.size(); ++i)
	{
		size_t pos = arguments[i].find(placeholder);
		if(pos != string::npos)
			arguments[i].replace(pos, placeholder.size(), hdr->path);
	}
	gprintf("Game app: %s for %.6s\n", boot.c_str(), hdr->id);
	ctgprLog(Log_Enabled());
	/* a DS4 starts the game the app boots the way it starts that game (fakemote's launch hint) */
	NandHandle.Init_ISFS();
	FakemoteMaps maps;
	_savedWiiMaps(hdr, maps);
	FakemoteHint_ForGame(hdr->id, maps);
	_launchHomebrew(boot.c_str(), arguments, true);
}
