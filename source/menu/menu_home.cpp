/****************************************************************************
 * Copyright (C) 2013 FIX94
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ****************************************************************************/
#include "menu.hpp"
#include "channel/nand.hpp"
#include "loader/cios.h"
#include "loader/nk.h"
#include "wstringEx/wstringEx.hpp"

/* home menu */
s16 m_homeLblTitle;
s16 m_homeLblUser[4];

s16 m_homeBtnReloadCache;
s16 m_homeBtnSelPlugin;
s16 m_homeBtnLogo;// wiiflow logo in the title bar - shows the credits

s16 m_homeBtnShutdown;
s16 m_homeBtnWiiMenu;
s16 m_homeLblTheme;// theme spinner, where Exit To was (Exit To is in the settings now)
s16 m_homeBtnThemeM;
s16 m_homeBtnThemeP;

s16 m_homeLblBattery;

static vector<string> homeThemes;
static int homeCurTheme = 0;

/* exit to menu */
s16 m_exittoLblTitle;
s16 m_exittoLblUser[4];
s16 m_homeBtnExitToHBC;
s16 m_homeBtnExitToMenu;
s16 m_homeBtnExitToNeek;
s16 m_homeBtnExitToPriiloader;
s16 m_homeBtnExitToBootmii;

/* shutdown menu */
s16 m_shutdownLblQuestion;
s16 m_shutdownBtnFull;
s16 m_shutdownBtnStandby;
s16 m_shutdownBtnCancel;

TexData m_homeBg;
static const wstringEx PLAYER_BATTERY_LABEL("P1 %003.f%% | P2 %003.f%% | P3 %003.f%% | P4 %003.f%%");

/* Home pressed in a menu. Call it with that menu hidden. Inside the Home menu (one of its
   submenus) it closes the Home menu; elsewhere it shows the Home menu on top. true: the calling
   menu has to close too (leaving the Home menu, exiting, reloading, or the games list changes) */
bool CMenu::_homeFromMenu(void)
{
	if(m_homeDepth > 0)
	{
		m_homeClose = true;
		return true;
	}
	bool refresh = m_refreshGameList;
	bool gameSelected = m_gameSelected;// opened over a game's menus: don't draw its banner
	m_gameSelected = false;
	_Home();
	m_gameSelected = gameSelected;
	if(!refresh && m_refreshGameList)// reload cache or plugin choice: the list is reloaded in the games menu
		m_reloadCacheReq = true;
	SetupInput();
	return m_exit || m_reloadCacheReq;
}

/* theme spinner: the new theme is loaded (WiiFlow reloads) when the Home menu closes */
void CMenu::_homeTheme(int direction)
{
	if(homeThemes.empty())
		return;
	homeCurTheme = (homeCurTheme + direction + (int)homeThemes.size()) % (int)homeThemes.size();
	m_themeName = homeThemes[homeCurTheme];
	m_cfg.setString("GENERAL", "theme", m_themeName);
	m_btnMgr.setText(m_homeLblTheme, wstringEx(m_themeName));
}

bool CMenu::_Home(void)
{
	string openTheme = m_themeName;
	listThemes(m_themeDir.c_str(), homeThemes);
	homeCurTheme = 0;
	for(u32 t = 0; t < homeThemes.size(); ++t)
		if(homeThemes[t] == m_themeName)
		{
			homeCurTheme = t;
			break;
		}
	m_homeDepth++;
	m_homeClose = false;
	SetupInput();
	_showHome();
	/* start on Shutdown */
	m_btnMgr.deselect();
	m_btnMgr.setSelected(m_locked ? m_homeBtnSelPlugin : m_homeBtnShutdown);

	while(!m_exit)
	{
		/* battery gets refreshed in here... */
		_mainLoopCommon();
		if(m_homeClose)// Home pressed in a submenu
			break;
		/* and it always changes so... */
		m_btnMgr.setText(m_homeLblBattery, wfmt(PLAYER_BATTERY_LABEL, min((float)wd[0]->battery_level, 100.f),
			min((float)wd[1]->battery_level, 100.f), min((float)wd[2]->battery_level, 100.f), min((float)wd[3]->battery_level, 100.f)));
		if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
		else if(BTN_1_PRESSED)
		{
			//m_theme.load(fmt("%s.ini", m_themeDataDir.c_str()));
			m_theme.save();
			_hideHome();
			_error(_t("savedtheme", L"Theme config saved!"));
			_showHome();
		}
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(m_homeBtnReloadCache))
			{
				if(m_current_view & COVERFLOW_WII)
					m_cfg.setBool(WII_DOMAIN, "update_cache", true);
				if(m_current_view & COVERFLOW_GAMECUBE)
					m_cfg.setBool(GC_DOMAIN, "update_cache", true);
				if(m_current_view & COVERFLOW_CHANNEL)
					m_cfg.setBool(CHANNEL_DOMAIN, "update_cache", true);
				if(m_current_view & COVERFLOW_PLUGIN)
					m_cfg.setBool(PLUGIN_DOMAIN, "update_cache", true);
				if(m_current_view & COVERFLOW_HOMEBREW)
					m_cfg.setBool(HOMEBREW_DOMAIN, "update_cache", true);
				m_refreshGameList = true;
				m_reloadCacheReq = true;
				break;
			}
			else if(m_btnMgr.selected(m_homeBtnShutdown))
			{
				_hideHome();
				_Shutdown();
				if(m_homeClose)
					break;
				_showHome();
			}
			else if(m_btnMgr.selected(m_homeBtnWiiMenu))
			{
				exitHandler(EXIT_TO_MENU);// straight to the wii system menu
				break;
			}
			else if(m_btnMgr.selected(m_homeBtnLogo))
			{
				_hideHome();
				_about();
				if(m_homeClose)
					break;
				_showHome();
			}
			else if(m_btnMgr.selected(m_homeBtnThemeM) || m_btnMgr.selected(m_homeBtnThemeP))
				_homeTheme(m_btnMgr.selected(m_homeBtnThemeP) ? 1 : -1);
			else if(m_btnMgr.selected(m_homeBtnSelPlugin))
			{
				_hideHome();
				_PluginSettings();
				if(m_refreshGameList || m_homeClose)
					break;
				_showHome();
			}
		}
		else if(BTN_HOME_PRESSED)
		{
			if(BTN_B_HELD)// reboot wiiflow if B button held and HOME button pressed.
			{
				m_reload = true;
				m_exit = true;// leave every open menu
				break;
			}
			break;// Home again closes the Home menu
		}
		else if(BTN_B_PRESSED)
			break;
	}

	m_homeDepth--;
	m_homeClose = false;
	_hideHome();
	if(!m_exit && m_themeName != openTheme)
	{
		/* new theme: reload wiiflow with it (main() clears the sourceflow cache first) */
		m_reload = true;
		m_exit = true;
	}
	return m_exit;
}

bool CMenu::_ExitTo(void)
{
	SetupInput();
	_showExitTo();

	while(!m_exit)
	{
		_mainLoopCommon();
		if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
		else if(BTN_A_PRESSED)// note exitHandler sets m_exit = true
		{
			if(m_btnMgr.selected(m_homeBtnExitToHBC))
			{
				exitHandler(EXIT_TO_HBC);
				break;
			}
			else if(m_btnMgr.selected(m_homeBtnExitToMenu))
			{
				exitHandler(EXIT_TO_MENU);
				break;
			}
			else if(m_btnMgr.selected(m_homeBtnExitToPriiloader))
			{
				if(IsOnWiiU())
					exitHandler(EXIT_TO_WIIU);
				else
					exitHandler(EXIT_TO_PRIILOADER);
				break;
			}
			else if(m_btnMgr.selected(m_homeBtnExitToBootmii))
			{
				exitHandler(EXIT_TO_BOOTMII);
				break;
			}
			else if(m_btnMgr.selected(m_homeBtnExitToNeek))
			{
				if(Load_Neek2o_Kernel() && _FindEmuPart(EMU_NAND, false) >= 0)// make sure neek2o and emunand exists
				{
					Sys_SetNeekPath(NandHandle.Get_NandPath());
					exitHandler(EXIT_TO_SMNK2O);
					break;
				}
				else
				{
					_error(_fmt("errneek1", L"Cannot launch neek2o. Verify your neek2o setup"));
					_showExitTo();
				}
			}
		}
		else if(BTN_HOME_PRESSED)
		{
			_hideExitTo();
			if(_homeFromMenu())
				break;
			_showExitTo();
		}
		else if(BTN_B_PRESSED)
			break;
	}
	_hideExitTo();
	return m_exit;
}

void CMenu::_Shutdown(void)
{
	SetupInput();
	_showShutdown();

	while(!m_exit)
	{
		_mainLoopCommon();
		if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
		else if(BTN_B_PRESSED)
			break;
		else if(BTN_HOME_PRESSED)// a Home menu submenu: close the Home menu
		{
			if(_homeFromMenu())
				break;
		}
		else if(BTN_A_PRESSED)// note exitHandler sets m_exit = true
		{
			if(m_btnMgr.selected(m_shutdownBtnFull))
				exitHandler(SHUTDOWN_STANDBY);
			else if(m_btnMgr.selected(m_shutdownBtnStandby))
				exitHandler(SHUTDOWN_IDLE);
			else if(m_btnMgr.selected(m_shutdownBtnCancel))
				break;
		}
	}
	_hideShutdown();
}

void CMenu::_showHome(void)
{
	_setBg(m_homeBg, m_homeBg);
	m_btnMgr.show(m_homeLblTitle);

	if(!m_locked)
	{	
		m_btnMgr.show(m_homeBtnShutdown);
		if(!isWiiVC)
			m_btnMgr.show(m_homeBtnWiiMenu);
		m_btnMgr.show(m_homeLblTheme);
		m_btnMgr.show(m_homeBtnThemeM);
		m_btnMgr.show(m_homeBtnThemeP);
		m_btnMgr.show(m_homeBtnReloadCache);
		m_btnMgr.show(m_homeBtnLogo);
	}
	m_btnMgr.show(m_homeBtnSelPlugin);

	m_btnMgr.show(m_homeLblBattery);

	for(u8 i = 0; i < ARRAY_SIZE(m_homeLblUser); ++i)
		if(m_homeLblUser[i] != -1)
			m_btnMgr.show(m_homeLblUser[i]);
}

void CMenu::_showExitTo(void)
{
	_setBg(m_homeBg, m_homeBg);
	m_btnMgr.show(m_exittoLblTitle);

	m_btnMgr.show(m_homeBtnExitToHBC);
	m_btnMgr.show(m_homeBtnExitToMenu);
	m_btnMgr.show(m_homeBtnExitToNeek);
	m_btnMgr.show(m_homeBtnExitToPriiloader);// exit to wii u on wii u
	if(IsOnWiiU() == false)
		m_btnMgr.show(m_homeBtnExitToBootmii);

	for(u8 i = 0; i < ARRAY_SIZE(m_exittoLblUser); ++i)
		if(m_exittoLblUser[i] != -1)
			m_btnMgr.show(m_exittoLblUser[i]);
}

void CMenu::_showShutdown(void)
{
	_setBg(m_homeBg, m_homeBg);

	m_btnMgr.show(m_shutdownLblQuestion);
	m_btnMgr.show(m_shutdownBtnFull);
	if(IsOnWiiU() == false)
		m_btnMgr.show(m_shutdownBtnStandby);
	m_btnMgr.show(m_shutdownBtnCancel);
}

void CMenu::_hideHome(bool instant)
{
	m_btnMgr.hide(m_homeLblTitle, instant);

	m_btnMgr.hide(m_homeBtnReloadCache, instant);
	m_btnMgr.hide(m_homeBtnSelPlugin, instant);
	m_btnMgr.hide(m_homeBtnLogo, instant);

	m_btnMgr.hide(m_homeBtnShutdown, instant);
	m_btnMgr.hide(m_homeBtnWiiMenu, instant);
	m_btnMgr.hide(m_homeLblTheme, instant);
	m_btnMgr.hide(m_homeBtnThemeM, instant);
	m_btnMgr.hide(m_homeBtnThemeP, instant);

	m_btnMgr.hide(m_homeLblBattery, instant);

	for(u8 i = 0; i < ARRAY_SIZE(m_homeLblUser); ++i)
		if(m_homeLblUser[i] != -1)
			m_btnMgr.hide(m_homeLblUser[i], instant);
}

void CMenu::_hideExitTo(bool instant)
{
	m_btnMgr.hide(m_exittoLblTitle, instant);

	m_btnMgr.hide(m_homeBtnExitToHBC, instant);
	m_btnMgr.hide(m_homeBtnExitToMenu, instant);
	m_btnMgr.hide(m_homeBtnExitToNeek, instant);
	m_btnMgr.hide(m_homeBtnExitToPriiloader, instant);
	m_btnMgr.hide(m_homeBtnExitToBootmii, instant);

	for(u8 i = 0; i < ARRAY_SIZE(m_exittoLblUser); ++i)
		if(m_exittoLblUser[i] != -1)
			m_btnMgr.hide(m_exittoLblUser[i], instant);
}

void CMenu::_hideShutdown(bool instant)
{
	m_btnMgr.hide(m_shutdownLblQuestion, instant);
	m_btnMgr.hide(m_shutdownBtnFull, instant);
	m_btnMgr.hide(m_shutdownBtnStandby, instant);
	m_btnMgr.hide(m_shutdownBtnCancel, instant);
}

void CMenu::_initHomeAndExitToMenu()
{
	m_homeBg = _texture("HOME/BG", "texture", theme.bg, false);
	
	//Home Menu
	_addUserLabels(m_homeLblUser, ARRAY_SIZE(m_homeLblUser), "HOME");
	m_homeLblTitle = _addLabel("HOME/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);

	/* one column, top to bottom: shutdown, wii menu, theme, reload cache */
	m_homeBtnShutdown = _addButton("HOME/SHUTDOWN", theme.btnFont, L"", 180, 120, 280, 58, theme.btnFontColor);// larger, the main option
	m_homeBtnWiiMenu = _addButton("HOME/WII_MENU", theme.btnFont, L"", 195, 196, 250, 48, theme.btnFontColor);
	/* theme spinner where Exit To was: placed from the theme's HOME/EXIT_TO unless it sets HOME/THEME* */
	int thX = m_theme.getInt("HOME/EXIT_TO", "x", 195);
	int thY = m_theme.getInt("HOME/EXIT_TO", "y", 262);
	int thW = max(m_theme.getInt("HOME/EXIT_TO", "width", 250), 144);
	int thH = m_theme.getInt("HOME/EXIT_TO", "height", 48);
	m_homeBtnThemeM = _addPicButton("HOME/THEME_MINUS", theme.btnTexMinus, theme.btnTexMinusS, thX, thY, thH, thH);
	m_homeLblTheme = _addLabel("HOME/THEME", theme.btnFont, L"", thX + thH, thY, thW - 2 * thH, thH, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);
	m_homeBtnThemeP = _addPicButton("HOME/THEME_PLUS", theme.btnTexPlus, theme.btnTexPlusS, thX + thW - thH, thY, thH, thH);
	m_homeBtnReloadCache = _addButton("HOME/RELOAD_CACHE", theme.btnFont, L"", 195, 328, 250, 48, theme.btnFontColor);

	/* small plugins button in the title bar, right of the title */
	SFont pluginFont = theme.txtFont;
	pluginFont.lineSpacing = pluginFont.fSize;// text is centred on its line height: the text font's taller lines sit it too low
	m_homeBtnSelPlugin = _addButton("HOME/PLUGINS", pluginFont, L"", 540, 25, 80, 30, theme.btnFontColor);

	/* wiiflow logo at the left of the title bar; pointer only, shows the credits */
	TexData texLogo;
	TexData texLogoS;
	TexHandle.fromImageFile(texLogo, fmt("%s/homelogo.png", m_imgsDir.c_str()));
	TexHandle.fromImageFile(texLogoS, fmt("%s/homelogos.png", m_imgsDir.c_str()));
	m_homeBtnLogo = _addPicButton("HOME/LOGO", texLogo, texLogoS, 24, 20, 119, 38);
	m_btnMgr.setPointerOnly(m_homeBtnLogo);

	m_homeLblBattery = _addLabel("HOME/BATTERY", theme.btnFont, L"", 0, 420, 640, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);

	_setHideAnim(m_homeLblTitle, "HOME/TITLE", 0, 0, -2.f, 0.f);

	_setHideAnim(m_homeBtnShutdown, "HOME/SHUTDOWN", -50, 0, 1.f, 0.f);
	_setHideAnim(m_homeBtnWiiMenu, "HOME/WII_MENU", -50, 0, 1.f, 0.f);
	/* the spinner moves like the Exit To button it replaced, unless the theme gives it its own effect */
	{
		int ex = m_theme.getInt("HOME/EXIT_TO", "effect_x", -50);
		int ey = m_theme.getInt("HOME/EXIT_TO", "effect_y", 0);
		float esx = m_theme.getFloat("HOME/EXIT_TO", "effect_scale_x", 1.f);
		float esy = m_theme.getFloat("HOME/EXIT_TO", "effect_scale_y", 0.f);
		_setHideAnim(m_homeBtnThemeM, "HOME/THEME_MINUS", ex, ey, esx, esy);
		_setHideAnim(m_homeLblTheme, "HOME/THEME", ex, ey, esx, esy);
		_setHideAnim(m_homeBtnThemeP, "HOME/THEME_PLUS", ex, ey, esx, esy);
	}
	_setHideAnim(m_homeBtnReloadCache, "HOME/RELOAD_CACHE", -50, 0, 1.f, 0.f);

	_setHideAnim(m_homeBtnSelPlugin, "HOME/PLUGINS", 0, 0, -2.f, 0.f);
	_setHideAnim(m_homeBtnLogo, "HOME/LOGO", 0, 0, -2.f, 0.f);

	_setHideAnim(m_homeLblBattery, "HOME/BATTERY", 0, 0, -2.f, 0.f);

	_textHome();
	_hideHome(true);
	
	//ExitTo Menu
	_addUserLabels(m_exittoLblUser, ARRAY_SIZE(m_exittoLblUser), "EXIT_TO");
	m_exittoLblTitle = _addLabel("EXIT_TO/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);

	m_homeBtnExitToHBC = _addButton("EXIT_TO/HBC", theme.btnFont, L"", 185, 120, 270, 48, theme.btnFontColor);
	m_homeBtnExitToMenu = _addButton("EXIT_TO/MENU", theme.btnFont, L"", 185, 180, 270, 48, theme.btnFontColor);
	m_homeBtnExitToNeek = _addButton("EXIT_TO/NEEK", theme.btnFont, L"", 185, 240, 270, 48, theme.btnFontColor);
	m_homeBtnExitToPriiloader = _addButton("EXIT_TO/PRIILOADER", theme.btnFont, L"", 185, 300, 270, 48, theme.btnFontColor);
	m_homeBtnExitToBootmii = _addButton("EXIT_TO/BOOTMII", theme.btnFont, L"", 185, 360, 270, 48, theme.btnFontColor);

	_setHideAnim(m_exittoLblTitle, "EXIT_TO/TITLE", 0, 0, -2.f, 0.f);

	_setHideAnim(m_homeBtnExitToHBC, "EXIT_TO/HBC", 0, 0, -4.f, 0.f);
	_setHideAnim(m_homeBtnExitToMenu, "EXIT_TO/MENU", 0, 0, -4.f, 0.f);
	_setHideAnim(m_homeBtnExitToPriiloader, "EXIT_TO/PRIILOADER", 0, 0, -4.f, 0.f);
	_setHideAnim(m_homeBtnExitToBootmii, "EXIT_TO/BOOTMII", 0, 0, -4.f, 0.f);
	_setHideAnim(m_homeBtnExitToNeek, "EXIT_TO/NEEK", 0, 0, -4.f, 0.f);

	_textExitTo();
	_hideExitTo(true);
	
	//Shutdown Menu
	m_shutdownLblQuestion = _addLabel("SHUTDOWN/QUESTION", theme.lblFont, L"", 185, 120, 270, 48, theme.lblFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
	m_shutdownBtnFull = _addButton("SHUTDOWN/FULL", theme.btnFont, L"", 185, 180, 270, 48, theme.btnFontColor);
	m_shutdownBtnStandby = _addButton("SHUTDOWN/STANDBY", theme.btnFont, L"", 185, 240, 270, 48, theme.btnFontColor);
	m_shutdownBtnCancel = _addButton("SHUTDOWN/CANCEL", theme.btnFont, L"", 185, 300, 270, 48, theme.btnFontColor);

	_setHideAnim(m_shutdownLblQuestion, "SHUTDOWN/QUESTION", 0, 0, -4.f, 0.f);
	_setHideAnim(m_shutdownBtnFull, "SHUTDOWN/FULL", 0, 0, -4.f, 0.f);
	_setHideAnim(m_shutdownBtnStandby, "SHUTDOWN/STANDBY", 0, 0, -4.f, 0.f);
	_setHideAnim(m_shutdownBtnCancel, "SHUTDOWN/CANCEL", 0, 0, -4.f, 0.f);

	_textShutdown();
	_hideShutdown(true);
}

void CMenu::_textHome(void)
{
	#ifdef COMMITHASH
	m_btnMgr.setText(m_homeLblTitle, wfmt(L"%s %s %s - Fork", APP_NAME, APP_VERSION, COMMITHASH));
	#else
	m_btnMgr.setText(m_homeLblTitle, wfmt(L"%s %s - Fork", APP_NAME, APP_VERSION));
	#endif
	m_btnMgr.setText(m_homeBtnReloadCache, _t("home2", L"Reload Cache"));
	m_btnMgr.setText(m_homeBtnSelPlugin, _t("home14", L"Plugins"));

	m_btnMgr.setText(m_homeBtnShutdown, _t("home13", L"Shutdown"));
	m_btnMgr.setText(m_homeBtnWiiMenu, _t("home15", L"Wii Menu"));
	m_btnMgr.setText(m_homeLblTheme, wstringEx(m_themeName));
}

void CMenu::_textExitTo(void)
{
	m_btnMgr.setText(m_exittoLblTitle, _t("exit_to", L"Exit To"));
	m_btnMgr.setText(m_homeBtnExitToHBC, _t("hbc", L"Homebrew Channel"));
	m_btnMgr.setText(m_homeBtnExitToMenu, _t("menu", L"System Menu"));
	m_btnMgr.setText(m_homeBtnExitToNeek, _t("neek2o", L"neek2o"));
	if(IsOnWiiU())
		m_btnMgr.setText(m_homeBtnExitToPriiloader, _t("wiiu", L"Wii U Menu"));
	else
		m_btnMgr.setText(m_homeBtnExitToPriiloader, _t("prii", L"Priiloader"));
	m_btnMgr.setText(m_homeBtnExitToBootmii, _t("bootmii", L"Bootmii"));
}

void CMenu::_textShutdown(void)
{
	m_btnMgr.setText(m_shutdownLblQuestion, _t("shutdown1", L"Shutdown how?"));
	m_btnMgr.setText(m_shutdownBtnFull, _t("shutdown2", L"Full Shutdown"));
	m_btnMgr.setText(m_shutdownBtnStandby, _t("shutdown3", L"Standby"));
	m_btnMgr.setText(m_shutdownBtnCancel, _t("shutdown4", L"Cancel"));
}
/*******************************************************************************/

int CMenu::_sfCacheCoversNeeded()// for sourceflow
{
	CoverFlow.stopCoverLoader(true);
	
	string coverPath;
	string wfcPath;
	string cachePath = m_cacheDir + "/sourceflow/";
	string gameNameOrID;

	bool smallBox = m_cfg.getBool(SOURCEFLOW_DOMAIN, "smallbox", false);
	int missing = 0;
	
	for(vector<dir_discHdr>::iterator hdr = m_gameList.begin(); hdr != m_gameList.end(); ++hdr)
	{
		/* get cover png path */
		bool blankCover = false;
		bool fullCover = true;
		coverPath.assign(getBoxPath(&(*hdr)));
		if(!fsop_FileExist(coverPath.c_str()) || smallBox)
		{
			fullCover = false;
			coverPath.assign(getFrontPath(&(*hdr)));
			if(!fsop_FileExist(coverPath.c_str()) && !smallBox)
			{
				fullCover = true;
				coverPath.assign(getBlankCoverPath(&(*hdr)));
				blankCover = true;
				if(!fsop_FileExist(coverPath.c_str()))
					continue;
			}
		}

		/* get game name or ID */
		if(!blankCover)
			gameNameOrID.assign(getCoverName(&(*hdr)));
		else
			gameNameOrID.assign(coverPath.substr(coverPath.find_last_of("/") + 1));
		
		/* get cover wfc path */
		if(smallBox)
			wfcPath.assign(cachePath + gameNameOrID + "_small.wfc");
		else
			wfcPath.assign(cachePath + gameNameOrID);
		
		/* if wfc doesn't exist or is flat and have full cover */
		if(!fsop_FileExist(wfcPath.c_str()) || (!CoverFlow.fullCoverCached(wfcPath.c_str()) && fullCover))
			missing++;
	}
	return missing;
}

int CMenu::_cacheCovers()
{
	CoverFlow.stopCoverLoader(true);
	
	u32 total = m_gameList.size();
	m_thrdTotal = total;
	u32 index = 0;
	
	bool smallBox = false;
	if(m_current_view == COVERFLOW_HOMEBREW && !m_sourceflow)
		smallBox = m_cfg.getBool(HOMEBREW_DOMAIN, "smallbox", false);
	else if(m_sourceflow)
		smallBox = m_cfg.getBool(SOURCEFLOW_DOMAIN, "smallbox", false);
	else if(m_current_view == COVERFLOW_PLUGIN && !m_sourceflow)
	{
		if(enabledPluginsCount == 1 && m_plugin.GetEnabledStatus(HB_PMAGIC))
			smallBox = m_cfg.getBool(HOMEBREW_DOMAIN, "smallbox", false);
	}

	for(vector<dir_discHdr>::iterator hdr = m_gameList.begin(); hdr != m_gameList.end(); ++hdr)
	{
		index++;
		update_pThread(index, false);
		m_thrdMessage = wfmt(_fmt("dlmsg31", L"Converting cover %i of %i"), index, total);
		m_thrdMessageAdded = true;
		
		_cacheCover(&(*hdr), smallBox);
		
		/* cache wii and channel banners */
		if(hdr->type == TYPE_WII_GAME || hdr->type == TYPE_CHANNEL || hdr->type == TYPE_EMUCHANNEL)
		{
			CurrentBanner.ClearBanner();
			char cached_banner[256];
			strlcpy(cached_banner, fmt("%s/%s.bnr", m_bnrCacheDir.c_str(), hdr->id), sizeof(cached_banner));
			if(fsop_FileExist(cached_banner))
				continue;
			if(hdr->type == TYPE_WII_GAME)
			{
				_extractBnr(&(*hdr));
			}
			else if(hdr->type == TYPE_CHANNEL || hdr->type == TYPE_EMUCHANNEL)
			{
				ChannelHandle.GetBanner(TITLE_ID(hdr->settings[0], hdr->settings[1]));
			}
			
			if(CurrentBanner.IsValid())
				fsop_WriteFile(cached_banner, CurrentBanner.GetBannerFile(), CurrentBanner.GetBannerFileSize());
		}
	}
	CurrentBanner.ClearBanner();
	CoverFlow.startCoverLoader();
	return 0;
}

int CMenu::_cacheCover(const dir_discHdr *hdr, bool smallBox)// fix hdr
{
	char coverPath[MAX_FAT_PATH];//1024
	char wfcPath[MAX_FAT_PATH+20];
	char cachePath[MAX_FAT_PATH];
	
	/* get cover png path */
	bool blankCover = false;
	bool fullCover = true;
	if(smallBox)// homebrew or sourceflow
	{
		fullCover = false;
		strlcpy(coverPath, getFrontPath(hdr), sizeof(coverPath));
		if(!fsop_FileExist(coverPath))
			return 0;
	}
	else
	{
		strlcpy(coverPath, getBoxPath(hdr), sizeof(coverPath));
		//gprintf("boxpath=%s\n", coverPath);
		if(!fsop_FileExist(coverPath))
		{
			fullCover = false;
			strlcpy(coverPath, getFrontPath(hdr), sizeof(coverPath));
			//gprintf("frontpath=%s\n", coverPath);
			if(!fsop_FileExist(coverPath))
			{
				fullCover = true;
				strlcpy(coverPath, getBlankCoverPath(hdr), sizeof(coverPath));
				//gprintf("blankpath=%s\n", coverPath);
				blankCover = true;
				if(!fsop_FileExist(coverPath))
					return 0;
			}
		}
	}
	
	/* get cache folder path */
	if(hdr->type == TYPE_PLUGIN)
		snprintf(cachePath, sizeof(cachePath), "%s/%s", m_cacheDir.c_str(), m_plugin.GetCoverFolderName(hdr->settings[0]));
	else if(m_sourceflow)
		snprintf(cachePath, sizeof(cachePath), "%s/sourceflow", m_cacheDir.c_str());
	else if(hdr->type == TYPE_HOMEBREW)
		snprintf(cachePath, sizeof(cachePath), "%s/homebrew", m_cacheDir.c_str());
	else
		snprintf(cachePath, sizeof(cachePath), "%s", m_cacheDir.c_str());
	gprintf("cachepath=%s\n", cachePath);

	/* get game name or ID */
	const char *gameNameOrID = NULL;
	if(!blankCover)
		gameNameOrID = getCoverName(hdr);
	else
		gameNameOrID = strrchr(coverPath, '/') + 1;
	gprintf("nameorid=%s\n", gameNameOrID);
	
	/* get cover wfc path */
	if(smallBox)
		snprintf(wfcPath, sizeof(wfcPath), "%s/%s_small.wfc", cachePath, gameNameOrID);
	else
		snprintf(wfcPath, sizeof(wfcPath), "%s/%s.wfc", cachePath, gameNameOrID);
	gprintf("wfcpath=%s\n", wfcPath);
	
	/* if wfc doesn't exist or is flat and have full cover */
	if(!fsop_FileExist(wfcPath) || (!CoverFlow.fullCoverCached(wfcPath) && fullCover))
	{
		// create cache subfolders if needed
		if(!fsop_FolderExist(cachePath))
			fsop_MakeFolder(cachePath);
	
		// create cover texture
		CoverFlow.cacheCoverFile(wfcPath, coverPath, fullCover);
	}
	return 0;
}
