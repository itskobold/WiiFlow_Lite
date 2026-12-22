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
   the saves one, so the plain game's save stays apart. */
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
		m_appNand = m_cfg.getString(section, "nand", lowerCase(string(hdr->id, 4)) + "app");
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
	/* a DS4 starts the game the app boots the way it starts that game (fakemote's launch hint) */
	NandHandle.Init_ISFS();
	FakemoteHint_ForGame(hdr->id);
	_launchHomebrew(boot.c_str(), arguments, true);
}
