/* Riivolution mods, launched through Friivolution.

   Every mod XML that Friivolution would load for one of the listed Wii games (FAT, on SD or the
   first USB partition) gets its own entry in the Wii list, next to the game itself. The entry is
   a copy of the game's header, so the cover, banner and game info are the game's; it is marked
   with settings[0] = RIIV_MOD_MAGIC and settings[1] = index in m_riivMods. Launching it starts
   Friivolution with a FRIIV_CFG (loader/FriivConfig.h) that boots that game with only that mod,
   and switches on its option number "Enabled ID" (per entry, default 0).

   [WII] riivolution_mods=no hides them; [WII] friivolution_dir (default apps/friivolution) is
   where Friivolution is looked for on each device. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "menu.hpp"
#include "types.h"
#include "channel/nand.hpp"
#include "channel/fakemote_hint.hpp"
#include "loader/FriivConfig.h"

#define RIIV_SETTINGS_DOMAIN	"RIIVOLUTION_MODS"
#define RIIV_XML_MAX_SIZE		(1024 * 1024)

/* Friivolution reads mods from these folders on each device it mounts. */
static const char *const riivDirs[] = { "riivolution", "apps/riivolution" };

static void utf8ToTitle(const string &in, wchar_t *out, size_t outLen)
{
	size_t o = 0;
	for(size_t i = 0; i < in.size() && o + 1 < outLen;)
	{
		unsigned char c = in[i];
		u32 cp;
		int extra;
		if(c < 0x80) { cp = c; extra = 0; }
		else if((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
		else if((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
		else if((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
		else { cp = c; extra = 0; }// not UTF-8: take the byte as Latin-1, as Friivolution does
		bool ok = i + extra < in.size();
		for(int k = 1; k <= extra && ok; ++k)
		{
			unsigned char cc = in[i + k];
			ok = (cc & 0xC0) == 0x80;
			cp = (cp << 6) | (cc & 0x3F);
		}
		if(!ok)
		{
			cp = c;
			extra = 0;
		}
		out[o++] = (wchar_t)cp;
		i += extra + 1;
	}
	out[o] = 0;
}

static bool endsWithXml(const char *name)
{
	size_t len = strlen(name);
	return len > 4 && strcasecmp(name + len - 4, ".xml") == 0;
}

/* sd:/... and usb1:/... are the devices Friivolution can boot an image from */
static bool riivGameDevice(const char *path, bool *usb, const char **below)
{
	if(strncmp(path, "sd:/", 4) == 0)
	{
		*usb = false;
		*below = path + 3;
		return true;
	}
	if(strncmp(path, "usb1:/", 6) == 0)
	{
		*usb = true;
		*below = path + 5;
		return true;
	}
	return false;
}

/* The disc header's ID6, disc number and version, from a .wbfs or .iso file */
static bool readDiscHeader(const char *path, u8 hdr[8])
{
	FILE *fp = fopen(path, "rb");
	if(fp == NULL)
		return false;
	bool ok = fseek(fp, strcasestr(path, ".wbfs") != NULL ? 512 : 0, SEEK_SET) == 0 && fread(hdr, 1, 8, fp) == 8;
	fclose(fp);
	return ok;
}

void CMenu::_addRiivolutionMods(size_t firstGame)
{
	size_t lastGame = m_gameList.size();
	if(lastGame == firstGame || !m_cfg.getBool(WII_DOMAIN, "riivolution_mods", true))
		return;

	/* read every listable mod XML once */
	size_t firstMod = m_riivMods.size();
	vector<string> seen;
	const u8 devices[] = { SD, USB1 };
	for(u8 d = 0; d < sizeof(devices); ++d)
	{
		if(!DeviceHandle.IsInserted(devices[d]) || DeviceHandle.GetFSType(devices[d]) != PART_FS_FAT)
			continue;
		for(u8 r = 0; r < sizeof(riivDirs) / sizeof(riivDirs[0]); ++r)
		{
			string dirPath = sfmt("%s:/%s", DeviceName[devices[d]], riivDirs[r]);
			DIR *dir = opendir(dirPath.c_str());
			if(dir == NULL)
				continue;
			struct dirent *ent;
			while((ent = readdir(dir)) != NULL)
			{
				if(ent->d_name[0] == '.' || !endsWithXml(ent->d_name))
					continue;// also skips macOS "._" files
				bool dup = false;
				for(size_t s = 0; s < seen.size() && !dup; ++s)
					dup = strcasecmp(seen[s].c_str(), ent->d_name) == 0;
				if(dup)
					continue;
				seen.push_back(ent->d_name);

				string filePath = sfmt("%s/%s", dirPath.c_str(), ent->d_name);
				u32 size = 0;
				fsop_GetFileSizeBytes(filePath.c_str(), &size);
				if(size == 0 || size > RIIV_XML_MAX_SIZE)
					continue;
				u8 *xml = fsop_ReadFile(filePath.c_str(), &size);
				if(xml == NULL)
					continue;
				RiivModEntry entry;
				entry.xml = ent->d_name;
				bool ok = riiv::Parse((const char *)xml, size, entry.mod) && riiv::Listable(entry.mod);
				MEM2_free(xml);
				if(ok)
					m_riivMods.push_back(entry);
				else
					gprintf("Riivolution: %s skipped (not a mod of one game)\n", filePath.c_str());
			}
			closedir(dir);
		}
	}
	if(m_riivMods.size() == firstMod)
		return;

	/* one entry per mod and game it applies to */
	vector<dir_discHdr> entries;
	vector<u32> perMod(m_riivMods.size(), 0);
	for(size_t g = firstGame; g < lastGame; ++g)
	{
		const dir_discHdr &game = m_gameList[g];
		bool usb;
		const char *below;
		if(game.type != TYPE_WII_GAME || game.settings[0] == RIIV_MOD_MAGIC || !riivGameDevice(game.path, &usb, &below))
			continue;
		bool haveHdr = false, readHdr = false;
		u8 hdr[8];
		for(size_t m = firstMod; m < m_riivMods.size(); ++m)
		{
			if(!riiv::MayMatchId(m_riivMods[m].mod, game.id))
				continue;
			if(!readHdr)
			{
				readHdr = true;
				haveHdr = readDiscHeader(game.path, hdr) && memcmp(hdr, game.id, 6) == 0;
			}
			if(!haveHdr || !riiv::Matches(m_riivMods[m].mod, hdr))
				continue;
			dir_discHdr entry = game;
			entry.settings[0] = RIIV_MOD_MAGIC;
			entry.settings[1] = m;
			entries.push_back(entry);
			perMod[m]++;
		}
	}
	vector<string> titles(entries.size());
	for(size_t e = 0; e < entries.size(); ++e)
	{
		const RiivModEntry &mod = m_riivMods[entries[e].settings[1]];
		titles[e] = mod.mod.title.empty() ? mod.xml.substr(0, mod.xml.size() - 4) : mod.mod.title;
	}
	for(size_t e = 0; e < entries.size(); ++e)
	{
		const RiivModEntry &mod = m_riivMods[entries[e].settings[1]];
		string title = titles[e];
		for(size_t o = 0; o < entries.size(); ++o)// two mods for one game with one name: add the file name
			if(o != e && titles[o] == titles[e] && strcmp(entries[o].path, entries[e].path) == 0)
			{
				title += " (" + mod.xml.substr(0, mod.xml.size() - 4) + ")";
				break;
			}
		if(perMod[entries[e].settings[1]] > 1)// the same mod for several games: say which
			title += sfmt(" (%.6s)", entries[e].id);
		memset(entries[e].title, 0, sizeof(entries[e].title));
		utf8ToTitle(title, entries[e].title, sizeof(entries[e].title) / sizeof(entries[e].title[0]));
		entries[e].index = m_gameList.size();
		m_gameList.push_back(entries[e]);
	}
	gprintf("Riivolution: %u mod(s), %u entries\n", (u32)(m_riivMods.size() - firstMod), (u32)entries.size());
}

const CMenu::RiivModEntry *CMenu::_riivMod(const dir_discHdr *hdr)
{
	if(hdr == NULL || hdr->type != TYPE_WII_GAME || hdr->settings[0] != RIIV_MOD_MAGIC || hdr->settings[1] >= m_riivMods.size())
		return NULL;
	return &m_riivMods[hdr->settings[1]];
}

/* A mod's own cover is "<ID6>_<xml name without .xml>.png" in the box or front
   cover folder. Without one it shows (and caches) its game's cover: NULL. */
const char *CMenu::_riivCoverName(const dir_discHdr *hdr)
{
	const RiivModEntry *mod = _riivMod(hdr);
	if(mod == NULL)
		return NULL;
	const char *name = fmt("%.6s_%.*s", hdr->id,
		(int)(endsWithXml(mod->xml.c_str()) ? mod->xml.size() - 4 : mod->xml.size()), mod->xml.c_str());
	if(fsop_FileExist(fmt("%s/%s.png", m_boxPicDir.c_str(), name)) || fsop_FileExist(fmt("%s/%s.png", m_picDir.c_str(), name)))
		return name;
	return NULL;
}

/* _riivCoverName for the cover loader thread: no shared fmt() buffers */
bool CMenu::_riivCoverNameBuf(const dir_discHdr *hdr, char *buf, size_t size)
{
	const RiivModEntry *mod = _riivMod(hdr);
	if(mod == NULL)
		return false;
	snprintf(buf, size, "%.6s_%.*s", hdr->id,
		(int)(endsWithXml(mod->xml.c_str()) ? mod->xml.size() - 4 : mod->xml.size()), mod->xml.c_str());
	char path[MAX_FAT_PATH];
	snprintf(path, sizeof(path), "%s/%s.png", m_boxPicDir.c_str(), buf);
	if(fsop_FileExist(path))
		return true;
	snprintf(path, sizeof(path), "%s/%s.png", m_picDir.c_str(), buf);
	return fsop_FileExist(path);
}

string CMenu::_riivModKey(const dir_discHdr *hdr)
{
	const RiivModEntry *mod = _riivMod(hdr);
	return mod == NULL ? string() : sfmt("%.6s/%s", hdr->id, mod->xml.c_str());
}

int CMenu::_riivEnabledId(const dir_discHdr *hdr)
{
	const RiivModEntry *mod = _riivMod(hdr);
	if(mod == NULL)
		return 0;
	int id = m_gcfg2.getInt(RIIV_SETTINGS_DOMAIN, _riivModKey(hdr), 0);
	if(id < 0 || id >= (int)mod->mod.options.size() || id > 255)
		id = 0;
	return id;
}

void CMenu::_showConfigRiivMod(const dir_discHdr *hdr)
{
	const RiivModEntry *mod = _riivMod(hdr);
	_hideConfigButtons(true);
	_setBg("GAME_SETTINGS/BG");
	for(u8 i = 0; i < sizeof(m_gameSettingsLblUser) / sizeof(m_gameSettingsLblUser[0]); ++i)
		if(m_gameSettingsLblUser[i] != -1)
			m_btnMgr.show(m_gameSettingsLblUser[i]);
	m_btnMgr.show(m_gameSettingsBtnBack);
	m_btnMgr.hide(m_gameSettingsLblPage, true);
	m_btnMgr.hide(m_gameSettingsBtnPageM, true);
	m_btnMgr.hide(m_gameSettingsBtnPageP, true);

	wstringEx title(_t("cfgg1", L"Settings"));
	title.append(wfmt(L" [%.6s]", hdr->id));
	m_btnMgr.setText(m_gameSettingsLblTitle, title);
	m_btnMgr.show(m_gameSettingsLblTitle);

	int id = _riivEnabledId(hdr);
	m_btnMgr.setText(m_configLbl1, _t("cfgriiv1", L"Enabled ID"));
	m_btnMgr.setText(m_configLbl1Val, wfmt(L"%i", id));
	m_btnMgr.show(m_configLbl1);
	m_btnMgr.show(m_configLbl1Val);
	m_btnMgr.show(m_configBtn1M);
	m_btnMgr.show(m_configBtn1P);

	wchar_t option[64];
	utf8ToTitle(mod->mod.options[id], option, 64);
	wstringEx line2(_t("cfgriiv2", L"Option"));
	line2.append(L": ");// ini values are trimmed: the space lives here
	line2.append(option);
	m_btnMgr.setText(m_configLbl2, line2);
	m_btnMgr.show(m_configLbl2);

	wstringEx line3(_t("cfgriiv3", L"Mod"));
	line3.append(L": ");
	line3.append(wstringEx(mod->xml));
	m_btnMgr.setText(m_configLbl3, line3);
	m_btnMgr.show(m_configLbl3);
}

void CMenu::_configRiivMod(const dir_discHdr *hdr)
{
	const RiivModEntry *mod = _riivMod(hdr);
	if(mod == NULL)
		return;
	string key = _riivModKey(hdr);
	int count = (int)mod->mod.options.size();
	if(count > 256)
		count = 256;// FRIIV_CFG has one byte for it
	_showConfigRiivMod(hdr);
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
			_showConfigRiivMod(hdr);
		}
		else if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(m_gameSettingsBtnBack))
				break;
			if(m_btnMgr.selected(m_configBtn1M) || m_btnMgr.selected(m_configBtn1P))
			{
				int id = _riivEnabledId(hdr) + (m_btnMgr.selected(m_configBtn1P) ? 1 : -1);
				id = (id + count) % count;
				if(id == 0)
					m_gcfg2.remove(RIIV_SETTINGS_DOMAIN, key);// the default
				else
					m_gcfg2.setInt(RIIV_SETTINGS_DOMAIN, key, id);
				_showConfigRiivMod(hdr);
			}
		}
	}
	_hideConfigGame();
}

/* Friivolution's boot file and its meta.xml version (0 if unknown) */
static string findFriivolution(const string &dir, float *version)
{
	*version = 0;
	for(u8 d = SD; d < MAXDEVICES; ++d)
	{
		if(!DeviceHandle.IsInserted(d))
			continue;
		string base = sfmt("%s:/%s", DeviceName[d], dir.c_str());
		const char *names[] = { "boot.dol", "boot.elf" };
		for(u8 n = 0; n < 2; ++n)
		{
			string path = base + "/" + names[n];
			if(!fsop_FileExist(path.c_str()))
				continue;
			u32 size = 0;
			u8 *meta = fsop_ReadFile((base + "/meta.xml").c_str(), &size);
			if(meta != NULL)
			{
				string text((const char *)meta, size);
				MEM2_free(meta);
				size_t at = text.find("<version>");
				if(at != string::npos)
					*version = strtof(text.c_str() + at + 9, NULL);
			}
			return path;
		}
	}
	return string();
}

/* Can this mod entry be started? Shows why not. boot (may be NULL) gets Friivolution's path. */
bool CMenu::_riivModReady(const dir_discHdr *hdr, string *boot)
{
	const RiivModEntry *mod = _riivMod(hdr);
	bool usb;
	const char *below;
	if(mod == NULL || !riivGameDevice(hdr->path, &usb, &below))
	{
		_error(_t("errriiv1", L"Can't find this mod's game!"));
		return false;
	}
	if(strlen(below) >= sizeof(((FRIIV_CFG *)0)->GamePath) || mod->xml.size() >= sizeof(((FRIIV_CFG *)0)->ModXml))
	{
		_error(_t("errriiv4", L"Game path or mod file name too long for Friivolution!"));
		return false;
	}
	float version;
	string path = findFriivolution(m_cfg.getString(WII_DOMAIN, "friivolution_dir", "apps/friivolution"), &version);
	if(path.empty())
	{
		_error(_t("errriiv2", L"Friivolution not found! Put it in apps/friivolution."));
		return false;
	}
	if(version < 1.015f)// 1.01 and older crash when started by WiiFlow
	{
		_error(_t("errriiv3", L"This needs Friivolution 1.02 or newer."));
		return false;
	}
	if(boot != NULL)
		*boot = path;
	return true;
}

/* Called from _launch with the menus already shut down: does not return when it works. */
void CMenu::_launchRiivolutionMod(dir_discHdr *hdr)
{
	string boot;
	if(!_riivModReady(hdr, &boot))
		return;
	const RiivModEntry *mod = _riivMod(hdr);
	bool usb = false;
	const char *below = "";
	if(mod == NULL || !riivGameDevice(hdr->path, &usb, &below))
		return;// _riivModReady checked both

	FRIIV_CFG cfg;
	memset(&cfg, 0, sizeof(cfg));
	cfg.Magic = FRIIV_CFG_MAGIC;
	cfg.Version = FRIIV_CFG_VERSION;
	/* NO_HOLD: picking the mod here was the choice; skip Friivolution's "hold B" wait */
	cfg.Flags = FRIIV_CFG_AUTO_BOOT | FRIIV_CFG_ENABLE_OPTION | FRIIV_CFG_NO_HOLD | (usb ? FRIIV_CFG_GAME_USB : 0)
		| (Log_Enabled() ? FRIIV_CFG_LOG : 0);
	memcpy(&cfg.GameID, hdr->id, 4);
	strncpy(cfg.GamePath, below, sizeof(cfg.GamePath) - 1);
	strncpy(cfg.ModXml, mod->xml.c_str(), sizeof(cfg.ModXml) - 1);
	cfg.EnableOption = (u8)_riivEnabledId(hdr);
	gprintf("Riivolution: %s with %s, option %u, via %s\n", cfg.GamePath, cfg.ModXml, cfg.EnableOption, boot.c_str());

	vector<string> arguments;
	arguments.push_back(string((const char *)&cfg, sizeof(cfg)));// argv[1], NUL bytes and all
	/* a DS4 starts the mod the way it starts its game (fakemote's launch hint) */
	NandHandle.Init_ISFS();
	FakemoteMaps maps;
	_savedWiiMaps(hdr, maps);
	FakemoteHint_ForGame(hdr->id, maps);
	_launchHomebrew(boot.c_str(), arguments, true);
}
