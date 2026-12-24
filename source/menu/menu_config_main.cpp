
#include <algorithm>
#include "menu.hpp"

/* The main settings: one scrolling list in sections, CONFIG_SHOWN rows of it on the screen, with
   Select Series' scroll bar (menu_scroll.cpp). To add a setting: a row in configRows, and if it does
   more than change its key in the ini, a case in _configValue, _configChange or _configGo. */
#define CONFIG_SHOWN	5
#define ROW_H			48
#define ROW_GAP			10
#define CONTROL_W		228
#define SLOT_BACK		-2
#define A_REPEAT_WAIT	25// frames A is held before the value runs; left/right on a value are A too (_spinnerInput)

enum ConfigId
{
	CFG_PLAIN,// all there is to it is in its row
	/* open something */
	CFG_DOWNLOAD, CFG_PARTITIONS, CFG_GAMECUBE, CFG_HOMEBREW, CFG_PARENTAL, CFG_NAND, CFG_PATHS,
	CFG_STARTUP, CFG_WELCOME, CFG_EXIT,
	/* one of a few */
	CFG_GAME_LANGUAGE, CFG_RETURN_TO, CFG_VIDEO_MODE, CFG_VIDEO_WIDTH, CFG_DEFLICKER,
	/* on or off */
	CFG_COVER_TINT, CFG_SHOW_ICONS, CFG_BANNER, CFG_GC_BANNER_SOUND, CFG_GC_DEFAULT_SOUND, CFG_MUSIC_TITLE,
	CFG_RESAMPLE, CFG_RUMBLE, CFG_GESTURES, CFG_PROXY,
	/* numbers */
	CFG_TV_WIDTH, CFG_TV_HEIGHT, CFG_TV_X, CFG_TV_Y, CFG_GUI_VOLUME, CFG_GAME_VOLUME, CFG_FADE_RATE,
};

enum ConfigKind
{
	ROW_HEADING,
	ROW_GO,// a button that opens something
	ROW_ONOFF,// a button that says On or Off
	ROW_YESNO,// or Yes or No
	ROW_CHOICE,// - value +
	ROW_NUMBER,// the same, and the number runs while held if there are many
	ROW_SLIDER,// a volume
};

struct ConfigRow
{
	ConfigKind kind;
	const char *id;// of its label in the language file
	const wchar_t *text;
	ConfigId cfg = CFG_PLAIN;
	const char *domain = NULL, *key = NULL;// in wiiflow_lite.ini
	int def = 0;
	int lo = 0, hi = 0, step = 1;// numbers; the step is what + does to the ini's number
	bool inverted = false;// the key says the opposite of the label
};

static const ConfigRow configRows[] = {
	{ ROW_HEADING, "cfgh1", L"Games" },
	{ ROW_GO, "cfg3", L"Download covers & banners", CFG_DOWNLOAD },
	{ ROW_GO, "cfg17", L"Game Partitions", CFG_PARTITIONS },
	{ ROW_GO, "cfgb9", L"GameCube default settings", CFG_GAMECUBE },
	{ ROW_GO, "cfg722", L"Homebrew settings", CFG_HOMEBREW },
	{ ROW_CHOICE, "cfgb4", L"Default game language", CFG_GAME_LANGUAGE },
	{ ROW_CHOICE, "cfgg21", L"Return To Channel", CFG_RETURN_TO },

	{ ROW_HEADING, "cfgh2", L"Game Video" },
	{ ROW_CHOICE, "cfgb3", L"Default video mode", CFG_VIDEO_MODE },
	{ ROW_CHOICE, "cfgg65", L"Video Width", CFG_VIDEO_WIDTH },
	{ ROW_CHOICE, "cfgg61", L"Deflicker Filter", CFG_DEFLICKER },
	{ ROW_ONOFF, "cfgg49", L"480p Pixel Patch", CFG_PLAIN, WII_DOMAIN, "fix480p", 0 },

	{ ROW_HEADING, "cfgh3", L"Covers & Menus" },
	{ ROW_ONOFF, "cfg734", L"Theme colours on covers", CFG_COVER_TINT, "GENERAL", "cover_tint", 1 },
	{ ROW_ONOFF, "cfg726", L"Covers Box Mode", CFG_PLAIN, "GENERAL", "box_mode", 1 },
	{ ROW_YESNO, "cfg713", L"Use HQ covers", CFG_PLAIN, "GENERAL", "cover_use_hq", 0 },
	{ ROW_YESNO, "cfg730", L"Always show main icons", CFG_SHOW_ICONS, "GENERAL", "auto_hide_icons", 1, 0, 0, 0, true },
	{ ROW_YESNO, "cfg705", L"Show banner in game settings", CFG_BANNER, "GENERAL", "banner_in_settings", 1 },
	{ ROW_ONOFF, "cfgd5", L"Save favorite mode state", CFG_PLAIN, "GENERAL", "save_favorites_mode", 0 },
	{ ROW_YESNO, "cfg718", L"Source Menu on start", CFG_PLAIN, "GENERAL", "source_on_start", 0 },

	{ ROW_HEADING, "cfgh4", L"Screen" },
	{ ROW_NUMBER, "cfgc2", L"Adjust TV width", CFG_TV_WIDTH, "GENERAL", "tv_width", 640, 512, 800, -2 },
	{ ROW_NUMBER, "cfgc3", L"Adjust TV height", CFG_TV_HEIGHT, "GENERAL", "tv_height", 480, 384, 600, -2 },
	{ ROW_NUMBER, "cfgc6", L"Horizontal offset", CFG_TV_X, "GENERAL", "tv_x", 0, -50, 50, -1 },
	{ ROW_NUMBER, "cfgc7", L"Vertical offset", CFG_TV_Y, "GENERAL", "tv_y", 0, -50, 50, 1 },
	{ ROW_ONOFF, "cfg711", L"Screensaver", CFG_PLAIN, "GENERAL", "screensaver_disabled", 1, 0, 0, 0, true },
	{ ROW_NUMBER, "cfg712", L"Screensaver idle seconds", CFG_PLAIN, "GENERAL", "screensaver_idle_seconds", 60, 0, 360, 30 },

	/* the GUI volume covers every GUI sound, the coverflow's too. The music's and the soundscape's
	   volumes are in the Theme menu */
	{ ROW_HEADING, "cfgh5", L"Sound" },
	{ ROW_SLIDER, "cfgs2", L"GUI sound volume", CFG_GUI_VOLUME, "GENERAL", "sound_volume_gui", SLIDER_MAX, 0, SLIDER_MAX },
	{ ROW_SLIDER, "cfgs4", L"Game sound volume", CFG_GAME_VOLUME, "GENERAL", "sound_volume_bnr", SLIDER_MAX, 0, SLIDER_MAX },
	{ ROW_YESNO, "cfg720", L"Play GC banner sound", CFG_GC_BANNER_SOUND, GC_DOMAIN, "play_banner_sound", 1 },
	{ ROW_YESNO, "cfg721", L"Play GC default sound", CFG_GC_DEFAULT_SOUND, GC_DOMAIN, "play_default_sound", 1 },
	{ ROW_YESNO, "cfg714", L"Display music title", CFG_MUSIC_TITLE, "GENERAL", "display_music_info", 0 },
	{ ROW_YESNO, "cfg715", L"Randomize music", CFG_PLAIN, "GENERAL", "randomize_music", 1 },
	{ ROW_NUMBER, "cfg716", L"Music fade rate", CFG_FADE_RATE, "GENERAL", "music_fade_rate", 8, 0, 29, 1 },
	{ ROW_YESNO, "cfg728", L"Upsample music to 48khz", CFG_RESAMPLE, "GENERAL", "resample_to_48khz", 0 },

	{ ROW_HEADING, "cfgh6", L"Controllers" },
	{ ROW_ONOFF, "cfg709", L"Rumble", CFG_RUMBLE, "GENERAL", "rumble", 1 },
	{ ROW_ONOFF, "cfg710", L"Wiimote gestures", CFG_GESTURES, "GENERAL", "wiimote_gestures", 0 },

	{ ROW_HEADING, "cfgh7", L"System" },
	{ ROW_GO, "cfg5", L"Parental control", CFG_PARENTAL },
	{ ROW_GO, "cfg13", L"NAND Emulation Settings", CFG_NAND },
	{ ROW_GO, "cfgd4", L"Path Manager", CFG_PATHS },
	{ ROW_GO, "cfgc8", L"Startup Settings", CFG_STARTUP },
	{ ROW_ONOFF, "cfg729", L"Use system proxy settings", CFG_PROXY, "PROXY", "proxy_use_system", 1 },
	{ ROW_YESNO, "cfg725", L"Shutdown to idle standby", CFG_PLAIN, "GENERAL", "idle_standby", 0 },
	/* the welcome message (<themes folder>/message.txt) is shown once; this shows it at the next start again */
	{ ROW_GO, "cfg731", L"Restore welcome message", CFG_WELCOME },
	{ ROW_GO, "home5", L"Exit To", CFG_EXIT },
};

static vector<const ConfigRow *> rows;// the ones to be seen: with the parental lock on, only that
static u32 rowTop = 0;// the first on the screen
static u8 slotShows[CONFIG_SHOWN];// what a slot has on the screen, SHOWS_
#define SHOWS_HEADING	1
#define SHOWS_LABEL		2
#define SHOWS_BUTTON	4
#define SHOWS_VALUE		8
#define SHOWS_SLIDER	16

static s16 lblHeading[CONFIG_SHOWN];
static s16 lblRow[CONFIG_SHOWN];
static s16 btnRow[CONFIG_SHOWN];
static s16 lblRowVal[CONFIG_SHOWN];
static s16 btnRowM[CONFIG_SHOWN];
static s16 btnRowP[CONFIG_SHOWN];
static Slider rowSlider[CONFIG_SHOWN];

/* the channels to return to */
static Config custom_titles;
static bool returnLoaded = false;
static int currentChannelIndex = -1;
static int amountOfChannels = 0;

/* a theme is a folder with a theme.ini, or in the older layout <name>.ini */
bool CMenu::_themeExists(const string &name)
{
	return fsop_FileExist(fmt("%s/%s/theme.ini", m_themeDir.c_str(), name.c_str()))
		|| fsop_FileExist(fmt("%s/%s.ini", m_themeDir.c_str(), name.c_str()));
}

/* the themes to choose from: every folder with a theme.ini, and every <name>.ini but default.ini,
   in the themes folder; "default" (WiiFlow's built-in look) only when there's no other */
void CMenu::listThemes(const char * path, vector<string> &themes)
{
	DIR *d;
	struct dirent *dir;

	themes.clear();
	d = opendir(path);
	if(d != 0)
	{
		dir = readdir(d);
		while(dir != 0)
		{
			string fileName = dir->d_name;
			if(fileName.size() > 4 && fileName.substr(fileName.size() - 4, 4) == ".ini" && upperCase(fileName) != "DEFAULT.INI"
				&& fileName[0] != '.')// not macOS's ._ files either
				themes.push_back(fileName.substr(0, fileName.size() - 4));
			else if(fileName[0] != '.' && fsop_FileExist(fmt("%s/%s/theme.ini", path, fileName.c_str())))
				themes.push_back(fileName);
			dir = readdir(d);
		}
		closedir(d);
	}
	if(themes.empty())
		themes.push_back("default");
	sort(themes.begin(), themes.end());
	themes.erase(unique(themes.begin(), themes.end()), themes.end());// one in both layouts
}

void CMenu::_hideConfigButtons(bool instant)
{
	m_btnMgr.hide(m_configLbl1, instant);
	m_btnMgr.hide(m_configBtn1, instant);
	m_btnMgr.hide(m_configLbl2, instant);
	m_btnMgr.hide(m_configBtn2, instant);
	m_btnMgr.hide(m_configLbl3, instant);
	m_btnMgr.hide(m_configBtn3, instant);
	m_btnMgr.hide(m_configLbl4, instant);
	m_btnMgr.hide(m_configBtn4, instant);
	
	m_btnMgr.hide(m_configLbl1Val, instant);
	m_btnMgr.hide(m_configBtn1M, instant);
	m_btnMgr.hide(m_configBtn1P, instant);

	m_btnMgr.hide(m_configLbl2Val, instant);
	m_btnMgr.hide(m_configBtn2M, instant);
	m_btnMgr.hide(m_configBtn2P, instant);

	m_btnMgr.hide(m_configLbl3Val, instant);
	m_btnMgr.hide(m_configBtn3M, instant);
	m_btnMgr.hide(m_configBtn3P, instant);

	m_btnMgr.hide(m_configLbl4Val, instant);
	m_btnMgr.hide(m_configBtn4M, instant);
	m_btnMgr.hide(m_configBtn4P, instant);
}

void CMenu::_hideConfigMain(bool instant)
{
	m_btnMgr.hide(m_configLblTitle, instant);
	m_btnMgr.hide(m_configBtnBack, instant);
	for(u8 i = 0; i < ARRAY_SIZE(m_configLblUser); ++i)
		if(m_configLblUser[i] != -1)
			m_btnMgr.hide(m_configLblUser[i], instant);
	for(int i = 0; i < CONFIG_SHOWN; ++i)
	{
		m_btnMgr.hide(lblHeading[i], instant);
		m_btnMgr.hide(lblRow[i], instant);
		m_btnMgr.hide(btnRow[i], instant);
		m_btnMgr.hide(lblRowVal[i], instant);
		m_btnMgr.hide(btnRowM[i], instant);
		m_btnMgr.hide(btnRowP[i], instant);
		_hideSlider(rowSlider[i], instant);
		slotShows[i] = 0;
	}
	_hideScrollBar(m_configBar, instant);

	_hideConfigButtons(instant);
}

void CMenu::_showConfigMain()
{
	_setBg("CONFIG/BG");
	m_btnMgr.show(m_configLblTitle);
	m_btnMgr.show(m_configBtnBack);
	for(u8 i = 0; i < ARRAY_SIZE(m_configLblUser); ++i)
		if(m_configLblUser[i] != -1)
			m_btnMgr.show(m_configLblUser[i]);
	returnLoaded = false;// another menu may have listed other channels
	_buildConfigRows();
	_updateConfigRows(false);
}

void CMenu::_buildConfigRows(void)
{
	rows.clear();
	if(m_locked)
	{
		for(u32 i = 0; i < ARRAY_SIZE(configRows); ++i)
			if(configRows[i].cfg == CFG_PARENTAL)
				rows.push_back(&configRows[i]);
	}
	else
		for(u32 i = 0; i < ARRAY_SIZE(configRows); ++i)
			rows.push_back(&configRows[i]);
	_scrollList(rowTop, 0, CONFIG_SHOWN, rows.size());
}

/* puts the rows from rowTop on the screen; scrolled: at once, else they come in as a menu does */
void CMenu::_updateConfigRows(bool scrolled)
{
	for(int i = 0; i < CONFIG_SHOWN; ++i)
	{
		u8 shows = 0;
		if(rowTop + i < rows.size())
		{
			const ConfigRow &row = *rows[rowTop + i];
			const wstringEx value = row.kind == ROW_HEADING ? wstringEx() : _configValue(rowTop + i);
			m_btnMgr.setText(row.kind == ROW_HEADING ? lblHeading[i] : lblRow[i], _t(row.id, row.text));
			if(row.kind == ROW_HEADING)
				shows = SHOWS_HEADING;
			else if(row.kind == ROW_CHOICE || row.kind == ROW_NUMBER)
			{
				shows = SHOWS_LABEL | SHOWS_VALUE;
				m_btnMgr.setText(lblRowVal[i], value);
			}
			else if(row.kind == ROW_SLIDER)
			{
				shows = SHOWS_LABEL | SHOWS_SLIDER;
				_drawSlider(rowSlider[i], m_cfg.getInt(row.domain, row.key, row.def), false);
			}
			else
			{
				shows = SHOWS_LABEL | SHOWS_BUTTON;
				m_btnMgr.setText(btnRow[i], value);
			}
		}
		const struct { s16 id; u8 part; } elts[] = { { lblHeading[i], SHOWS_HEADING }, { lblRow[i], SHOWS_LABEL },
			{ btnRow[i], SHOWS_BUTTON }, { lblRowVal[i], SHOWS_VALUE }, { btnRowM[i], SHOWS_VALUE }, { btnRowP[i], SHOWS_VALUE } };
		for(u32 e = 0; e < ARRAY_SIZE(elts); ++e)
		{
			if(shows & elts[e].part)
				m_btnMgr.show(elts[e].id, scrolled && !(slotShows[i] & elts[e].part));
			else if(slotShows[i] & elts[e].part)
				m_btnMgr.hide(elts[e].id, true);
		}
		if(shows & SHOWS_SLIDER)
			_showSlider(rowSlider[i], scrolled && !(slotShows[i] & SHOWS_SLIDER));
		else if(slotShows[i] & SHOWS_SLIDER)
			_hideSlider(rowSlider[i], true);
		slotShows[i] = shows;
	}
	_updateScrollBar(m_configBar, rowTop, CONFIG_SHOWN, rows.size());
}

/* where the selected button is: a slot, SLOT_BACK, or -1 */
int CMenu::_configSlot(void)
{
	int slot = -1;
	m_btnMgr.noClick(true);// only looking
	if(m_btnMgr.selected(m_configBtnBack))
		slot = SLOT_BACK;
	for(int i = 0; i < CONFIG_SHOWN && slot == -1; ++i)
		if(m_btnMgr.selected(btnRow[i]) || m_btnMgr.selected(btnRowM[i]) || m_btnMgr.selected(btnRowP[i])
			|| m_btnMgr.selected(rowSlider[i].track))
			slot = i;
	m_btnMgr.noClick();
	return slot;
}

/* highlights a row, or Back (row -1), scrolling to it if it's off the screen */
void CMenu::_selectConfigRow(int row)
{
	if(row >= 0)
	{
		if(row < (int)rowTop)
			rowTop = row;
		else if(row >= (int)rowTop + CONFIG_SHOWN)
			rowTop = row - CONFIG_SHOWN + 1;
	}
	m_btnMgr.deselect();
	m_btnMgr.show(m_configBtnBack);// back to its size, as the rows' buttons
	_updateConfigRows(true);
	if(row < 0)
		m_btnMgr.setSelected(m_configBtnBack);
	else if(slotShows[row - rowTop] & SHOWS_BUTTON)
		m_btnMgr.setSelected(btnRow[row - rowTop]);
	else if(slotShows[row - rowTop] & SHOWS_SLIDER)
		m_btnMgr.setSelected(rowSlider[row - rowTop].track);
	else
		m_btnMgr.setSelected(btnRowP[row - rowTop]);
}

/* the d-pad: a row up or down past the headings, and at the list's ends to Back, but not while held */
void CMenu::_stepConfigRow(int dir, bool held)
{
	const int n = rows.size();
	const int slot = _configSlot();
	if(slot == SLOT_BACK && held)
		return;
	int row;
	if(slot >= 0)
		row = rowTop + slot + dir;
	else if(slot == SLOT_BACK)
		row = dir > 0 ? 0 : n - 1;
	else
		row = dir > 0 ? rowTop : min(rowTop + CONFIG_SHOWN, (u32)n) - 1;
	while(row >= 0 && row < n && rows[row]->kind == ROW_HEADING)
		row += dir;
	if(row >= 0 && row < n)
	{
		if(row == (int)rowTop - 1 || row == (int)rowTop || (slot == SLOT_BACK && row <= (int)rowTop))
			if(row > 0 && rows[row - 1]->kind == ROW_HEADING)// the first of a section brings its heading along
				rowTop = row - 1;
		_selectConfigRow(row);
	}
	else if(!held)
		_selectConfigRow(-1);
}

/* - and +: to the section before or after, its heading at the top of the screen */
void CMenu::_configSection(int dir)
{
	const int n = rows.size();
	const int slot = _configSlot();
	const bool pointer = ShowPointer();
	/* a section near the end can't get to the top: with a highlight that's what counts */
	int at = !pointer && slot >= 0 ? rowTop + slot : rowTop;
	if(dir < 0)// first to this section's own heading
		while(at > 0 && rows[at]->kind != ROW_HEADING)
			--at;
	int heading = at + dir;
	while(heading >= 0 && heading < n && rows[heading]->kind != ROW_HEADING)
		heading += dir;
	if(heading < 0 || heading >= n)
		return;
	rowTop = heading;
	_scrollList(rowTop, 0, CONFIG_SHOWN, n);
	if(pointer)
		_updateConfigRows(true);
	else
		_selectConfigRow(heading + 1);
}

/* the real NAND's channels, and which of them is set; only once it's needed, that takes a moment */
void CMenu::_loadReturnChannels(void)
{
	if(returnLoaded)
		return;
	returnLoaded = true;
	if(!custom_titles.loaded())
		custom_titles.load(fmt("%s/" CTITLES_FILENAME, m_settingsDir.c_str()));
	bool prevNANDemuView = NANDemuView;
	NANDemuView = false;
	ChannelHandle.Init(m_loc.getString(m_curLanguage, "gametdb_code", "EN"));
	NANDemuView = prevNANDemuView;
	amountOfChannels = ChannelHandle.Count();
	currentChannelIndex = -1;
	const string id = m_cfg.getString("GENERAL", "returnto");
	for(int i = 0; i < amountOfChannels && !id.empty() && currentChannelIndex < 0; i++)
		if(strncmp(id.c_str(), ChannelHandle.GetId(i), 4) == 0)
			currentChannelIndex = i;
}

static int cfgNumber(Config &cfg, const ConfigRow &row)
{
	return min(max(cfg.getInt(row.domain, row.key, row.def), row.lo), row.hi);
}

static int cfgChoice(Config &cfg, const char *key, int count)
{
	return min(max(cfg.getInt("GENERAL", key, 0), 0), count - 1);
}

/* what a row's button or value says */
wstringEx CMenu::_configValue(int r)
{
	const ConfigRow &row = *rows[r];
	int i;
	switch(row.cfg)
	{
		case CFG_PARTITIONS:
		case CFG_NAND:
		case CFG_GAMECUBE:
		case CFG_HOMEBREW:
			return _t("cfg14", L"Set");
		case CFG_PARENTAL:
			return m_locked ? _t("cfg6", L"Unlock") : _t("cfg7", L"Set code");
		case CFG_WELCOME:
			return m_cfg.getBool("GENERAL", "welcome_shown", false) ? _t("cfg732", L"Restore") : _t("cfg733", L"At next start");
		case CFG_VIDEO_MODE:
			i = cfgChoice(m_cfg, "video_mode", ARRAY_SIZE(CMenu::_GlobalVideoModes));
			return _t(CMenu::_GlobalVideoModes[i].id, CMenu::_GlobalVideoModes[i].text);
		case CFG_VIDEO_WIDTH:
			i = cfgChoice(m_cfg, "video_width", ARRAY_SIZE(CMenu::_GlobalVideoWidths));
			return _t(CMenu::_GlobalVideoWidths[i].id, CMenu::_GlobalVideoWidths[i].text);
		case CFG_DEFLICKER:
			i = cfgChoice(m_cfg, "deflicker_wii", ARRAY_SIZE(CMenu::_GlobalDeflickerOptions));
			return _t(CMenu::_GlobalDeflickerOptions[i].id, CMenu::_GlobalDeflickerOptions[i].text);
		case CFG_GAME_LANGUAGE:
			i = cfgChoice(m_cfg, "game_language", ARRAY_SIZE(CMenu::_languages));
			return i == 0 ? _t("vidsys", L"System") : _t(CMenu::_languages[i].id, CMenu::_languages[i].text);
		case CFG_RETURN_TO:
			if(!m_cfg.getString("GENERAL", "returnto").empty())
			{
				_loadReturnChannels();
				if(currentChannelIndex >= 0)
					return custom_titles.getWString("TITLES", m_cfg.getString("GENERAL", "returnto"), ChannelHandle.GetName(currentChannelIndex));
			}
			return _t("disabled", L"Disabled");
		/* these grow with the picture */
		case CFG_TV_WIDTH:
			return wfmt(L"%i", 640 * 640 / cfgNumber(m_cfg, row));
		case CFG_TV_HEIGHT:
			return wfmt(L"%i", 480 * 480 / cfgNumber(m_cfg, row));
		case CFG_TV_X:
			return wfmt(L"%i", -cfgNumber(m_cfg, row));
		default:
			break;
	}
	if(row.kind == ROW_NUMBER)
		return wfmt(L"%i", cfgNumber(m_cfg, row));
	if(row.kind == ROW_GO)
		return _t("cfgc5", L"Go");
	const bool on = m_cfg.getBool(row.domain, row.key, row.def != 0) != row.inverted;
	if(row.kind == ROW_ONOFF)
		return on ? _t("on", L"On") : _t("off", L"Off");
	return on ? _t("yes", L"Yes") : _t("no", L"No");
}

/* -/+ (dir -1/1) on a value, or an on/off button: the ini, and what follows it at once */
void CMenu::_configChange(int r, int dir)
{
	const ConfigRow &row = *rows[r];
	bool on = false;
	int val = 0;
	if(row.kind == ROW_ONOFF || row.kind == ROW_YESNO)
	{
		on = !m_cfg.getBool(row.domain, row.key, row.def != 0);// as in the ini
		m_cfg.setBool(row.domain, row.key, on);
	}
	else if(row.kind == ROW_NUMBER)
	{
		val = min(max(cfgNumber(m_cfg, row) + dir * row.step, row.lo), row.hi);
		m_cfg.setInt(row.domain, row.key, val);
	}
	/* the next of a few, around the end */
	auto choice = [&](const char *key, int count)
	{
		val = (cfgChoice(m_cfg, key, count) + dir + count) % count;
		m_cfg.setInt("GENERAL", key, val);
	};
	switch(row.cfg)
	{
		case CFG_VIDEO_MODE:
			choice("video_mode", ARRAY_SIZE(CMenu::_GlobalVideoModes));
			break;
		case CFG_VIDEO_WIDTH:
			choice("video_width", ARRAY_SIZE(CMenu::_GlobalVideoWidths));
			break;
		case CFG_DEFLICKER:
			choice("deflicker_wii", ARRAY_SIZE(CMenu::_GlobalDeflickerOptions));
			break;
		case CFG_GAME_LANGUAGE:
			choice("game_language", ARRAY_SIZE(CMenu::_languages));
			break;
		case CFG_RETURN_TO:// Disabled is before the first channel
			_loadReturnChannels();
			currentChannelIndex = (currentChannelIndex + 1 + dir + amountOfChannels + 1) % (amountOfChannels + 1) - 1;
			if(currentChannelIndex >= 0)
				m_cfg.setString("GENERAL", "returnto", ChannelHandle.GetId(currentChannelIndex));
			else
				m_cfg.remove("GENERAL", "returnto");
			break;
		case CFG_COVER_TINT:
			CoverFlow.setTint(on && m_theme.has("_COVERFLOW", "cover_tint_pop"));
			break;
		case CFG_SHOW_ICONS:
			Auto_hide_icons = on;
			break;
		case CFG_BANNER:
			m_bnr_settings = on;
			break;
		case CFG_GC_BANNER_SOUND:
			m_gc_play_banner_sound = on;
			break;
		case CFG_GC_DEFAULT_SOUND:
			m_gc_play_default_sound = on;
			break;
		case CFG_MUSIC_TITLE:
			m_music_info = on;
			break;
		case CFG_RESAMPLE:
			MusicPlayer.SetResampleSetting(on);
			MusicPlayer.ReLoadCurrentFile();
			break;
		case CFG_RUMBLE:
			m_btnMgr.setRumble(on);
			break;
		case CFG_GESTURES:
			enable_wmote_roll = on;
			break;
		case CFG_PROXY:
			mainMenu.proxyUseSystem = on;
			break;
		case CFG_TV_WIDTH:
		case CFG_TV_HEIGHT:
		case CFG_TV_X:
		case CFG_TV_Y:
			m_vid.set2DViewport(m_cfg.getInt("GENERAL", "tv_width", 640), m_cfg.getInt("GENERAL", "tv_height", 480), m_cfg.getInt("GENERAL", "tv_x", 0), m_cfg.getInt("GENERAL", "tv_y", 0));
			break;
		case CFG_FADE_RATE:
			MusicPlayer.SetFadeRate(val);
			break;
		default:
			break;
	}
}

/* a volume, for the sound that's played next */
void CMenu::_configSlide(int r, int val)
{
	const ConfigRow &row = *rows[r];
	m_cfg.setInt(row.domain, row.key, val);
	if(row.cfg == CFG_GUI_VOLUME)// the buttons' clicks and the coverflow's
	{
		m_btnMgr.setSoundVolume(val);
		CoverFlow.setSoundVolume(val);
	}
	else if(row.cfg == CFG_GAME_VOLUME)
		m_bnrSndVol = val;
}

/* a button that opens something */
void CMenu::_configGo(int r)
{
	const ConfigId cfg = rows[r]->cfg;
	if(cfg == CFG_WELCOME)
	{
		m_cfg.remove("GENERAL", "welcome_shown");
		return;
	}
	_hideConfigMain();
	switch(cfg)
	{
		case CFG_DOWNLOAD:
			_download();
			break;
		case CFG_PARTITIONS:
			_partitionsCfg();
			break;
		case CFG_GAMECUBE:
			_configGC();
			break;
		case CFG_HOMEBREW:
			_ConfigHB();
			break;
		case CFG_NAND:
			_NandEmuCfg();
			break;
		case CFG_PATHS:
			_Paths();
			break;
		case CFG_STARTUP:
			_Boot();
			break;
		case CFG_EXIT:
			if(isWiiVC)
				exitHandler(EXIT_TO_MENU);
			else
				_ExitTo();
			break;
		case CFG_PARENTAL:
		{
			char code[4];
			if(m_locked)
			{
				if(_code(code) && memcmp(code, m_cfg.getString("GENERAL", "parent_code", "").c_str(), 4) == 0)
				{
					m_refreshGameList = true;
					m_locked = false;
				}
				else
					_error(_t("cfgg25",L"Password incorrect."));
			}
			else if(_code(code, true))
			{
				m_refreshGameList = true;
				m_cfg.setString("GENERAL", "parent_code", string(code, 4).c_str());
				m_locked = true;
			}
			break;
		}
		default:
			break;
	}
	if(m_exit)
		return;
	_showConfigMain();
	/* on the same row again; locking and unlocking change which there are */
	for(u32 i = 0; i < rows.size(); ++i)
		if(rows[i]->cfg == cfg)
		{
			_scrollList(rowTop, 0, CONFIG_SHOWN, rows.size());
			_selectConfigRow(i);
			break;
		}
}

void CMenu::_configMain(void)
{
	bool rand_music = m_cfg.getBool("GENERAL", "randomize_music", true);
	bool hq_covers = m_cfg.getBool("GENERAL", "cover_use_hq");
	bool box_mode = m_cfg.getBool("GENERAL", "box_mode", true);
	int aFrames = -1;// since A was pressed on a value here
	int aRow = -1;// that value's row
	bool aMinus = false;// and side
	bool guiVolume = false;// it was changed: a click, once it's let go, lets it be heard

	rowTop = 0;
	_showConfigMain();
	_selectConfigRow(rows[0]->kind == ROW_HEADING ? 1 : 0);

	while(!m_exit)
	{
		_mainLoopCommon();
		bool stepHeld;
		const int step = _listStep(stepHeld);
		const int scroll = _listScroll(CONFIG_SHOWN);
		if(!BTN_A_HELD)
			aFrames = -1;
		int slid;
		const bool sliding = _runSliders(rowSlider, CONFIG_SHOWN, slid);
		if(slid >= 0)
		{
			_configSlide(rowTop + slid, rowSlider[slid].val);
			guiVolume = rows[rowTop + slid]->cfg == CFG_GUI_VOLUME;
		}
		else if(guiVolume && !sliding && !BTN_LEFT_HELD && !BTN_RIGHT_HELD)
		{
			guiVolume = false;
			m_btnMgr.playClick();
		}
		u32 newTop = rowTop;
		if(_dragScrollBar(m_configBar, newTop, CONFIG_SHOWN, rows.size()))// the pointer is on the scroll bar
		{
			if(newTop != rowTop)
			{
				rowTop = newTop;
				_updateConfigRows(true);
			}
		}
		else if(BTN_B_PRESSED || (BTN_A_PRESSED && m_btnMgr.selected(m_configBtnBack)))
		{
			_shortcutClick();
			break;
		}
		else if(BTN_HOME_PRESSED)
		{
			_shortcutClick();
			_hideConfigMain();
			if(_homeFromMenu())
				break;
			_showConfigMain();
		}
		else if(sliding)
			continue;
		else if(scroll != 0)
		{
			const int slot = _configSlot();
			const bool moved = _scrollList(rowTop, scroll, CONFIG_SHOWN, rows.size());
			if(ShowPointer())
			{
				if(moved)
					_updateConfigRows(true);
			}
			else
			{
				/* the highlight stays where it is on the screen, or goes to the list's end when that's
				   there; not on a heading */
				int row = rowTop + (slot >= 0 ? slot : 0);
				if(!moved && slot >= 0)
					row = scroll < 0 ? 0 : (int)rows.size() - 1;
				if(rows[row]->kind == ROW_HEADING)
					row += row > (int)rowTop && row + 1 >= (int)rowTop + CONFIG_SHOWN ? -1 : 1;
				if(moved || slot >= 0)
					_selectConfigRow(row);
			}
		}
		else if(step != 0)
		{
			if(!ShowPointer())
				_stepConfigRow(step, stepHeld);
			else if(_scrollList(rowTop, step, CONFIG_SHOWN, rows.size()))
				_updateConfigRows(true);
		}
		else if(WBTN_MINUS_PRESSED || WBTN_PLUS_PRESSED)
			_configSection(WBTN_MINUS_PRESSED ? -1 : 1);
		else
		{
			const int slot = _configSlot();
			if(slot < 0)
			{
				aFrames = -1;
				continue;
			}
			const int r = rowTop + slot;
			const ConfigKind kind = rows[r]->kind;
			if(kind == ROW_SLIDER)
				continue;
			const bool value = kind == ROW_CHOICE || kind == ROW_NUMBER;
			const bool runs = kind == ROW_NUMBER && (rows[r]->hi - rows[r]->lo) / abs(rows[r]->step) >= 50;
			m_btnMgr.noClick(true);
			const bool minus = m_btnMgr.selected(btnRowM[slot]);
			m_btnMgr.noClick();
			int dir = 0;
			if(BTN_A_PRESSED)
			{
				if(kind == ROW_GO)
				{
					m_btnMgr.click(btnRow[slot]);
					const bool stays = rows[r]->cfg == CFG_WELCOME;
					_configGo(r);
					if(stays)
						m_btnMgr.setText(btnRow[slot], _configValue(r));
					continue;
				}
				aFrames = 0;
				aRow = r;
				aMinus = minus;
			}
			else if(aFrames >= 0 && aRow == r && aMinus == minus)
				++aFrames;
			else
				aFrames = -1;// the pointer left it
			const bool side = !value && (BTN_LEFT_PRESSED || BTN_RIGHT_PRESSED);// they switch On/Off too
			if(side || aFrames == 0 || (runs && aFrames >= A_REPEAT_WAIT))
				dir = minus ? -1 : 1;
			if(dir == 0 || kind == ROW_GO)
				continue;
			const bool pressed = side || aFrames == 0;
			_configChange(r, dir);
			m_btnMgr.setText(value ? lblRowVal[slot] : btnRow[slot], _configValue(r));
			if(pressed)
				m_btnMgr.click(!value ? btnRow[slot] : dir < 0 ? btnRowM[slot] : btnRowP[slot]);
		}
	}
	if(custom_titles.loaded())
		custom_titles.unload();
	if(rand_music != m_cfg.getBool("GENERAL", "randomize_music"))
		MusicPlayer.Init(m_cfg, m_musicDir, fmt("%s/music", m_themeDataDir.c_str()));
	if(!m_refreshGameList && (hq_covers != m_cfg.getBool("GENERAL", "cover_use_hq") || box_mode != m_cfg.getBool("GENERAL", "box_mode")))
		_initCF();
	_hideConfigMain();
}

void CMenu::_initConfigMenu()
{

	_addUserLabels(m_configLblUser, ARRAY_SIZE(m_configLblUser), "CONFIG");
	m_configLblTitle = _addLabel("CONFIG/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
	m_configBtnBack = _addButton("CONFIG/BACK_BTN", theme.btnFont, L"", 420, 400, 200, 48, theme.btnFontColor);
	
	/* the list, in the settings background's panel, with Select Series' places for its bar: 30 from
	   the screen's sides, from 105 to 385. Its rows look like the first one of the other settings
	   menus ([CONFIG/LINE1...]), its headings like the title */
	const int left = 30, top = 105, barW = 36;
	const int barX = 640 - left - barW;
	const int ctrlX = barX - 12 - CONTROL_W;
	const int labelX = left + 5;
	/* the headings are in the bold font, a quarter larger than the rows */
	SFont headingFont = theme.lblFont;
	headingFont.fSize = headingFont.fSize * 5 / 4;
	headingFont = _boldFont(headingFont);
	headingFont.lineSpacing = headingFont.fSize;
	for(int i = 0; i < CONFIG_SHOWN; ++i)
	{
		const int y = top + i * (ROW_H + ROW_GAP);
		const string row(fmt("CONFIG/ROW%i", i + 1));
		TexData valTex = _texture("CONFIG/LINE1_VAL", "background_texture", theme.btnTexC);
		lblHeading[i] = _addLabel((row + "_HEADING").c_str(), headingFont, L"", labelX, y, barX - 12 - labelX, ROW_H, m_theme.getColor("CONFIG/TITLE", "color", theme.titleFontColor), FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
		lblRow[i] = _addLabel(row.c_str(), theme.lblFont, L"", labelX, y, ctrlX - 8 - labelX, ROW_H, m_theme.getColor("CONFIG/LINE1", "color", theme.lblFontColor), FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
		btnRow[i] = _addButton((row + "_BTN").c_str(), theme.btnFont, L"", ctrlX, y, CONTROL_W, ROW_H, theme.btnFontColor);
		_setBtnLook(btnRow[i], "CONFIG/LINE1_BTN", theme.btnFontColor);
		lblRowVal[i] = _addLabel((row + "_VAL").c_str(), theme.btnFont, L"", ctrlX + ROW_H, y, CONTROL_W - 2 * ROW_H, ROW_H, m_theme.getColor("CONFIG/LINE1_VAL", "color", theme.btnFontColor), FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, valTex);
		btnRowM[i] = _addPicButton((row + "_MINUS").c_str(), theme.btnTexMinus, theme.btnTexMinusS, ctrlX, y, ROW_H, ROW_H);
		_setPicBtnLook(btnRowM[i], "CONFIG/LINE1_MINUS", theme.btnTexMinus, theme.btnTexMinusS);
		btnRowP[i] = _addPicButton((row + "_PLUS").c_str(), theme.btnTexPlus, theme.btnTexPlusS, ctrlX + CONTROL_W - ROW_H, y, ROW_H, ROW_H);
		_setPicBtnLook(btnRowP[i], "CONFIG/LINE1_PLUS", theme.btnTexPlus, theme.btnTexPlusS);
		_setSpinner(btnRowM[i], lblRowVal[i], btnRowP[i], "CONFIG/LINE1_VAL");
		_initSlider(rowSlider[i], (row + "_SLIDER").c_str(), (row + "_KNOB").c_str(), ctrlX, y, CONTROL_W, ROW_H);
		_setHideAnim(lblHeading[i], "CONFIG/LINE1", 50, 0, -2.f, 0.f);
		_setHideAnim(lblRow[i], "CONFIG/LINE1", 50, 0, -2.f, 0.f);
		_setHideAnim(btnRow[i], "CONFIG/LINE1_BTN", -50, 0, 1.f, 0.f);
		_setHideAnim(lblRowVal[i], "CONFIG/LINE1_VAL", -50, 0, 1.f, 0.f);
		_setHideAnim(btnRowM[i], "CONFIG/LINE1_MINUS", -50, 0, 1.f, 0.f);
		_setHideAnim(btnRowP[i], "CONFIG/LINE1_PLUS", -50, 0, 1.f, 0.f);
	}
	_initScrollBar(m_configBar, barX, top, barW, CONFIG_SHOWN * (ROW_H + ROW_GAP) - ROW_GAP);

	/* the rows of the other settings menus */
	m_configLbl1 = _addLabel("CONFIG/LINE1", theme.lblFont, L"", 20, 125, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	m_configBtn1 = _addButton("CONFIG/LINE1_BTN", theme.btnFont, L"", 420, 130, 200, 48, theme.btnFontColor);
	m_configLbl2 = _addLabel("CONFIG/LINE2", theme.lblFont, L"", 20, 185, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	m_configBtn2 = _addButton("CONFIG/LINE2_BTN", theme.btnFont, L"", 420, 190, 200, 48, theme.btnFontColor);
	m_configLbl3 = _addLabel("CONFIG/LINE3", theme.lblFont, L"", 20, 245, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	m_configBtn3 = _addButton("CONFIG/LINE3_BTN", theme.btnFont, L"", 420, 250, 200, 48, theme.btnFontColor);
	m_configLbl4 = _addLabel("CONFIG/LINE4", theme.lblFont, L"", 20, 305, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	m_configBtn4 = _addButton("CONFIG/LINE4_BTN", theme.btnFont, L"", 420, 310, 200, 48, theme.btnFontColor);
	
	m_configLbl1Val = _addLabel("CONFIG/LINE1_VAL", theme.btnFont, L"", 468, 130, 104, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);
	m_configBtn1M = _addPicButton("CONFIG/LINE1_MINUS", theme.btnTexMinus, theme.btnTexMinusS, 420, 130, 48, 48);
	m_configBtn1P = _addPicButton("CONFIG/LINE1_PLUS", theme.btnTexPlus, theme.btnTexPlusS, 572, 130, 48, 48);
	_setSpinner(m_configBtn1M, m_configLbl1Val, m_configBtn1P, "CONFIG/LINE1_VAL");
	m_configLbl2Val = _addLabel("CONFIG/LINE2_VAL", theme.btnFont, L"", 468, 190, 104, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);
	m_configBtn2M = _addPicButton("CONFIG/LINE2_MINUS", theme.btnTexMinus, theme.btnTexMinusS, 420, 190, 48, 48);
	m_configBtn2P = _addPicButton("CONFIG/LINE2_PLUS", theme.btnTexPlus, theme.btnTexPlusS, 572, 190, 48, 48);
	_setSpinner(m_configBtn2M, m_configLbl2Val, m_configBtn2P, "CONFIG/LINE2_VAL");
	m_configLbl3Val = _addLabel("CONFIG/LINE3_VAL", theme.btnFont, L"", 468, 250, 104, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);
	m_configBtn3M = _addPicButton("CONFIG/LINE3_MINUS", theme.btnTexMinus, theme.btnTexMinusS, 420, 250, 48, 48);
	m_configBtn3P = _addPicButton("CONFIG/LINE3_PLUS", theme.btnTexPlus, theme.btnTexPlusS, 572, 250, 48, 48);
	_setSpinner(m_configBtn3M, m_configLbl3Val, m_configBtn3P, "CONFIG/LINE3_VAL");
	m_configLbl4Val = _addLabel("CONFIG/LINE4_VAL", theme.btnFont, L"", 468, 310, 104, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);
	m_configBtn4M = _addPicButton("CONFIG/LINE4_MINUS", theme.btnTexMinus, theme.btnTexMinusS, 420, 310, 48, 48);
	m_configBtn4P = _addPicButton("CONFIG/LINE4_PLUS", theme.btnTexPlus, theme.btnTexPlusS, 572, 310, 48, 48);
	_setSpinner(m_configBtn4M, m_configLbl4Val, m_configBtn4P, "CONFIG/LINE4_VAL");

	_setHideAnim(m_configLbl1, "CONFIG/LINE1", 50, 0, -2.f, 0.f);
	_setHideAnim(m_configBtn1, "CONFIG/LINE1_BTN", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configLbl2, "CONFIG/LINE2", 50, 0, -2.f, 0.f);
	_setHideAnim(m_configBtn2, "CONFIG/LINE2_BTN", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configLbl3, "CONFIG/LINE3", 50, 0, -2.f, 0.f);
	_setHideAnim(m_configBtn3, "CONFIG/LINE3_BTN", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configLbl4, "CONFIG/LINE4", 50, 0, -2.f, 0.f);
	_setHideAnim(m_configBtn4, "CONFIG/LINE4_BTN", -50, 0, 1.f, 0.f);
	
	_setHideAnim(m_configLbl1Val, "CONFIG/LINE1_VAL", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn1M, "CONFIG/LINE1_MINUS", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn1P, "CONFIG/LINE1_PLUS", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configLbl2Val, "CONFIG/LINE2_VAL", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn2M, "CONFIG/LINE2_MINUS", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn2P, "CONFIG/LINE2_PLUS", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configLbl3Val, "CONFIG/LINE3_VAL", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn3M, "CONFIG/LINE3_MINUS", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn3P, "CONFIG/LINE3_PLUS", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configLbl4Val, "CONFIG/LINE4_VAL", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn4M, "CONFIG/LINE4_MINUS", -50, 0, 1.f, 0.f);
	_setHideAnim(m_configBtn4P, "CONFIG/LINE4_PLUS", -50, 0, 1.f, 0.f);
	
	_setHideAnim(m_configLblTitle, "CONFIG/TITLE", 0, 0, -2.f, 0.f);
	_setHideAnim(m_configBtnBack, "CONFIG/BACK_BTN", 0, 0, 1.f, -1.f);

	_hideConfigMain(true);
	_textConfig();
}

void CMenu::_textConfig(void)
{
	m_btnMgr.setText(m_configLblTitle, _t("cfg1", L"Settings"));
	m_btnMgr.setText(m_configBtnBack, _t("cfg10", L"Back"));
}
