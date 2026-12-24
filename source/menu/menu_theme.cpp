/* The Theme menu, opened from the Home menu: the theme, the music's volume, the soundscape (the sound
   looped under the music) and its volume. Each user has their own (_themeCfg, menu_users.cpp). One
   page, laid out as the settings pages: it uses the theme's CONFIG places, so it fits every theme. */
#include <ogc/lwp_watchdog.h>
#include "menu.hpp"

#define VOLUME_MAX	255
#define PRESS_STEP	5// left/right on a slider: one press
#define HOLD_STEP	2// and per frame while it's held
#define TRACK_H		24
#define KNOB_W		24
#define KNOB_H		40

/* the soundscapes, in the spinner's order: <dir_soundscapes>/<file>.mp3. [GENERAL] soundscape holds the file's name */
static const struct { const char *file; const wchar_t *name; } soundscapes[] = {
	{ "rain", L"Rain" },
	{ "fireplace", L"Fireplace" },
	{ "creek", L"Creek" },
	{ "forest", L"Forest" },
	{ "ocean", L"Ocean" },
	{ "chimes", L"Chimes" }
};

enum { SPIN_THEME, SPIN_SOUNDSCAPE, SPIN_COUNT };
enum { SLIDER_MUSIC, SLIDER_SOUNDSCAPE, SLIDER_COUNT };

static const struct { const char *key; int def; } sliderCfg[SLIDER_COUNT] = {
	{ "sound_volume_music", 255 },
	{ "sound_volume_rain", 64 }// the first soundscape was the rain
};

/* the rows they are in, from 1 */
static const int spinRow[SPIN_COUNT] = { 1, 3 };
static const int sliderRow[SLIDER_COUNT] = { 2, 4 };

static s16 lblTitle;
static s16 btnBack;
static s16 lblSpin[SPIN_COUNT];
static s16 lblSpinVal[SPIN_COUNT];
static s16 btnSpinM[SPIN_COUNT];
static s16 btnSpinP[SPIN_COUNT];
static s16 lblSlider[SLIDER_COUNT];
static s16 btnTrack[SLIDER_COUNT];// what the pointer and the d-pad select
static s16 lblKnob[SLIDER_COUNT];

static TexData knobTex;
static TexData knobTexS;// its slider is selected or held
static struct { int x, y, w, h; } sliderPos[SLIDER_COUNT];// the row's height: the track is thinner
static int sliderVal[SLIDER_COUNT];
static bool knobHot[SLIDER_COUNT];

static int dragSlider = -1;// the slider A holds, by the pointer of
static int dragChan = 0;
static int dragGrab = 0;// where on the knob

static vector<string> themeNames;
static int curTheme = 0;// 0: a random one, then themeNames from 1

/* the spinner's theme, shown by this menu alone: its images are loaded a few a frame, once the
   spinner has been still for a moment */
#define PREVIEW_WAIT	8// frames
static vector<string> lookNames;// the images of this menu
static u32 lookNext = 0;
static int previewWait = -1;// frames to go; -1: nothing to do
static bool previewIni = false;// the ini is loaded, now the images

static int curSoundscape(Config &cfg)
{
	string file = cfg.getString("GENERAL", "soundscape", soundscapes[0].file);
	for(u32 i = 0; i < ARRAY_SIZE(soundscapes); ++i)
		if(file == soundscapes[i].file)
			return i;
	return 0;
}

string CMenu::_soundscapePath(void)
{
	return m_cfg.getString("GENERAL", "dir_soundscapes", "usb1:/WIIFLOW SOUNDSCAPES") + "/" + soundscapes[curSoundscape(_themeCfg())].file + ".mp3";
}

static int knobX(int i)
{
	return sliderPos[i].x + (sliderPos[i].w - KNOB_W) * sliderVal[i] / VOLUME_MAX;
}

void CMenu::_drawThemeKnob(int i, bool hot)
{
	knobHot[i] = hot;
	m_btnMgr.setTexture(lblKnob[i], hot ? knobTexS : knobTex, knobX(i), sliderPos[i].y + (sliderPos[i].h - KNOB_H) / 2, KNOB_W, KNOB_H);
}

/* heard at once */
void CMenu::_setThemeSlider(int i, int volume)
{
	volume = min(max(volume, 0), VOLUME_MAX);
	if(volume == sliderVal[i])
		return;
	sliderVal[i] = volume;
	_themeCfg().setInt("GENERAL", sliderCfg[i].key, volume);
	if(i == SLIDER_MUSIC)
		MusicPlayer.SetMaxVolume(volume);
	else
		MusicPlayer.SetSoundscapeVolume(volume);
	_drawThemeKnob(i, knobHot[i]);
}

/* The sliders: A on one and drag, or left/right while it's selected. Run every frame; true while a
   slider has the A button. */
bool CMenu::_themeSliders(void)
{
	if(dragSlider < 0 && BTN_A_PRESSED)
	{
		for(int chan = WPAD_MAX_WIIMOTES - 1; chan >= 0 && dragSlider < 0; chan--)
		{
			if(!WPadIR_Valid(chan) && !m_show_pointer[chan])
				continue;
			int px = m_cursor[chan].x();
			int py = m_cursor[chan].y();
			for(int i = 0; i < SLIDER_COUNT; ++i)
			{
				if(px < sliderPos[i].x || px >= sliderPos[i].x + sliderPos[i].w || py < sliderPos[i].y || py >= sliderPos[i].y + sliderPos[i].h)
					continue;
				dragSlider = i;
				dragChan = chan;
				dragGrab = px - knobX(i);
				if(dragGrab < 0 || dragGrab >= KNOB_W)// beside the knob: it comes to the pointer
					dragGrab = KNOB_W / 2;
				break;
			}
		}
	}
	else if(dragSlider >= 0 && !BTN_A_HELD)
		dragSlider = -1;

	/* off the screen the slider waits where it was, until the pointer is back or A is let go */
	if(dragSlider >= 0 && (WPadIR_Valid(dragChan) || m_show_pointer[dragChan]))
	{
		int range = sliderPos[dragSlider].w - KNOB_W;
		int pos = min(max(m_cursor[dragChan].x() - dragGrab - sliderPos[dragSlider].x, 0), range);
		if(pos != knobX(dragSlider) - sliderPos[dragSlider].x)// a still pointer doesn't round the volume
			_setThemeSlider(dragSlider, (pos * VOLUME_MAX + range / 2) / range);
	}

	/* both are asked every frame: that's how they notice that the button was let go */
	bool left = BTN_LEFT_REPEAT;
	bool right = BTN_RIGHT_REPEAT;
	int step = 0;
	if(BTN_LEFT_PRESSED || BTN_RIGHT_PRESSED)
		step = BTN_RIGHT_PRESSED ? PRESS_STEP : -PRESS_STEP;
	else if(left != right)
		step = right ? HOLD_STEP : -HOLD_STEP;

	m_btnMgr.noClick(true);// only looking
	for(int i = 0; i < SLIDER_COUNT; ++i)
	{
		bool selected = dragSlider < 0 ? m_btnMgr.selected(btnTrack[i]) : dragSlider == i;
		if(selected != knobHot[i])
			_drawThemeKnob(i, selected);
		if(selected && dragSlider < 0 && step != 0)
			_setThemeSlider(i, sliderVal[i] + step);
	}
	m_btnMgr.noClick();
	return dragSlider >= 0;
}

/* This menu's colours and images, from the shown theme. Its places stay the loaded theme's */
void CMenu::_themeLook(void)
{
	_loadThemeDefaults();
	m_btnMgr.setTextColor(lblTitle, m_theme.getColor("CONFIG/TITLE", "color", theme.titleFontColor));
	_setBtnLook(btnBack, "CONFIG/BACK_BTN", theme.btnFontColor);
	for(int i = 0; i < SPIN_COUNT; ++i)
	{
		string row(fmt("CONFIG/LINE%i", spinRow[i]));
		string val(row + "_VAL");
		m_btnMgr.setTextColor(lblSpin[i], m_theme.getColor(row, "color", theme.lblFontColor));
		m_btnMgr.setTextColor(lblSpinVal[i], m_theme.getColor(val, "color", theme.btnFontColor));
		TexData bg = _texture(val.c_str(), "background_texture", theme.btnTexC);
		m_btnMgr.setTexture(lblSpinVal[i], bg);
		_setPicBtnLook(btnSpinM[i], (row + "_MINUS").c_str(), theme.btnTexMinus, theme.btnTexMinusS);
		_setPicBtnLook(btnSpinP[i], (row + "_PLUS").c_str(), theme.btnTexPlus, theme.btnTexPlusS);
	}
	knobTex = _texture("SOURCE/SERIES_THUMB", "texture", theme.btnTexCS);
	knobTexS = _texture("SOURCE/SERIES_THUMB", "texture_selected", knobTex);
	for(int i = 0; i < SLIDER_COUNT; ++i)
	{
		m_btnMgr.setTextColor(lblSlider[i], m_theme.getColor(fmt("CONFIG/LINE%i", sliderRow[i]), "color", theme.lblFontColor));
		_setBtnLook(btnTrack[i], fmt("THEME/SLIDER%i", i + 1), theme.btnFontColor);
		_drawThemeKnob(i, knobHot[i]);
	}
}

/* Shows the spinner's theme once it's loaded. Run every frame; now: all of it at once */
void CMenu::_themePreview(bool now)
{
	if(previewWait < 0)
		return;
	if(previewWait > 0 && !now)
	{
		--previewWait;
		return;
	}
	const bool own = m_themeName == m_themeLoaded;// back to it: its images are all there
	if(!previewIni)
	{
		if(m_themeShown == m_themeName)// spun away and back
		{
			previewWait = -1;
			return;
		}
		_loadThemeIni();
		previewIni = true;
		lookNext = 0;
		if(!now)
			return;
	}
	m_texSet = own ? &theme.texSet : &theme.nextSet;
	bool done;
	do
		done = _loadSome(lookNames, lookNext);
	while(now && !done);
	if(!done)
		return;
	_themeLook();
	/* no element has the last one's images any more, and the GPU is done with them (render) */
	theme.menuSet.swap(theme.nextSet);
	_freeTexSet(theme.nextSet);
	m_texSet = own ? &theme.texSet : &theme.menuSet;
	string bg = m_theme.getString("CONFIG/BG", "texture");
	if(bg.empty())
		bg = m_theme.getString("MAIN/BG", "texture");
	if(bg.empty() || !_setScreenBg(bg))
		_setScreenBg("background.png");
	previewWait = -1;
	previewIni = false;
}

/* one of the themes, another than not_this if there is one; kept for the next start */
string CMenu::_randomTheme(const string &not_this)
{
	vector<string> themes;
	listThemes(m_themeDir.c_str(), themes);
	const u32 now = (u32)gettime();
	u32 t = (((now ^ now >> 15) * 2654435761u) >> 8) % themes.size();
	if(themes[t] == not_this)// one of the others, each as likely
		t = (t + 1 + (now >> 4) % max(themes.size() - 1, (size_t)1)) % themes.size();
	const string name = themes[t];
	_themeCfg().setString("GENERAL", "random_theme", name);
	m_profile.save();
	gprintf("Random theme: %s\n", name.c_str());
	return name;
}

/* the theme spinner's text */
wstringEx CMenu::_themeLabel(void)
{
	return curTheme == 0 ? _t("cfg735", L"Random") : wstringEx(m_themeName);
}

/* A new theme is shown by this menu alone; the rest gets it when the menu closes (_applyTheme). A
   new soundscape is heard at once */
void CMenu::_themeSpin(int i, int direction)
{
	if(i == SPIN_THEME)
	{
		int count = themeNames.size() + 1;
		curTheme = (curTheme + direction + count) % count;
		m_themeName = curTheme == 0 ? _randomTheme(m_themeName) : themeNames[curTheme - 1];
		_themeCfg().setString("GENERAL", "theme", curTheme == 0 ? RANDOM_THEME : m_themeName);
		m_btnMgr.setText(lblSpinVal[i], _themeLabel());
		/* what was being loaded isn't on the screen */
		_freeTexSet(theme.nextSet);
		previewIni = false;
		previewWait = PREVIEW_WAIT;
	}
	else
	{
		int count = ARRAY_SIZE(soundscapes);
		int soundscape = (curSoundscape(_themeCfg()) + direction + count) % count;
		_themeCfg().setString("GENERAL", "soundscape", soundscapes[soundscape].file);
		m_btnMgr.setText(lblSpinVal[i], soundscapes[soundscape].name);
		MusicPlayer.SetSoundscape(_soundscapePath().c_str());
	}
}

void CMenu::_ThemeMenu(void)
{
	listThemes(m_themeDir.c_str(), themeNames);
	curTheme = 0;
	if(_themeCfg().getString("GENERAL", "theme") != RANDOM_THEME)
		for(u32 t = 0; t < themeNames.size() && curTheme == 0; ++t)
			if(themeNames[t] == m_themeName)
				curTheme = t + 1;
	for(int i = 0; i < SLIDER_COUNT; ++i)
	{
		sliderVal[i] = min(max(_themeCfg().getInt("GENERAL", sliderCfg[i].key, sliderCfg[i].def), 0), VOLUME_MAX);
		_drawThemeKnob(i, false);
	}
	dragSlider = -1;
	previewWait = -1;
	previewIni = false;
	lookNames.clear();
	m_imgNames = &lookNames;
	_themeLook();// all loaded already: only to learn which images they are
	m_imgNames = NULL;

	SetupInput();
	_showThemeMenu();
	while(!m_exit)
	{
		_mainLoopCommon();
		_themePreview();
		bool dragging = _themeSliders();
		if(BTN_HOME_PRESSED)// a Home menu submenu: close the Home menu
		{
			_shortcutClick();
			if(_homeFromMenu())
				break;
		}
		else if(BTN_B_PRESSED)
		{
			_shortcutClick();
			break;
		}
		else if(dragging)
			continue;
		else if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(btnBack))
				break;
			for(int i = 0; i < SPIN_COUNT; ++i)
			{
				if(m_btnMgr.selected(btnSpinP[i]))
					_themeSpin(i, 1);
				else if(m_btnMgr.selected(btnSpinM[i]))
					_themeSpin(i, -1);
			}
		}
	}
	if(!m_exit)
		_themePreview(true);// left before it was there
	_hideThemeMenu();
	m_profile.save();// the user's own settings (nothing to do with nobody logged in)
	if(!m_exit && m_themeName != m_themeLoaded)
		_applyTheme();
}

/* the theme the user's settings ask for; Random: at the login the one that's there will do, another at the
   next start, but a switch to another user has picked a new one (_newRandomTheme) */
string CMenu::_cfgTheme(void)
{
	string name = _themeCfg().getString("GENERAL", "theme", m_themeLoaded);
	if(name == RANDOM_THEME)
		name = m_switchingUser ? _themeCfg().getString("GENERAL", "random_theme", m_themeLoaded) : m_themeLoaded;
	return _themeExists(name) ? name : m_themeLoaded;
}

/* another theme than the one that's there, if the user has Random */
void CMenu::_newRandomTheme(void)
{
	if(_themeCfg().getString("GENERAL", "theme") == RANDOM_THEME)
		_randomTheme(m_themeLoaded);
}

/* everything this menu sets, from the settings of the user who just logged in. Call it with every
   menu hidden */
void CMenu::_applyThemeCfg(void)
{
	Config &cfg = _themeCfg();
	const string name = _cfgTheme();
	if(cfg.getString("GENERAL", "theme") == RANDOM_THEME)
		cfg.setString("GENERAL", "random_theme", name);
	if(name != m_themeLoaded)
	{
		m_themeName = name;
		_loadThemeIni();
		m_texSet = &theme.menuSet;// its images beside the old theme's, as this menu's preview has them
		_applyTheme();
	}
	MusicPlayer.SetMaxVolume(min(max(cfg.getInt("GENERAL", sliderCfg[SLIDER_MUSIC].key, sliderCfg[SLIDER_MUSIC].def), 0), VOLUME_MAX));
	MusicPlayer.SetSoundscapeVolume(min(max(cfg.getInt("GENERAL", sliderCfg[SLIDER_SOUNDSCAPE].key, sliderCfg[SLIDER_SOUNDSCAPE].def), 0), VOLUME_MAX));
	MusicPlayer.SetSoundscape(_soundscapePath().c_str());
}

void CMenu::_showThemeMenu(void)
{
	_setBg("CONFIG/BG");
	m_btnMgr.show(lblTitle);
	m_btnMgr.show(btnBack);
	m_btnMgr.setText(lblSpinVal[SPIN_THEME], _themeLabel());
	m_btnMgr.setText(lblSpinVal[SPIN_SOUNDSCAPE], soundscapes[curSoundscape(_themeCfg())].name);
	for(int i = 0; i < SPIN_COUNT; ++i)
	{
		m_btnMgr.show(lblSpin[i]);
		m_btnMgr.show(lblSpinVal[i]);
		m_btnMgr.show(btnSpinM[i]);
		m_btnMgr.show(btnSpinP[i]);
	}
	for(int i = 0; i < SLIDER_COUNT; ++i)
	{
		m_btnMgr.show(lblSlider[i]);
		m_btnMgr.show(btnTrack[i]);
		m_btnMgr.show(lblKnob[i]);
	}
}

void CMenu::_hideThemeMenu(bool instant)
{
	m_btnMgr.hide(lblTitle, instant);
	m_btnMgr.hide(btnBack, instant);
	for(int i = 0; i < SPIN_COUNT; ++i)
	{
		m_btnMgr.hide(lblSpin[i], instant);
		m_btnMgr.hide(lblSpinVal[i], instant);
		m_btnMgr.hide(btnSpinM[i], instant);
		m_btnMgr.hide(btnSpinP[i], instant);
	}
	for(int i = 0; i < SLIDER_COUNT; ++i)
	{
		m_btnMgr.hide(lblSlider[i], instant);
		m_btnMgr.hide(btnTrack[i], instant);
		m_btnMgr.hide(lblKnob[i], instant);
	}
}

void CMenu::_initThemeMenu(void)
{
	lblTitle = _addLabel("CONFIG/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
	btnBack = _addButton("CONFIG/BACK_BTN", theme.btnFont, L"", 420, 400, 200, 48, theme.btnFontColor);
	_setHideAnim(lblTitle, "CONFIG/TITLE", 0, 0, -2.f, 0.f);
	_setHideAnim(btnBack, "CONFIG/BACK_BTN", 0, 0, 1.f, -1.f);

	for(int i = 0; i < SPIN_COUNT; ++i)
	{
		int y = 70 + 60 * spinRow[i];
		string row(fmt("CONFIG/LINE%i", spinRow[i]));
		string val(row + "_VAL");
		string minus(row + "_MINUS");
		string plus(row + "_PLUS");
		lblSpin[i] = _addLabel(row.c_str(), theme.lblFont, L"", 20, y - 5, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
		lblSpinVal[i] = _addLabel(val.c_str(), theme.btnFont, L"", 468, y, 104, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);
		btnSpinM[i] = _addPicButton(minus.c_str(), theme.btnTexMinus, theme.btnTexMinusS, 420, y, 48, 48);
		btnSpinP[i] = _addPicButton(plus.c_str(), theme.btnTexPlus, theme.btnTexPlusS, 572, y, 48, 48);
		_setHideAnim(lblSpin[i], row.c_str(), 50, 0, -2.f, 0.f);
		_setHideAnim(lblSpinVal[i], val.c_str(), -50, 0, 1.f, 0.f);
		_setHideAnim(btnSpinM[i], minus.c_str(), -50, 0, 1.f, 0.f);
		_setHideAnim(btnSpinP[i], plus.c_str(), -50, 0, 1.f, 0.f);
	}

	/* the sliders, as wide as the settings' spinners there. The knob is the scroll bar's
	   thumb from Select Series */
	knobTex = _texture("SOURCE/SERIES_THUMB", "texture", theme.btnTexCS);
	knobTexS = _texture("SOURCE/SERIES_THUMB", "texture_selected", knobTex);
	for(int i = 0; i < SLIDER_COUNT; ++i)
	{
		int y = 70 + 60 * sliderRow[i];
		string row(fmt("CONFIG/LINE%i", sliderRow[i]));
		string minus(row + "_MINUS");
		string plus(row + "_PLUS");
		sliderPos[i].x = m_theme.getInt(minus, "x", 420);
		sliderPos[i].y = m_theme.getInt(minus, "y", y);
		sliderPos[i].h = m_theme.getInt(minus, "height", 48);
		sliderPos[i].w = max(m_theme.getInt(plus, "x", 572) + m_theme.getInt(plus, "width", 48) - sliderPos[i].x, 4 * KNOB_W);

		string track(fmt("THEME/SLIDER%i", i + 1));
		string knob(fmt("THEME/KNOB%i", i + 1));
		lblSlider[i] = _addLabel(row.c_str(), theme.lblFont, L"", 20, y - 5, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
		btnTrack[i] = _addButton(track.c_str(), theme.btnFont, L"", sliderPos[i].x, sliderPos[i].y + (sliderPos[i].h - TRACK_H) / 2, sliderPos[i].w, TRACK_H, theme.btnFontColor);
		m_btnMgr.setFixedSize(btnTrack[i]);// the knob on it doesn't grow with it
		lblKnob[i] = _addLabel(knob.c_str(), theme.btnFont, L"", sliderPos[i].x, sliderPos[i].y, KNOB_W, KNOB_H, theme.btnFontColor, 0, knobTex);
		_setHideAnim(lblSlider[i], row.c_str(), 50, 0, -2.f, 0.f);
		_setHideAnim(btnTrack[i], track.c_str(), 0, 0, 1.f, -1.f);
		_setHideAnim(lblKnob[i], knob.c_str(), 0, 0, 1.f, -1.f);
	}

	_textThemeMenu();
	_hideThemeMenu(true);
}

void CMenu::_textThemeMenu(void)
{
	m_btnMgr.setText(lblTitle, _t("home18", L"Theme"));
	m_btnMgr.setText(btnBack, _t("cfg10", L"Back"));
	m_btnMgr.setText(lblSpin[SPIN_THEME], _t("home18", L"Theme"));
	m_btnMgr.setText(lblSpin[SPIN_SOUNDSCAPE], _t("thsoundscapes", L"Soundscape"));
	m_btnMgr.setText(lblSlider[SLIDER_MUSIC], _t("thmusic", L"Music Volume"));
	m_btnMgr.setText(lblSlider[SLIDER_SOUNDSCAPE], _t("thsoundscape", L"Soundscape Volume"));
}
