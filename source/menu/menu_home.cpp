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
#include "stream/StreamPlayer.hpp"
#include "wstringEx/wstringEx.hpp"

/* opening the Home menu readies the stream, and HOME in a stream keeps it, for this long */
#define STREAM_PREPARED_MS	30000

/* home menu */
s16 m_homeLblTitle;
s16 m_homeLblUser[4];

s16 m_homeBtnReloadCache;
s16 m_homeBtnStream;
s16 m_homeBtnLogo;// wiiflow logo in the title bar - shows the credits

s16 m_homeBtnShutdown;
s16 m_homeBtnWiiMenu;
static ProfileIcon homeIcon;// left of the name
static s16 lblHomeIcon;
static s16 btnHomeProfile;// the name, and the icon under the pointer: the Profile page (not for the Guest, who has the title)
#define HOME_ICON_W	36
#define HOME_ICON_H	44
s16 m_homeBtnLogOut;// Switch User: the login screen
s16 m_homeBtnTheme;// opens the theme menu; where Exit To was (Exit To is in the settings now)

s16 m_homeLblBattery;

/* exit to menu */
s16 m_exittoLblTitle;
s16 m_exittoLblUser[4];
s16 m_homeBtnExitToHBC;
s16 m_homeBtnExitToMenu;
s16 m_homeBtnExitToNeek;
s16 m_homeBtnExitToPriiloader;
s16 m_homeBtnExitToBootmii;

static const wstringEx PLAYER_BATTERY_LABEL("P1 %003.f%% | P2 %003.f%% | P3 %003.f%% | P4 %003.f%%");

/* Home pressed in a menu. Call it with that menu hidden. Inside the Home menu (one of its
   submenus) it closes the Home menu; elsewhere it shows the Home menu on top. true: the calling
   menu has to close too (leaving the Home menu, exiting, reloading, or the games list changes).
   With nobody logged in there's no Home menu, but the console can be turned off */
bool CMenu::_homeFromMenu(void)
{
	if(m_user.empty() && !isWiiVC)
	{
		_askShutDown();
		m_homeClose = false;
		SetupInput();
		return m_exit;
	}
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

bool CMenu::_Home(void)
{
	m_homeDepth++;
	m_homeClose = false;
	_showHome();// its background gets its memory before the stream does
	_prepareStream();
	bool fromStream = false;// opened with HOME from a stream: HOME goes back to it
	/* HOME closes this menu. false: it's still open */
	auto closeWithHome = [&]()
	{
		m_homeClose = false;
		if(!fromStream || m_exit)
			return true;
		StreamEnd end = _playStream(true);
		fromStream = end == STREAM_HOME;
		if(end == STREAM_CLOSED)
			return true;
		_showHome();
		return false;
	};
	SetupInput();
	/* start on Shutdown */
	m_btnMgr.deselect();
	if(!m_locked)
		m_btnMgr.setSelected(m_homeBtnShutdown);
	else if(_streamsSet())
		m_btnMgr.setSelected(m_homeBtnStream);

	while(!m_exit)
	{
		/* battery gets refreshed in here... */
		_mainLoopCommon();
		if(StreamPlayer.IdleFor() > STREAM_PREPARED_MS)// not wanted after all
			StreamPlayer.Close();
		if(m_homeClose)// Home pressed in a submenu
		{
			if(closeWithHome())
				break;
			continue;
		}
		/* and it always changes so... */
		m_btnMgr.setText(m_homeLblBattery, wfmt(PLAYER_BATTERY_LABEL, min((float)wd[0]->battery_level, 100.f),
			min((float)wd[1]->battery_level, 100.f), min((float)wd[2]->battery_level, 100.f), min((float)wd[3]->battery_level, 100.f)));
		if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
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
				if(_askShutDown())
					break;
				if(m_homeClose)
				{
					if(closeWithHome())
						break;
					continue;
				}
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
				{
					if(closeWithHome())
						break;
					continue;
				}
				_showHome();
			}
			else if(m_btnMgr.selected(m_homeBtnLogOut))
			{
				_hideHome();
				if(_switchUser() || m_exit)
					break;// back to where the Home menu was opened
				if(m_homeClose)
				{
					if(closeWithHome())
						break;
					continue;
				}
				_showHome();
			}
			else if(m_btnMgr.selected(btnHomeProfile))
			{
				_hideHome();
				_profilePage(m_user);
				if(m_user.empty() && !m_exit && (_switchUser() || m_exit))// deleted: someone else has to log in
					break;
				if(m_homeClose)
				{
					if(closeWithHome())
						break;
					continue;
				}
				_showHome();
			}
			else if(m_btnMgr.selected(m_homeBtnTheme))
			{
				_hideHome();
				_ThemeMenu();
				if(m_homeClose)
				{
					if(closeWithHome())
						break;
					continue;
				}
				_showHome();
			}
			else if(m_btnMgr.selected(m_homeBtnStream))
			{
				StreamEnd end = _playStream(fromStream);
				fromStream = end == STREAM_HOME;
				if(end == STREAM_CLOSED)// back to where the Home menu was opened
					break;
				_showHome();
			}
		}
		else if(BTN_HOME_PRESSED)
		{
			_shortcutClick();
			if(BTN_B_HELD)// reboot wiiflow if B button held and HOME button pressed.
			{
				m_reload = true;
				m_exit = true;// leave every open menu
				break;
			}
			if(closeWithHome())// Home again closes the Home menu
				break;
		}
		else if(BTN_B_PRESSED)
			{
				_shortcutClick();
				break;
			}
	}

	m_homeDepth--;
	m_homeClose = false;
	StreamPlayer.Close();
	_hideHome();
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
			_shortcutClick();
			_hideExitTo();
			if(_homeFromMenu())
				break;
			_showExitTo();
		}
		else if(BTN_B_PRESSED)
			{
				_shortcutClick();
				break;
			}
	}
	_hideExitTo();
	return m_exit;
}

/* off, as the settings say: in standby with the network on (WiiConnect24), or without */
void CMenu::_shutDown(void)
{
	exitHandler(m_cfg.getBool("GENERAL", "idle_standby", false) ? SHUTDOWN_IDLE : SHUTDOWN_STANDBY);
}

/* true: it's going off */
bool CMenu::_askShutDown(void)
{
	if(!_confirm(_t("shutdown5", L"Shut down the console?"), _t("yes", L"Yes"), _t("no", L"No")))
		return false;
	_shutDown();
	return true;
}

void CMenu::_showHome(void)
{
	_setBg("HOME/BG");
	/* the user's icon and name, together in the middle */
	const wstringEx title = _homeTitle();
	const bool icon = !m_user.empty() && _loadIcon(homeIcon, _userIcon(m_user), HOME_ICON_W, HOME_ICON_H, ICON_CENTRED);
	const SFont font = _font("HOME/TITLE", "font", theme.titleFont);
	const int gap = 8, width = font.font != NULL ? font.font->getWidth(title.c_str(), font.fSize) : 0;
	const int x = m_theme.getInt("HOME/TITLE", "x", 0) + m_theme.getInt("HOME/TITLE", "width", 640) / 2 + (icon ? (HOME_ICON_W + gap) / 2 : 0);
	const int y = m_theme.getInt("HOME/TITLE", "y", 10) + m_theme.getInt("HOME/TITLE", "height", 60) / 2;
	const s16 name = m_user.empty() || m_user == USERS_GUEST ? m_homeLblTitle : btnHomeProfile;
	m_btnMgr.setText(name, title);
	m_btnMgr.setPosition(name, x, y);
	m_btnMgr.show(name);
	if(icon)
		_showIcon(lblHomeIcon, homeIcon, x - width / 2 - gap - HOME_ICON_W / 2, m_theme.getInt("HOME/ICON", "y", 51));// the middle of the frame
	else
		m_btnMgr.hide(lblHomeIcon, true);// its picture is gone

	if(!m_locked)
	{	
		m_btnMgr.show(m_homeBtnShutdown);
		if(!isWiiVC)
			m_btnMgr.show(m_homeBtnWiiMenu);
		if(!m_user.empty())// it's the user's own
			m_btnMgr.show(m_homeBtnTheme);
		m_btnMgr.show(m_homeBtnReloadCache);
		m_btnMgr.show(m_homeBtnLogo);
	}
	if(_streamsSet())
		m_btnMgr.show(m_homeBtnStream);
	if(!m_user.empty())
		m_btnMgr.show(m_homeBtnLogOut);

	m_btnMgr.show(m_homeLblBattery);

	for(u8 i = 0; i < ARRAY_SIZE(m_homeLblUser); ++i)
		if(m_homeLblUser[i] != -1)
			m_btnMgr.show(m_homeLblUser[i]);
}

void CMenu::_showExitTo(void)
{
	_setBg("EXIT_TO/BG", "HOME/BG");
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

void CMenu::_hideHome(bool instant)
{
	m_btnMgr.hide(m_homeLblTitle, instant);
	m_btnMgr.hide(btnHomeProfile, instant);
	m_btnMgr.hide(lblHomeIcon, instant);

	m_btnMgr.hide(m_homeBtnReloadCache, instant);
	m_btnMgr.hide(m_homeBtnStream, instant);
	m_btnMgr.hide(m_homeBtnLogo, instant);

	m_btnMgr.hide(m_homeBtnShutdown, instant);
	m_btnMgr.hide(m_homeBtnWiiMenu, instant);
	m_btnMgr.hide(m_homeBtnTheme, instant);
	m_btnMgr.hide(m_homeBtnLogOut, instant);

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

void CMenu::_initHomeAndExitToMenu()
{
	
	//Home Menu
	_addUserLabels(m_homeLblUser, ARRAY_SIZE(m_homeLblUser), "HOME");
	m_homeLblTitle = _addLabel("HOME/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);

	_freeIcon(homeIcon);
	lblHomeIcon = _addIconLabel();
	btnHomeProfile = m_btnMgr.addButton(_font("HOME/TITLE", "font", theme.titleFont), L"", 0, 0, 260, 48, m_theme.getColor("HOME/TITLE", "color", theme.titleFontColor), SButtonTextureSet(), theme.clickSound);
	_setHideAnim(btnHomeProfile, "HOME/TITLE", 0, 0, -2.f, 0.f);

	/* one column, top to bottom: shutdown, stream, theme, reload cache, log out. Wii Menu is the small button in
	   the title bar, right of the title. Themes set the two places as HOME/WII_MENU (under Shutdown)
	   and HOME/PLUGINS (title bar), from the buttons that were there before. Without a stream server
	   there's no Stream button: Wii Menu takes the place under Shutdown */
	const bool streams = _streamsSet();
	SFont smallFont = theme.txtFont;
	smallFont.lineSpacing = smallFont.fSize;// text is centred on its line height: the text font's taller lines sit it too low
	auto addColumnBtn = [&]() { return _addButton("HOME/WII_MENU", theme.btnFont, L"", 195, 196, 250, 48, theme.btnFontColor); };
	auto addTitleBarBtn = [&]() { return _addButton("HOME/PLUGINS", smallFont, L"", 540, 25, 80, 30, theme.btnFontColor); };
	m_homeBtnShutdown = _addButton("HOME/SHUTDOWN", theme.btnFont, L"", 180, 120, 280, 58, theme.btnFontColor);// larger, the main option
	m_homeBtnStream = streams ? addColumnBtn() : addTitleBarBtn();
	m_homeBtnWiiMenu = streams ? addTitleBarBtn() : addColumnBtn();
	m_homeBtnTheme = _addButton("HOME/EXIT_TO", theme.btnFont, L"", 195, 262, 250, 48, theme.btnFontColor);// themes set its place as Exit To, which was there before
	m_homeBtnReloadCache = _addButton("HOME/RELOAD_CACHE", theme.btnFont, L"", 195, 328, 250, 48, theme.btnFontColor);

	m_homeBtnLogOut = _addButton("HOME/LOG_OUT", theme.btnFont, L"", 210, 345, 220, 48, theme.btnFontColor);

	/* wiiflow logo at the left of the title bar; pointer only, shows the credits */
	m_homeBtnLogo = _addPicButton("HOME/LOGO", "blank.png", "buttons/home_logo_s.png", 24, 20, 119, 38);
	m_btnMgr.setPointerOnly(m_homeBtnLogo);

	m_homeLblBattery = _addLabel("HOME/BATTERY", theme.btnFont, L"", 0, 420, 640, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);

	_setHideAnim(m_homeLblTitle, "HOME/TITLE", 0, 0, -2.f, 0.f);

	_setHideAnim(m_homeBtnShutdown, "HOME/SHUTDOWN", -50, 0, 1.f, 0.f);
	_setHideAnim(streams ? m_homeBtnStream : m_homeBtnWiiMenu, "HOME/WII_MENU", -50, 0, 1.f, 0.f);
	_setHideAnim(m_homeBtnTheme, "HOME/EXIT_TO", -50, 0, 1.f, 0.f);
	_setHideAnim(m_homeBtnReloadCache, "HOME/RELOAD_CACHE", -50, 0, 1.f, 0.f);

	_setHideAnim(m_homeBtnLogOut, "HOME/LOG_OUT", -50, 0, 1.f, 0.f);

	_setHideAnim(streams ? m_homeBtnWiiMenu : m_homeBtnStream, "HOME/PLUGINS", 0, 0, -2.f, 0.f);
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
	
}

/* who is logged in (the version is in the credits) */
wstringEx CMenu::_homeTitle(void)
{
	if(m_user.empty())
		return wstringEx(APP_NAME);
	return m_user == USERS_GUEST ? _t("users2", L"Guest") : wstringEx(m_user);
}

void CMenu::_textHome(void)
{
	m_btnMgr.setText(m_homeLblTitle, _homeTitle());
	m_btnMgr.setText(m_homeBtnLogOut, _t("home19", L"Switch User"));
	m_btnMgr.setText(m_homeBtnReloadCache, _t("home2", L"Reload Cache"));
	m_btnMgr.setText(m_homeBtnStream, _t("home16", L"Stream"));

	m_btnMgr.setText(m_homeBtnShutdown, _t("home13", L"Shutdown"));
	m_btnMgr.setText(m_homeBtnWiiMenu, _t("home15", L"Wii Menu"));
	m_btnMgr.setText(m_homeBtnTheme, _t("home18", L"Theme"));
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

/*******************************************************************************/

int CMenu::_cacheCovers()
{
	CoverFlow.stopCoverLoader(true);
	
	u32 total = m_gameList.size();
	m_thrdTotal = total;
	u32 index = 0;
	
	bool smallBox = false;
	if(m_current_view == COVERFLOW_HOMEBREW)
		smallBox = m_cfg.getBool(HOMEBREW_DOMAIN, "smallbox", false);
	else if(m_current_view == COVERFLOW_PLUGIN)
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
	if(smallBox)// homebrew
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
