
#include <sys/stat.h>
#include <algorithm>
#include "menu.hpp"
#include "banner/BannerWindow.hpp"
#include "gc/gcdisc.hpp"
#include "gui/WiiMovie.hpp"

//sounds
extern const u8 gc_ogg[];
extern const u32 gc_ogg_size;

bool m_zoom_banner = false;
bool m_banner_loaded = false;
s16 m_gameBtnPlayFull;
s16 m_gameBtnBackFull;
s16 m_gameBtnToggle;
s16 m_gameBtnToggleFull;
s16 m_gameLblSnapBg;
s16 m_gameLblSnapFrame;
s16 m_gameLblBannerFrame;

static inline int loopNum(int i, int s)
{
	return (i + s) % s;
}

void CMenu::_extractBnr(const dir_discHdr *hdr)
{
	u32 size = 0;
	DeviceHandle.OpenWBFS(currentPartition);
	wbfs_disc_t *disc = WBFS_OpenDisc((u8 *) &hdr->id, (char *) hdr->path);
	if(disc != NULL)
	{
		void *bnr = NULL;
		size = wbfs_extract_file(disc, (char*)"opening.bnr", &bnr);
		if(size > 0)
			CurrentBanner.SetBanner((u8*)bnr, size, false, true);
		WBFS_CloseDisc(disc);
	}
	WBFS_Close();
}

void CMenu::_setCurrentItem(const dir_discHdr *hdr)
{
	const char *fn_id = CoverFlow.getFilenameId(hdr);
	if(m_current_view == COVERFLOW_PLUGIN)
	{
		if(hdr->type == TYPE_PLUGIN)
			strncpy(m_plugin.PluginMagicWord, fmt("%08x", hdr->settings[0]), 8);
		else
		{
			if(hdr->type == TYPE_WII_GAME)
				strncpy(m_plugin.PluginMagicWord, WII_PMAGIC, 9);
			else if(hdr->type == TYPE_GC_GAME)
				strncpy(m_plugin.PluginMagicWord, GC_PMAGIC, 9);
			else if(hdr->type == TYPE_CHANNEL)
				strncpy(m_plugin.PluginMagicWord, NAND_PMAGIC, 9);
			else if(hdr->type == TYPE_EMUCHANNEL)
				strncpy(m_plugin.PluginMagicWord, ENAND_PMAGIC, 9);
			else //HOMEBREW
				strncpy(m_plugin.PluginMagicWord, HB_PMAGIC, 9);
		}
		m_cfg.setString(PLUGIN_DOMAIN, _posKey("cur_magic"), m_plugin.PluginMagicWord);
		m_cfg.setString(_posKey("plugin_item"), m_plugin.PluginMagicWord, fn_id);
	}
	else
	{
		m_cfg.setString(_domainFromView(), _posKey("current_item"), fn_id);
		/* a Riivolution mod or game app has its game's ID: also keep which entry it was */
		const RiivModEntry *mod = _riivMod(hdr);
		const GameAppEntry *app = mod == NULL ? _gameApp(hdr) : NULL;
		if(mod != NULL)
			m_cfg.setString(_domainFromView(), _posKey("current_variant"), "riiv:" + mod->xml);
		else if(app != NULL)
			m_cfg.setString(_domainFromView(), _posKey("current_variant"), "app:" + app->folder);
		else
			m_cfg.remove(_domainFromView(), _posKey("current_variant"));
	}
}

/* keepVideo: a trailer playing goes on, behind the game's settings or controller menu */
void CMenu::_hideGame(bool instant, bool keepVideo)
{
	m_previewShown = false;
	m_previewAlpha = 0;
	if(!keepVideo)
		_cleanupVideo();
	m_fa.unload();
	CoverFlow.showCover();

	m_btnMgr.hide(m_gameBtnPlay, instant);
	m_btnMgr.hide(m_gameBtnBack, instant);
	m_btnMgr.hide(m_gameBtnPlayingAs, instant);
	m_btnMgr.hide(m_gameLblPlayingAs, instant);
	m_btnMgr.hide(m_gameBtnPlayFull, instant);
	m_btnMgr.hide(m_gameBtnBackFull, instant);
	m_btnMgr.hide(m_gameBtnControls, instant);
	m_btnMgr.hide(m_gameBtnSettings, instant);
	m_btnMgr.hide(m_gameBtnToggle, instant);
	m_btnMgr.hide(m_gameBtnToggleFull, instant);
	m_btnMgr.hide(m_gameBtnFavoriteOn, instant);
	m_btnMgr.hide(m_gameBtnFavoriteOff, instant);
	m_btnMgr.hide(m_gameLblSnapBg, instant);
	m_btnMgr.hide(m_gameLblSnap, instant);
	m_btnMgr.hide(m_gameLblOverlay, instant);
	m_btnMgr.hide(m_gameLblSnapFrame, instant);
	m_btnMgr.hide(m_gameLblBannerFrame, instant);
	for(u8 i = 0; i < ARRAY_SIZE(m_gameLblUser); ++i)
		if(m_gameLblUser[i] != -1)
			m_btnMgr.hide(m_gameLblUser[i], instant);
}

void CMenu::_showGame(void)
{
	const dir_discHdr *GameHdr = CoverFlow.getHdr();
	const char *FanartPath = NULL;
	
	m_btnMgr.setText(m_gameBtnPlayingAs, _t("gm3", L"Playing as:") + L"\n" + _userLabel());

	/* set fanart path */
	if(GameHdr->type == TYPE_PLUGIN)
		FanartPath = fmt("%s/%s", m_fanartDir.c_str(), m_plugin.GetCoverFolderName(GameHdr->settings[0]));
	else
		FanartPath = fmt("%s", m_fanartDir.c_str());

	/* Load fanart config if available */
	if(m_fa.load(m_cfg, FanartPath, GameHdr))
	{
		const TexData *bg = NULL;
		const TexData *bglq = NULL;
		m_fa.getBackground(bg, bglq);
		_setBg(*bg, *bglq);
		CoverFlow.hideCover();
	}
	else // no fanart config so we show the cover and game menu background
	{
		CoverFlow.showCover();		
		if(customBg)
			_setBg(m_mainCustomBg[curCustBg], m_mainCustomBg[curCustBg]);
		else
			_setBg(m_gameBg, m_gameBgLQ);
	}
}

void CMenu::_cleanupBanner(bool gamechange, bool keepSound)
{
	//banner
	if(!keepSound)
		m_gameSound.FreeMemory();
	_stopGameSoundThread();// stop banner and gamesound loading
	m_previewGameID.clear();
	m_banner.DeleteBanner(gamechange);
	//movie
	_cleanupVideo();
}

void CMenu::_cleanupVideo()
{
	m_video_playing = false;
	movie.DeInit();
}

bool CMenu::_startVideo()
{
	const dir_discHdr *GameHdr = CoverFlow.getHdr();
	const char *videoPath = NULL;
	const char *THP_Path = NULL;
	
	if(GameHdr->type == TYPE_PLUGIN)
	{
		const char *fn = CoverFlow.getFilenameId(GameHdr);//title.ext
		const char *coverDir = m_plugin.GetCoverFolderName(GameHdr->settings[0]);
		videoPath = fmt("%s/%s/%s", m_videoDir.c_str(), coverDir, fn);
		THP_Path = fmt("%s.thp", videoPath);
		if(!fsop_FileExist(THP_Path))
		{
			if(strrchr(videoPath, '.') != NULL)
			{
				*strrchr(videoPath, '.') = '\0';
				THP_Path = fmt("%s.thp", videoPath);
			}
			if(!fsop_FileExist(THP_Path))//default video for all games of this plugin
			{
				videoPath = fmt("%s/%s", m_videoDir.c_str(), m_plugin.PluginMagicWord);// use magic number as the filename
				THP_Path = fmt("%s.thp", videoPath);
			}
		}
	}
	else
	{
		videoPath = fmt("%s/%s.3", m_videoDir.c_str(), GameHdr->id);// try id3 first
		THP_Path = fmt("%s.thp", videoPath);	
		if(!fsop_FileExist(THP_Path))
		{
			videoPath = fmt("%s/%s", m_videoDir.c_str(), GameHdr->id);
			THP_Path = fmt("%s.thp", videoPath);
		}
	}
	if(fsop_FileExist(THP_Path))
	{
		m_gameSound.FreeMemory();
		_stopGameSoundThread();
		m_previewGameID.clear();// its sound is replaced by the trailer's
		m_banner.SetShowBanner(false);
		/* Lets play the movie */
		movie.Init(THP_Path);
		m_gameSound.Load(fmt("%s.ogg", videoPath));
		m_gameSound.SetVolume(m_cfg.getInt("GENERAL", "sound_volume_bnr", 255));
		m_video_playing = true;
		m_gameSound.Play();
		movie.Play(true); //video loops sound doesnt
		return true;
	}
	return false;
}

void CMenu::_game(bool launch)
{
	m_banner_loaded = false;
	bool coverFlipped = false;// the cover's back is shown
	
	dir_discHdr *hdr = (dir_discHdr*)MEM2_alloc(sizeof(dir_discHdr));
	memcpy(hdr, CoverFlow.getHdr(), sizeof(dir_discHdr));
	_setCurrentItem(hdr);
	_updateControlsBtn(hdr);
	_updateSettingsBtn(hdr);
	
	if(hdr->type == TYPE_PLUGIN)
		strncpy(m_plugin.PluginMagicWord, fmt("%08x", hdr->settings[0]), 8);

	m_zoom_banner = m_cfg.getBool(_domainFromView(), "show_full_banner", false);

	if(m_banner.GetZoomSetting() != m_zoom_banner)
		m_banner.ToggleZoom();

	if(m_banner.GetInGameSettings())
		m_banner.ToggleGameSettings();
	m_gameSelected = true;
	s8 startGameSound = -7;
	bool movedGame = false;// left/right moved to this game: its sound may be the one already there
	SetupInput();

	while(!m_exit)
	{
		if(m_fa.isLoaded() && m_fa.isAnimationComplete())
		{
			if(m_fa.noLoop())
			{
				m_fa.unload();
				CoverFlow.showCover();
				if(customBg)
					_setBg(m_mainCustomBg[curCustBg], m_mainCustomBg[curCustBg]);
				else
					_setBg(m_gameBg, m_gameBgLQ);
			}
			else //loop fanart
				m_fa.reset();
		}
		if(startGameSound < 1)
			startGameSound++;

		if(startGameSound == -5)
			_showGame();// this also starts fanart with unloading previous fanart.
			
		if(!launch)	
			_mainLoopCommon(true);
			
		if(startGameSound == 0)
		{
			startGameSound = 1;
			_playGameSound(movedGame);// moved by left/right: the same stand-in sound isn't replayed
			movedGame = false;
		}
		/* the cover's back is shown: any button turns it to the front again, and does nothing
		   else, but left/right: they also move to the next game, as they do with the front shown
		   (below, now that the cover isn't flipped) */
		if(coverFlipped && _anyBtnPressed())
		{
			_shortcutClick();
			CoverFlow.flip(true, false);
			coverFlipped = false;
			m_banner.SetShowBanner(true);
		}
		/* Home menu on top of the game menu */
		else if(BTN_HOME_PRESSED)
		{
			_shortcutClick();
			_hideGame();
			m_banner.SetShowBanner(false);
			m_gameSelected = false;
			bool leave = _homeFromMenu();
			m_gameSelected = true;
			if(leave)
			{
				_cleanupBanner();// also cleans up trailer movie including trailer sound
				break;
			}
			_showGame();
			_updateControlsBtn(hdr);// their images are new after another theme
			_updateSettingsBtn(hdr);
			if(!coverFlipped)
				m_banner.SetShowBanner(true);
		}
		/* exit game selected menu */
		else if(BTN_B_PRESSED)
		{
			_shortcutClick();
			_cleanupBanner();
			break;
		}
		/* play or stop a trailer video */
		else if(BTN_MINUS_PRESSED && !coverFlipped)
		{
			_shortcutClick();
			if(m_video_playing)
			{
				m_video_playing = false;
				movie.DeInit();
				m_gameSound.FreeMemory();
				m_banner.SetShowBanner(true);
				if(!m_gameSound.IsPlaying()) 
					startGameSound = -6;
			}
			else
				_startVideo();
		}
		else if(launch || BTN_A_PRESSED)
		{
			if(m_fa.isLoaded() && ShowPointer())// stop and unload fanart
			{
				m_fa.unload();
				CoverFlow.showCover();
				if(customBg)
					_setBg(m_mainCustomBg[curCustBg], m_mainCustomBg[curCustBg]);
				else
					_setBg(m_gameBg, m_gameBgLQ);
				continue;
			}
			/* the game's controller mappings (greyed out, and never selected, for titles that have none) */
			else if(m_btnMgr.selected(m_gameBtnControls))
			{
				_hideGame(false, true);
				if(m_locked)
				{
					m_banner.SetShowBanner(false);
					_error(_t("errgame15", L"WiiFlow locked! Unlock WiiFlow to use this feature."));
					m_banner.SetShowBanner(true);
				}
				else
				{
					// the mainloop draws the banner, trailer or picture behind it, as in the game's settings
					m_banner.ToggleZoom();
					m_banner.ToggleGameSettings();
					_configControls(hdr);
					m_banner.ToggleGameSettings();
					m_banner.ToggleZoom();
				}
				_showGame();
			}
			/* greyed out, and never selected, for titles with no settings of their own */
			else if(m_btnMgr.selected(m_gameBtnSettings))
			{
				_hideGame(false, true);
				if(m_locked)
				{
					m_banner.SetShowBanner(false);
					_error(_t("errgame15", L"WiiFlow locked! Unlock WiiFlow to use this feature."));
					m_banner.SetShowBanner(true);
				}
				else
				{
					// the mainloop draws the banner, trailer or picture behind the settings
					m_banner.ToggleZoom();//zoom to full
					m_banner.ToggleGameSettings();// dim brightness
					if(hdr->type == TYPE_GC_GAME)
						_configGCGame(hdr);
					else
						_configGame(hdr);
					m_banner.ToggleGameSettings();//reset brightness
					m_banner.ToggleZoom();//de zoom to small
					/*if(m_newGame)
					{
						m_newGame = false;
						startGameSound = 1;
						_playGameSound();
					}*/
				}
				_showGame();
			}
			else if(m_btnMgr.selected(m_gameBtnFavoriteOn) || m_btnMgr.selected(m_gameBtnFavoriteOff))
			{
				GameKeys k;
				_gameKeys(hdr, k);
				if(!_isFavorite(k))
					m_gcfg1.setBool(k.fav(), k.favKey, true);
				else
					m_gcfg1.remove(k.fav(), k.favKey);
				/* the favourites-only list drops it at once; the Favorites series keeps it
				   until it is listed again */
				if(m_favorites && m_series != SERIES_FAVORITES)
					m_refreshGameList = true;
			}
			/* another user, and back to this game */
			else if(m_btnMgr.selected(m_gameBtnPlayingAs))
			{
				_hideGame();
				m_banner.SetShowBanner(false);
				m_gameSelected = false;
				const bool switched = _switchUser();
				m_gameSelected = true;
				if(m_exit || m_reloadCacheReq)
				{
					_cleanupBanner();
					break;
				}
				_showGame();
				_updateControlsBtn(hdr);// their images are new after another theme
				_updateSettingsBtn(hdr);
				m_banner.SetShowBanner(true);
				if(switched && hdr->type == TYPE_PLUGIN)// its picture may be of the user's own save
				{
					startGameSound = -6;
					movedGame = true;// its sound isn't replayed
				}
			}
			else if(m_btnMgr.selected(m_gameBtnBack) || m_btnMgr.selected(m_gameBtnBackFull))
			{
				_cleanupBanner();
				break;
			}
			else if(m_btnMgr.selected(m_gameBtnToggle) || m_btnMgr.selected(m_gameBtnToggleFull))
			{
				m_zoom_banner = m_banner.ToggleZoom();
				m_cfg.setBool(_domainFromView(), "show_full_banner", m_zoom_banner);
				m_show_zone_game = false;
				m_btnMgr.hide(m_gameBtnPlayFull);
				m_btnMgr.hide(m_gameBtnBackFull);
				m_btnMgr.hide(m_gameBtnToggleFull);
			}
			else if(launch || m_btnMgr.selected(m_gameBtnPlay) || m_btnMgr.selected(m_gameBtnPlayFull) || 
					(!ShowPointer() && !m_video_playing && !coverFlipped))
			{
				_hideGame();
				if(isWiiVC && (hdr->type == TYPE_WII_GAME || hdr->type == TYPE_EMUCHANNEL))
				{
					_error(_t("errgame19", L"Can't launch in Wii virtual console mode!"));
					launch = false;
					_showGame();
				}
				else
				{
					_cleanupBanner();
					_launch(hdr);

					if(m_exit)
						break;

					_hideWaitMessage();
					launch = false;

					for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
						WPAD_SetVRes(chan, m_vid.width() + m_cursor[chan].width(), m_vid.height() + m_cursor[chan].height());
					m_gcfg2.unload();
					_showGame();
				}
			}
			else if(!coverFlipped)
			{
				/* A with the pointer on the cover, or anywhere else that isn't a button: show the
				   cover's back (no test of the cover's exact outline, which could miss it) */
				_shortcutClick();
				coverFlipped = true;
				CoverFlow.flip(true, true);
				m_banner.SetShowBanner(false);
			}
		}
		if(!coverFlipped && !m_video_playing)
		{
			/* move to new cover if needed: left/right only */
			if((startGameSound == 1 || startGameSound < -8) && (BTN_RIGHT_REPEAT || RIGHT_STICK_RIGHT) && !CoverFlow.atEnd(1))
			{
				CoverFlow.right();
				startGameSound = -10;
				movedGame = true;
			}
			if((startGameSound == 1 || startGameSound < -8) && (BTN_LEFT_REPEAT || RIGHT_STICK_LEFT) && !CoverFlow.atEnd(-1))
			{
				CoverFlow.left();
				startGameSound = -10;
				movedGame = true;
			}
			if(startGameSound == -10)// if -10 then we moved to new cover
			{
				memcpy(hdr, CoverFlow.getHdr(), sizeof(dir_discHdr));// get new game header
				_setCurrentItem(hdr);
				_updateControlsBtn(hdr);
				_updateSettingsBtn(hdr);
				
				if(hdr->type == TYPE_PLUGIN)
					strncpy(m_plugin.PluginMagicWord, fmt("%08x", hdr->settings[0]), 8);

				if(m_newGame)
				{
					m_newGame = false;
					m_previewGameID.clear();// its banner was downloaded or deleted: load again, even for the same game ID
					startGameSound = 1;
					_playGameSound(true);// left/right: the same stand-in sound isn't replayed
				}
			}
		}
		
		bool showPreview = false;
		if(!m_fa.isLoaded() && !coverFlipped && !m_video_playing)
		{
			if(m_banner_loaded && !m_soundThrdBusy && m_zoom_banner)
			{
				m_btnMgr.show(m_gameBtnPlayFull);
				m_btnMgr.show(m_gameBtnBackFull);
				m_btnMgr.show(m_gameBtnToggleFull);
				
				m_btnMgr.hide(m_gameLblSnapBg, true);
				m_btnMgr.hide(m_gameLblSnap, true);
				m_btnMgr.hide(m_gameLblOverlay, true);
				m_btnMgr.hide(m_gameBtnToggle, true);
				m_btnMgr.hide(m_gameLblSnapFrame, true);
				m_btnMgr.hide(m_gameLblBannerFrame, true);
				
				m_btnMgr.hide(m_gameBtnFavoriteOn);
				m_btnMgr.hide(m_gameBtnFavoriteOff);
				m_btnMgr.hide(m_gameBtnSettings);
				m_btnMgr.hide(m_gameBtnControls);
				m_btnMgr.hide(m_gameBtnPlay);
				m_btnMgr.hide(m_gameBtnBack);
				m_btnMgr.hide(m_gameBtnPlayingAs);
				m_btnMgr.hide(m_gameLblPlayingAs);
				for(u8 i = 0; i < ARRAY_SIZE(m_gameLblUser); ++i)
					if(m_gameLblUser[i] != -1)
						m_btnMgr.hide(m_gameLblUser[i]);
			}
			else
			{
				if((!Auto_hide_icons || m_show_zone_game) && !m_soundThrdBusy)
				{
					m_btnMgr.show(m_gameBtnPlay);
					m_btnMgr.show(m_gameBtnBack);
					_showPlayingAs();
					m_btnMgr.show(m_gameBtnSettings);
					m_btnMgr.show(m_gameBtnControls);
					bool b = _isFavorite(hdr);
					m_btnMgr.show(b ? m_gameBtnFavoriteOn : m_gameBtnFavoriteOff);
					m_btnMgr.hide(b ? m_gameBtnFavoriteOff : m_gameBtnFavoriteOn);
					for(u8 i = 0; i < ARRAY_SIZE(m_gameLblUser); ++i)
						if(m_gameLblUser[i] != -1)
							m_btnMgr.show(m_gameLblUser[i]);
				}
				else if(!m_soundThrdBusy)
				{
					m_btnMgr.hide(m_gameBtnFavoriteOn);
					m_btnMgr.hide(m_gameBtnFavoriteOff);
					m_btnMgr.hide(m_gameBtnSettings);
					m_btnMgr.hide(m_gameBtnControls);
					m_btnMgr.hide(m_gameBtnPlay);
					m_btnMgr.hide(m_gameBtnBack);
					m_btnMgr.hide(m_gameBtnPlayingAs);
					m_btnMgr.hide(m_gameLblPlayingAs);
					for(u8 i = 0; i < ARRAY_SIZE(m_gameLblUser); ++i)
						if (m_gameLblUser[i] != -1)
							m_btnMgr.hide(m_gameLblUser[i]);
				}
				if(m_banner_loaded && !m_soundThrdBusy && !m_zoom_banner)
				{
					m_btnMgr.hide(m_gameBtnPlayFull);
					m_btnMgr.hide(m_gameBtnBackFull);
					m_btnMgr.hide(m_gameBtnToggleFull);
					
					m_btnMgr.hide(m_gameLblSnapBg, true);
					m_btnMgr.hide(m_gameLblSnap, true);
					m_btnMgr.hide(m_gameLblOverlay, true);
					m_btnMgr.hide(m_gameLblSnapFrame, true);
					
					m_btnMgr.show(m_gameBtnToggle);
					m_btnMgr.hide(m_gameLblBannerFrame);// drawn as a preview, without the frame
				}
				if(m_snapshot_loaded && !m_soundThrdBusy)
				{
					m_btnMgr.hide(m_gameBtnPlayFull);
					m_btnMgr.hide(m_gameBtnBackFull);
					m_btnMgr.hide(m_gameBtnToggleFull);
					m_btnMgr.hide(m_gameBtnToggle);
					m_btnMgr.hide(m_gameLblBannerFrame);
					
					/* drawn in front of the box (_drawPreview), without the theme's frame and background */
					showPreview = true;
				}
				if(!m_banner_loaded && !m_snapshot_loaded && !m_soundThrdBusy)
				{
					m_btnMgr.hide(m_gameBtnPlayFull);
					m_btnMgr.hide(m_gameBtnBackFull);
					m_btnMgr.hide(m_gameBtnToggleFull);
					m_btnMgr.hide(m_gameBtnToggle);
					m_btnMgr.hide(m_gameLblSnapBg);
					m_btnMgr.hide(m_gameLblSnap);
					m_btnMgr.hide(m_gameLblOverlay);
					m_btnMgr.hide(m_gameLblSnapFrame);
					m_btnMgr.hide(m_gameLblBannerFrame);
				}
				
			}
		}
		else
		{
			m_btnMgr.hide(m_gameLblSnapFrame);
			m_btnMgr.hide(m_gameLblBannerFrame);
			m_btnMgr.hide(m_gameLblSnapBg);
			m_btnMgr.hide(m_gameLblSnap);
			m_btnMgr.hide(m_gameLblOverlay);
			m_btnMgr.hide(m_gameBtnPlayFull);
			m_btnMgr.hide(m_gameBtnBackFull);
			m_btnMgr.hide(m_gameBtnToggle);
			m_btnMgr.hide(m_gameBtnToggleFull);
			m_btnMgr.hide(m_gameBtnPlay);
			m_btnMgr.hide(m_gameBtnBack);
			m_btnMgr.hide(m_gameBtnPlayingAs);
			m_btnMgr.hide(m_gameLblPlayingAs);
			m_btnMgr.hide(m_gameBtnControls);
			m_btnMgr.hide(m_gameBtnSettings);
			m_btnMgr.hide(m_gameBtnFavoriteOn);
			m_btnMgr.hide(m_gameBtnFavoriteOff);
			
			for(u8 i = 0; i < ARRAY_SIZE(m_gameLblUser); ++i)
				if(m_gameLblUser[i] != -1)
					m_btnMgr.hide(m_gameLblUser[i]);
		}
		/* the preview fades in */
		m_previewShown = showPreview;
		if(!showPreview)
			m_previewAlpha = 0;
		else if(m_previewAlpha < 0xFF)
			m_previewAlpha = m_previewAlpha > 0xFF - 0x20 ? 0xFF : m_previewAlpha + 0x20;
	}
	if(coverFlipped)
		CoverFlow.flip(true, false);
	m_previewShown = false;
	m_snapshot_loaded = false;
	TexData emptyTex;
	m_btnMgr.setTexture(m_gameLblSnap, emptyTex);
	m_btnMgr.setTexture(m_gameLblOverlay, emptyTex);
	TexHandle.Cleanup(m_game_snap);
	TexHandle.Cleanup(m_game_overlay);
	m_gameSelected = false;
	MEM2_free(hdr);
	_hideGame();
}

/* The favourite, controller and settings buttons' places (x, y, width, height), left to right:
   the theme's favourite, settings and delete buttons' places, so settings is rightmost, where
   delete was. When the theme has a panel around them (a GAME/USERn label) and they're in a row,
   they're spread evenly across it, with as much room between them as at its sides, and the panel
   is made as tall as that leaves room above and below them. The theme's ini is unchanged. */
void CMenu::_layoutGameButtons(int slots[3][4])
{
	const char *doms[3] = { "GAME/FAVORITE_ON", "GAME/SETTINGS_BTN", "GAME/DELETE_BTN" };
	const int defs[3][4] = { { 460, 220, 48, 48 }, { 460, 280, 48, 48 }, { 532, 280, 48, 48 } };
	const char *keys[4] = { "x", "y", "width", "height" };
	int left = 640, right = 0, top = 480, bottom = 0;
	bool row = true;
	for(int b = 0; b < 3; ++b)
	{
		for(int k = 0; k < 4; ++k)
			slots[b][k] = m_theme.getInt(doms[b], keys[k], defs[b][k]);
		left = min(left, slots[b][0]);
		top = min(top, slots[b][1]);
		right = max(right, slots[b][0] + slots[b][2]);
		bottom = max(bottom, slots[b][1] + slots[b][3]);
		if(abs(slots[b][1] - slots[0][1]) > 4)
			row = false;
	}
	for(u8 i = 0; i < ARRAY_SIZE(m_gameLblUser); ++i)
	{
		if(m_gameLblUser[i] == -1)
			continue;
		string dom = sfmt("GAME/USER%i", i + 1);
		if(!m_theme.has(dom, "x") || !m_theme.has(dom, "y") || !m_theme.has(dom, "width") || !m_theme.has(dom, "height"))
			continue;
		int lx = m_theme.getInt(dom, "x", 0);
		int ly = m_theme.getInt(dom, "y", 0);
		int lw = m_theme.getInt(dom, "width", 0);
		int lh = m_theme.getInt(dom, "height", 0);
		if(lx > left || lx + lw < right || ly > top || ly + lh < bottom)
			continue;// not the panel around the buttons
		int pad = min(left - lx, lx + lw - right);
		if(row)
		{
			int pad2 = (lw - (slots[0][2] + slots[1][2] + slots[2][2])) / 4;
			if(pad2 > 0)
			{
				pad = pad2;
				int x = lx + pad;
				for(int b = 0; b < 3; ++b)
				{
					slots[b][0] = x;
					x += slots[b][2] + pad;
				}
			}
		}
		int h = (bottom - top) + 2 * pad;
		if(h < lh)
		{
			TexData none;
			TexData tex = _texture(dom.c_str(), "background_texture", none);
			m_btnMgr.setTexture(m_gameLblUser[i], tex, lx, top - pad, lw, h);
		}
		break;
	}
	/* settings rightmost, the controller button in the middle */
	for(int k = 0; k < 4; ++k)
	{
		int t = slots[1][k];
		slots[1][k] = slots[2][k];
		slots[2][k] = t;
	}
}

/* srcW x srcH in the preview area, keeping its shape: as wide as the area, which is as wide as the
   buttons under it, unless it's too tall for that, and always down at its bottom edge */
void CMenu::_fitPreview(int srcW, int srcH, int &x, int &y, int &w, int &h)
{
	w = m_previewW;
	h = m_previewH;
	if(srcW > 0 && srcH > 0)
	{
		float scale = std::min((float)m_previewW / (float)srcW, (float)m_previewH / (float)srcH);
		w = (int)((float)srcW * scale + 0.5f);
		h = (int)((float)srcH * scale + 0.5f);
	}
	x = m_previewX + (m_previewW - w) / 2;
	y = m_previewY + m_previewH - h;
}

#define PLAYING_AS_GAP	4

/* who is logged in, right above the preview, or where a 4:3 one would be */
void CMenu::_showPlayingAs(void)
{
	if(m_user.empty())
		return;
	int x, y, w, h;
	if(m_snapshot_loaded && !m_banner_loaded)
		y = m_snapY;
	else if(m_banner_loaded)
		_fitPreview(BANNER_PREVIEW_W, BANNER_PREVIEW_H, x, y, w, h);
	else
		_fitPreview(4, 3, x, y, w, h);
	const int height = m_theme.getInt("GAME/PLAYING_AS", "height", 42);
	m_btnMgr.setPosition(m_gameLblPlayingAs, m_previewX + m_previewW / 2, y - PLAYING_AS_GAP - height / 2);
	m_btnMgr.setPosition(m_gameBtnPlayingAs, m_previewX + m_previewW / 2, y - PLAYING_AS_GAP - height / 2);
	m_btnMgr.show(m_gameLblPlayingAs);
	m_btnMgr.show(m_gameBtnPlayingAs);
}

#define PREVIEW_FEATHER	7.f// their edges fade out over this many lines

/* The game menu's trailer, banner or screenshot / boot screen, drawn in front of the covers */
void CMenu::_drawPreview(void)
{
	if(!m_gameSelected || m_fa.isLoaded())
		return;
	if(m_video_playing)
	{
		if(movie.Frame != NULL)
		{
			int x, y, w, h;
			_fitPreview(movie.Frame->width, movie.Frame->height, x, y, w, h);
			DrawTextureRect(*movie.Frame, x, y, w, h, 0xFF, PREVIEW_FEATHER);
		}
		return;
	}
	if(m_bannerTexReady)
	{
		int x, y, w, h;
		_fitPreview(m_bannerTex.width, m_bannerTex.height, x, y, w, h);
		DrawTextureRect(m_bannerTex, x, y, w, h, 0xFF, PREVIEW_FEATHER);
		return;
	}
	if(!m_previewShown || !m_snapshot_loaded || m_game_snap.data == NULL)
		return;
	DrawTextureRect(m_game_snap, m_snapX, m_snapY, m_snapW, m_snapH, m_previewAlpha, PREVIEW_FEATHER);
	if(m_game_overlay.data != NULL)
		DrawTextureRect(m_game_overlay, m_snapX, m_snapY, m_snapW, m_snapH, m_previewAlpha, PREVIEW_FEATHER);
}

/* Behind the game's settings and controller menus: a trailer, screenshot or boot screen fills the
   screen (all of it shown, black around it) and is dimmed, as a Wii game's banner is */
void CMenu::_drawFullPreview(const TexData &tex)
{
	float sw = m_vid.width(), sh = m_vid.height();
	DrawRectangle(0.0f, 0.0f, sw, sh, (GXColor) {0, 0, 0, 0xFF});
	if(tex.data != NULL && tex.width > 0 && tex.height > 0)
	{
		float scale = std::min(sw / (float)tex.width, sh / (float)tex.height);
		float w = (float)tex.width * scale, h = (float)tex.height * scale;
		DrawTextureRect(tex, (sw - w) / 2.f, (sh - h) / 2.f, w, h);
	}
	DrawRectangle(0.0f, 0.0f, sw, sh, (GXColor) {0, 0, 0, 200});// BannerWindow's dimming
}

void CMenu::_initGameMenu()
{
	//CColor fontColor(0xD0BFDFFF);
	_addUserLabels(m_gameLblUser, ARRAY_SIZE(m_gameLblUser), "GAME");
	/* the game info screen is gone, so its hint ("+ : Game info", game_user_info.png) isn't shown */
	for(u8 i = 0; i < ARRAY_SIZE(m_gameLblUser); ++i)
		if(m_gameLblUser[i] != -1 && strcasecmp(m_theme.getString(fmt("GAME/USER%i", i + 1), "background_texture").c_str(), "game_user_info.png") == 0)
		{
			m_btnMgr.hide(m_gameLblUser[i], true);
			m_gameLblUser[i] = -1;
		}
	m_gameBg = _bgTexture("GAME/BG");
	TexData bgLQ;
	if(m_theme.getString("GAME/BG", "texture") == m_theme.getString("MAIN/BG", "texture"))
		m_gameBgLQ = m_mainBgLQ;// loaded already
	else if(TexHandle.fromImageFile(bgLQ, _themePath(m_theme.getString("GAME/BG", "texture")).c_str(), GX_TF_CMPR, 64, 64) == TE_OK)
		m_gameBgLQ = bgLQ;

	m_gameBtnPlay = _addButton("GAME/PLAY_BTN", theme.btnFont, L"", 420, 344, 200, 48, theme.btnFontColor);
	m_gameBtnBack = _addButton("GAME/BACK_BTN", theme.btnFont, L"", 420, 400, 200, 48, theme.btnFontColor);
	/* favourite, controller and settings, left to right (_layoutGameButtons). The controller
	   button replaces the delete button (games aren't deleted from WiiFlow); its icon is drawn in
	   the colours of the theme's settings button, so the theme is unchanged. */
	int slots[3][4];
	_layoutGameButtons(slots);
	TexData favOn = _texture("GAME/FAVORITE_ON", "texture_normal", "game_favoritesons.png");
	TexData favOnSel = _texture("GAME/FAVORITE_ON", "texture_selected", "game_favoriteson.png");
	TexData favOff = _texture("GAME/FAVORITE_OFF", "texture_normal", "game_favoritesoff.png");
	TexData favOffSel = _texture("GAME/FAVORITE_OFF", "texture_selected", "buttons/game_favoritesoffs.png");
	TexData settings = _texture("GAME/SETTINGS_BTN", "texture_normal", "game_btnconfig.png");
	TexData settingsSel = _texture("GAME/SETTINGS_BTN", "texture_selected", "buttons/game_btnconfigs.png");
	_makeControlsIcon(settings, settingsSel);
	m_gameBtnFavoriteOn = m_btnMgr.addPicButton(favOn, favOnSel, slots[0][0], slots[0][1], slots[0][2], slots[0][3], theme.clickSound, NULL);
	m_gameBtnFavoriteOff = m_btnMgr.addPicButton(favOff, favOffSel, slots[0][0], slots[0][1], slots[0][2], slots[0][3], theme.clickSound, NULL);
	m_gameBtnControls = m_btnMgr.addPicButton(m_gameCtrlTex[0], m_gameCtrlTex[1], slots[1][0], slots[1][1], slots[1][2], slots[1][3], theme.clickSound, NULL);
	m_gameBtnSettings = m_btnMgr.addPicButton(settings, settingsSel, slots[2][0], slots[2][1], slots[2][2], slots[2][3], theme.clickSound, NULL);
	m_gameCtrlState = -1;
	_makeSettingsIcon(settings, settingsSel);
	m_gameBtnBackFull = _addButton("GAME/BACK_FULL_BTN", theme.btnFont, L"", 100, 390, 200, 56, theme.btnFontColor);
	m_gameBtnPlayFull = _addButton("GAME/PLAY_FULL_BTN", theme.btnFont, L"", 340, 390, 200, 56, theme.btnFontColor);
	/* the preview (screenshot, boot screen, trailer, or a Wii, channel or GameCube banner): the
	   theme's snapshot area, without its frame; a theme can place it with [GAME/PREVIEW] x, y,
	   width, height */
	snapbg_x = m_theme.getInt("GAME/SNAP_BG", "x", 385);
	snapbg_y = m_theme.getInt("GAME/SNAP_BG", "y", 31);
	snapbg_w = m_theme.getInt("GAME/SNAP_BG", "width", 246);
	snapbg_h = m_theme.getInt("GAME/SNAP_BG", "height", 170);
	m_previewX = m_theme.has("GAME/PREVIEW", "x") ? m_theme.getInt("GAME/PREVIEW", "x") : snapbg_x;
	m_previewY = m_theme.has("GAME/PREVIEW", "y") ? m_theme.getInt("GAME/PREVIEW", "y") : snapbg_y;
	m_previewW = m_theme.has("GAME/PREVIEW", "width") ? m_theme.getInt("GAME/PREVIEW", "width") : snapbg_w;
	m_previewH = m_theme.has("GAME/PREVIEW", "height") ? m_theme.getInt("GAME/PREVIEW", "height") : snapbg_h;
	/* the banner when not zoomed is a preview like a screenshot (_drawPreview): the zoom animates
	   from and to that place, and it's where a click zooms it */
	int bnrX, bnrY, bnrW, bnrH;
	_fitPreview(BANNER_PREVIEW_W, BANNER_PREVIEW_H, bnrX, bnrY, bnrW, bnrH);
	m_banner.SetSmallRect(bnrX, bnrY, bnrW, bnrH);
	/* on a plate like the login screen's names, in their colour */
	const SFont asFont = _font("GAME/PLAYING_AS", "font", theme.lblFont);
	const int asW = m_theme.getInt("GAME/PLAYING_AS", "width", 160), asH = m_theme.getInt("GAME/PLAYING_AS", "height", 42);
	const int asX = m_previewX + (m_previewW - asW) / 2;
	const CColor asColor = m_theme.getColor("GAME/PLAYING_AS", "color", m_theme.getColor("USERS/NAME", "color", theme.lblFontColor));
	TexData plate = _texture("USERS/NAME", "background_texture", TexData());
	m_gameLblPlayingAs = m_btnMgr.addLabel(asFont, L"", asX, 0, asW, asH, asColor, 0, plate);
	m_gameBtnPlayingAs = m_btnMgr.addButton(asFont, L"", asX, 0, asW, asH, asColor, SButtonTextureSet(), theme.clickSound);
	m_btnMgr.setOwnLines(m_gameBtnPlayingAs, _boldFont(asFont));
	m_btnMgr.setSelTextColor(m_gameBtnPlayingAs, m_theme.getColor("GAME/PLAYING_AS", "color_selected", asColor));
	m_btnMgr.hide(m_gameLblPlayingAs, 0, 0, 1.f, 1.f, true);
	m_btnMgr.hide(m_gameBtnPlayingAs, 0, 0, 1.f, 1.f, true);
	TexData blank = _img("blank.png");
	m_gameBtnToggle = m_btnMgr.addPicButton(blank, blank, bnrX, bnrY, bnrW, bnrH, theme.clickSound, NULL);
	m_gameBtnToggleFull = _addPicButton("GAME/TOOGLE_FULL_BTN", "blank.png", "blank.png", 20, 12, 608, 344);
	m_gameLblSnapBg = _addLabel("GAME/SNAP_BG", theme.txtFont, L"", 385, 31, 246, 170, theme.txtFontColor, 0, _img("blank.png"));
	m_gameLblSnap = _addLabel("GAME/SNAP", theme.txtFont, L"", 385, 31, 100, 100, theme.txtFontColor, 0, m_game_snap);
	m_gameLblOverlay = _addLabel("GAME/OVERLAY", theme.txtFont, L"", 385, 31, 100, 100, theme.txtFontColor, 0, m_game_overlay);
	// 8 pixel width frames
	m_gameLblSnapFrame = _addLabel("GAME/SNAP_FRAME", theme.txtFont, L"", 377, 23, 262, 186, theme.txtFontColor, 0, _img("blank.png"));
	m_gameLblBannerFrame = _addLabel("GAME/BANNER_FRAME", theme.txtFont, L"", 377, 23, 262, 151, theme.txtFontColor, 0, _img("blank.png"));

	m_gameButtonsZone.x = m_theme.getInt("GAME/ZONES", "buttons_x", 380);
	m_gameButtonsZone.y = m_theme.getInt("GAME/ZONES", "buttons_y", 0);
	m_gameButtonsZone.w = m_theme.getInt("GAME/ZONES", "buttons_w", 640);
	m_gameButtonsZone.h = m_theme.getInt("GAME/ZONES", "buttons_h", 480);
	m_gameButtonsZone.hide = m_theme.getBool("GAME/ZONES", "buttons_hide", true);

	_setHideAnim(m_gameBtnPlay, "GAME/PLAY_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(m_gameBtnBack, "GAME/BACK_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(m_gameBtnFavoriteOn, "GAME/FAVORITE_ON", 0, 0, 1.f, -1.f);
	_setHideAnim(m_gameBtnFavoriteOff, "GAME/FAVORITE_OFF", 0, 0, 1.f, -1.f);
	_setHideAnim(m_gameBtnSettings, "GAME/SETTINGS_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(m_gameBtnControls, "GAME/DELETE_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(m_gameBtnPlayFull, "GAME/PLAY_FULL_BTN", 0, 0, 1.f, 0.f);
	_setHideAnim(m_gameBtnBackFull, "GAME/BACK_FULL_BTN", 0, 0, 1.f, 0.f);
	_setHideAnim(m_gameBtnToggle, "GAME/TOOGLE_BTN", 200, 0, 1.f, 0.f);
	_setHideAnim(m_gameBtnToggleFull, "GAME/TOOGLE_FULL_BTN", 200, 0, 1.f, 0.f);
	_setHideAnim(m_gameLblSnapBg, "GAME/SNAP_BG", 0, 0, 1.f, 1.f);
	_setHideAnim(m_gameLblSnap, "GAME/SNAP", 0, 0, 1.f, 1.f);
	_setHideAnim(m_gameLblOverlay, "GAME/OVERLAY", 0, 0, 1.f, 1.f);
	_setHideAnim(m_gameLblSnapFrame, "GAME/SNAP_FRAME", 0, 0, 1.f, 1.f);
	_setHideAnim(m_gameLblBannerFrame, "GAME/BANNER_FRAME", 0, 0, 1.f, 1.f);
	
	_hideGame(true);
	_textGame();
	m_previewShown = false;
	m_previewAlpha = 0;
	m_bannerTexReady = false;
	
	/* gc disc prompt menu */
	m_promptLblQuestion = _addLabel("PROMPT/QUESTION", theme.lblFont, L"", 112, 0, 500, 420, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	m_promptBtnChoice1 = _addButton("PROMPT/CHOICE1", theme.btnFont, L"", 112, 320, 200, 48, theme.btnFontColor);
	m_promptBtnChoice2 = _addButton("PROMPT/CHOICE2", theme.btnFont, L"", 332, 320, 200, 48, theme.btnFontColor);
	
	_setHideAnim(m_promptLblQuestion, "PROMPT/QUESTION", 0, 0, 0.f, 0.f);
	_setHideAnim(m_promptBtnChoice1, "PROMPT/CHOICE1", 0, 0, 1.f, -1.f);
	_setHideAnim(m_promptBtnChoice2, "PROMPT/CHOICE2", 0, 0, 1.f, -1.f);
	
	m_btnMgr.hide(m_promptLblQuestion, true);
	m_btnMgr.hide(m_promptBtnChoice1, true);
	m_btnMgr.hide(m_promptBtnChoice2, true);
}

void CMenu::_textGame(void)
{
	m_btnMgr.setText(m_gameBtnPlay, _t("gm1", L"Play"));
	m_btnMgr.setText(m_gameBtnBack, _t("gm2", L"Back"));
	m_btnMgr.setText(m_gameBtnPlayFull, _t("gm1", L"Play"));
	m_btnMgr.setText(m_gameBtnBackFull, _t("gm2", L"Back"));
}

struct IMD5Header
{
	u32 fcc;
	u32 filesize;
	u8 zeroes[8];
	u8 crypto[16];
} ATTRIBUTE_PACKED;

/* the screenshot an emulator saved with a game's newest save, in the emulator's save folder dir:
   <rom>.png (the PS1 and N64 forks: one per game, rewritten at each save), <rom> Auto.png and
   <rom> <slot>.png (Snes9x, VBA and FCE Ultra GX), <rom>__<slot>.png (Genesis Plus GX). Empty if none. */
static string _savePreview(const char *dir, const char *rom)
{
	if(dir == NULL || dir[0] == '\0' || rom == NULL || rom[0] == '\0')
		return string();
	string best;
	time_t bestTime = 0;
	char path[MAX_FAT_PATH];
	for(int i = -2; i < 20; ++i)
	{
		if(i == -2)
			snprintf(path, sizeof(path), "%s/%s.png", dir, rom);
		else if(i == -1)
			snprintf(path, sizeof(path), "%s/%s Auto.png", dir, rom);
		else if(i < 10)
			snprintf(path, sizeof(path), "%s/%s %d.png", dir, rom, i);
		else
			snprintf(path, sizeof(path), "%s/%s__%d.png", dir, rom, i - 10);
		struct stat st;
		if(stat(path, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0 && (best.empty() || st.st_mtime > bestTime))
		{
			best = path;
			bestTime = st.st_mtime;
		}
	}
	return best;
}

// loads game banner and sound to be played by mainloop
void * CMenu::_gameSoundThread(void *obj)
{
	CMenu *m = (CMenu*)obj;
	m->m_soundThrdBusy = true;
	m->m_gamesound_changed = false;
	m->m_snapshot_loaded = false;
	m_banner_loaded = false;

	CurrentBanner.ClearBanner();//clear current banner from memory

	/* Set to empty textures to clear current snapshot from screen */
	TexData emptyTex;
	m_btnMgr.setTexture(m->m_gameLblSnap, emptyTex);
	m_btnMgr.setTexture(m->m_gameLblOverlay, emptyTex);

	u8 *custom_bnr_file = NULL;
	u32 custom_bnr_size = 0;
	char custom_banner[256];
	custom_banner[255] = '\0';

	u8 *cached_bnr_file = NULL;
	u32 cached_bnr_size = 0;
	char cached_banner[256];
	cached_banner[255] = '\0';
	
	const dir_discHdr *GameHdr = CoverFlow.getHdr();

	/* moved here by left/right from a game whose stand-in sound was played: that sound is kept
	   (left playing, or quiet if it has finished) when this game's is the same one; otherwise it
	   is replaced below. Only plugin and GC games have stand-in sounds, so stop it now for others */
	const string keptKey = m->m_keepSameSound ? m->m_gameSoundKey : string();
	m->m_keepSameSound = false;
	m->m_gameSoundKey.clear();
	if(!keptKey.empty() && GameHdr->type != TYPE_PLUGIN && GameHdr->type != TYPE_GC_GAME)
		m->m_gameSound.FreeMemory();
	
	if(GameHdr->type == TYPE_PLUGIN)
	{
		char game_sound[256];
		game_sound[255] = '\0';
		char fileNameFull[128];
		fileNameFull[127] = '\0';
		char fileName[128];
		fileName[127] = '\0';

		strncpy(fileNameFull, CoverFlow.getFilenameId(GameHdr), sizeof(fileNameFull) - 1);
		strcpy(fileName, fileNameFull);
		if(strrchr(fileName, '.') != NULL)
			*strrchr(fileName, '.') = '\0';// remove .ext
		
		const char *coverDir = m_plugin.GetCoverFolderName(GameHdr->settings[0]);

		strncpy(custom_banner, fmt("%s/%s/%s.bnr", m->m_customBnrDir.c_str(), coverDir, fileNameFull), sizeof(custom_banner) - 1);
		if(!fsop_FileExist(custom_banner))
			strncpy(custom_banner, fmt("%s/%s/%s.bnr", m->m_customBnrDir.c_str(), coverDir, fileName), sizeof(custom_banner) - 1);

		strncpy(game_sound, fmt("%s/gamesounds/%s/%s", m->m_dataDir.c_str(), coverDir, fileNameFull), sizeof(game_sound) - 1);
		if(!fsop_FileExist(game_sound))
			strncpy(game_sound, fmt("%s/gamesounds/%s/%s", m->m_dataDir.c_str(), coverDir, fileName), sizeof(game_sound) - 1);
		
		/* get plugin rom custom banner */
		fsop_GetFileSizeBytes(custom_banner, &custom_bnr_size);
		if(custom_bnr_size > 0)
		{
			custom_bnr_file = (u8*)MEM2_lo_alloc(custom_bnr_size);
			if(custom_bnr_file != NULL)
			{
				if(fsop_ReadFileLoc(custom_banner, custom_bnr_size, (void*)custom_bnr_file))
					m_banner_loaded = true;
				else /* short read: drop it so the fallbacks below (ID3, cached banner, snapshot) can run */
				{
					MEM2_lo_free(custom_bnr_file);
					custom_bnr_file = NULL;
					custom_bnr_size = 0;
				}
			}
		}
		/* no custom banner: the preview is a picture. First the screenshot saved with the game's newest
		   save (the emulator's save folder, the plugin's previewdir), then a snapshot found through the
		   platform's GameTDB, then the console's boot screen (the plugin's previewboot) */
		if(custom_bnr_size == 0 || custom_bnr_file == NULL)
		{
			//gprintf("trying to get snapshot\n");
			m_banner.DeleteBanner();
			char GameID[7];
			char platformName[16];
			platformName[0] = '\0';
			const char *TMP_Char = NULL;
			GameTDB gametdb;
			string snap_file;
			
			strncpy(m_plugin.PluginMagicWord, fmt("%08x", GameHdr->settings[0]), 8);
			strcpy(GameID, GameHdr->id);// GameHdr->id is null terminated
			if(m->m_platform.loaded())
			{
				snprintf(platformName, sizeof(platformName), "%s", m->m_platform.getString("PLUGINS", m_plugin.PluginMagicWord, "").c_str());
				if(strlen(platformName) != 0)
				{
					string newName = m->m_platform.getString("COMBINED", platformName);
					if(newName.empty())
						m->m_platform.remove("COMBINED", platformName);
					else
						snprintf(platformName, sizeof(platformName), "%s", newName.c_str());
				}
			}

			string previewDir = m_plugin.GetPreviewDir(GameHdr->settings[0]);
			const size_t userPos = previewDir.find("{user}");
			if(userPos != string::npos)
				previewDir.replace(userPos, 6, m->_savesUser());
			snap_file = _savePreview(previewDir.c_str(), fileName);
			
			if(snap_file.empty() && strlen(platformName) != 0 && strcasecmp(GameID, "PLUGIN") != 0)
			{	
				/* Load platform name.xml database to get game's info using the gameID */
				gametdb.OpenFile(fmt("%s/%s/%s.xml", m->m_pluginDataDir.c_str(), platformName, platformName));
				if(gametdb.IsLoaded())
				{
					gametdb.SetLanguageCode(m->m_loc.getString(m->m_curLanguage, "gametdb_code", "EN").c_str());
			
					/* Get roms's title without the extra ()'s or []'s */
					string ShortName;
					if(strrchr(GameHdr->path, '/') != NULL)
						ShortName = m_plugin.GetRomName(GameHdr->path);
					else
					{
						char title[64];
						title[63] = '\0';
						wcstombs(title, GameHdr->title, sizeof(title) - 1);
						ShortName = title;
					}

					const char *snap_path = NULL;
					if(strcasestr(platformName, "ARCADE") || strcasestr(platformName, "CPS") || !strncasecmp(platformName, "NEOGEO", 6))
						snap_path = fmt("%s/%s/%s.png", m->m_snapDir.c_str(), platformName, ShortName.c_str());
					else if(gametdb.GetName(GameID, TMP_Char))
						snap_path = fmt("%s/%s/%s.png", m->m_snapDir.c_str(), platformName, TMP_Char);
					
					gametdb.CloseFile();
					if(snap_path == NULL || !fsop_FileExist(snap_path))
						snap_path = fmt("%s/%s/%s.png", m->m_snapDir.c_str(), platformName, GameID);

					if(fsop_FileExist(snap_path))
						snap_file = snap_path;
				}
			}
			if(snap_file.empty())
			{
				const char *boot = m_plugin.GetPreviewBoot(GameHdr->settings[0]);
				if(boot[0] != '\0')
				{
					string boot_path = strchr(boot, ':') != NULL ? string(boot) : string(fmt("%s/%s", m->m_snapDir.c_str(), boot));
					/* a plugin that runs several consoles can have a picture for a rom type: for
					   boot/GameBoy.png, a .gbc rom shows boot/GameBoy_gbc.png if there is one */
					const char *rom_name = strrchr(GameHdr->path, '/');
					const char *rom_ext = strrchr(rom_name != NULL ? rom_name : GameHdr->path, '.');
					size_t dot = boot_path.rfind('.');
					if(rom_ext != NULL && rom_ext[1] != '\0' && dot != string::npos)
					{
						string ext_path = boot_path.substr(0, dot) + "_" + (rom_ext + 1) + boot_path.substr(dot);
						if(fsop_FileExist(ext_path.c_str()))
							boot_path = ext_path;
					}
					if(fsop_FileExist(boot_path.c_str()))
						snap_file = boot_path;
				}
			}
			if(!snap_file.empty() && TexHandle.fromImageFile(m->m_game_snap, snap_file.c_str()) == TE_OK)
			{
				/* fit the snapshot to the preview area, scaled up or down, keeping its shape */
				int x_pos, y_pos, snap_w, snap_h;
				m->_fitPreview(m->m_game_snap.width, m->m_game_snap.height, x_pos, y_pos, snap_w, snap_h);
				m->m_snapX = x_pos;
				m->m_snapY = y_pos;
				m->m_snapW = snap_w;
				m->m_snapH = snap_h;
				m_btnMgr.setTexture(m->m_gameLblSnap, m->m_game_snap, x_pos, y_pos, snap_w, snap_h);
				
				/* get possible overlay */
				const char *overlay_path = strlen(platformName) != 0 ? fmt("%s/%s_overlay.png", m->m_snapDir.c_str(), platformName) : NULL;
				if(overlay_path != NULL && fsop_FileExist(overlay_path))
				{
					TexHandle.fromImageFile(m->m_game_overlay, overlay_path);
					m_btnMgr.setTexture(m->m_gameLblOverlay, m->m_game_overlay, x_pos, y_pos, snap_w, snap_h);
				}
				else
					TexHandle.Cleanup(m->m_game_overlay);
				m->m_snapshot_loaded = true;// last: the preview is drawn from here on (_drawPreview)
			}
			if(!m->m_snapshot_loaded)
			{
				TexHandle.Cleanup(m->m_game_snap);
				TexHandle.Cleanup(m->m_game_overlay);
			}
			/* try to get plugin rom gamesound or just the default plugin gamesound */
			bool found = false;
			if(fsop_FileExist(fmt("%s.mp3", game_sound)))
			{
				strcat(game_sound, ".mp3");
				found = true;
			}
			else if(fsop_FileExist(fmt("%s.wav", game_sound)))
			{
				strcat(game_sound, ".wav");
				found = true;
			}
			else if(fsop_FileExist(fmt("%s.ogg", game_sound)))
			{
				strcat(game_sound, ".ogg");
				found = true;
			}
			const string soundKey = found ? string(game_sound) : string("plugin:") + m_plugin.GetBannerSoundPath(GameHdr->settings[0]);
			if(soundKey == keptKey && m->m_gameSound.IsLoaded())
				;// the sound just played: not replayed
			else
			{
				if(found)
				{
					u32 size = 0;
					u8 *sf = fsop_ReadFile(game_sound, &size);
					m->m_gameSound.Load(sf, size);
				}
				else
					m->m_gameSound.Load(m_plugin.GetBannerSound(GameHdr->settings[0]), m_plugin.GetBannerSoundSize());
				if(m->m_gameSound.IsLoaded())
					m->m_gamesound_changed = true;
			}
			if(m->m_gameSound.IsLoaded())
				m->m_gameSoundKey = soundKey;
			m->m_soundThrdBusy = false;
			return NULL;
		}
	}
	else
	{
		/* try to get custom banner for wii, gc, and channels */
		/* check custom ID6 first */
		strncpy(custom_banner, fmt("%s/%s.bnr", m->m_customBnrDir.c_str(), GameHdr->id), 255);
		fsop_GetFileSizeBytes(custom_banner, &custom_bnr_size);
		if(custom_bnr_size > 0)
		{
			custom_bnr_file = (u8*)MEM2_lo_alloc(custom_bnr_size);
			if(custom_bnr_file != NULL)
			{
				if(fsop_ReadFileLoc(custom_banner, custom_bnr_size, (void*)custom_bnr_file))
					m_banner_loaded = true;
				else /* short read: drop it so the fallbacks below (ID3, cached banner, snapshot) can run */
				{
					MEM2_lo_free(custom_bnr_file);
					custom_bnr_file = NULL;
					custom_bnr_size = 0;
				}
			}
		}
		else /* no custom ID6 or too big, try ID3 */
		{
			strncpy(custom_banner, fmt("%s/%.3s.bnr", m->m_customBnrDir.c_str(), GameHdr->id), 255);
			fsop_GetFileSizeBytes(custom_banner, &custom_bnr_size);
			if(custom_bnr_size > 0)
			{
				custom_bnr_file = (u8*)MEM2_lo_alloc(custom_bnr_size);
				if(custom_bnr_file != NULL)
				{
					if(fsop_ReadFileLoc(custom_banner, custom_bnr_size, (void*)custom_bnr_file))
						m_banner_loaded = true;
					else /* short read: drop it so the fallbacks below (ID3, cached banner, snapshot) can run */
					{
						MEM2_lo_free(custom_bnr_file);
						custom_bnr_file = NULL;
						custom_bnr_size = 0;
					}
				}
			}
		}
	}
	if(GameHdr->type == TYPE_GC_GAME && custom_bnr_file == NULL)
	{
		/* gc game but no custom banner. so we make one ourselves. and exit sound thread. */
		//get the gc game's opening.bnr from ISO - a 96x32 image to add to the gc banner included with wiiflow
		GC_Disc_Reader.init(GameHdr->path);
		u8 *opening_bnr = GC_Disc_Reader.GetGameCubeBanner();
		if(opening_bnr != NULL)
		{
			//creategcbanner adds the opening.bnr image and game title to the wiiflow gc banner
			m_banner.CreateGCBanner(opening_bnr, m->m_wbf1_font, m->m_wbf2_font, GameHdr->title);
			m_banner_loaded = true;
		}
		else
			m_banner.DeleteBanner();
		GC_Disc_Reader.clear();
		if(m->m_gc_play_default_sound)
		{
			//get wiiflow gc ogg sound to play with banner, unless it's the sound just played
			if(keptKey != "gc:default" || !m->m_gameSound.IsLoaded())
			{
				m->m_gameSound.Load(gc_ogg, gc_ogg_size, false);
				if(m->m_gameSound.IsLoaded())
					m->m_gamesound_changed = true;
			}
			if(m->m_gameSound.IsLoaded())
				m->m_gameSoundKey = "gc:default";
		}
		else
			m->m_gameSound.FreeMemory();
		m->m_soundThrdBusy = false;
		return NULL;
	}
	if(custom_bnr_file == NULL)/* no custom banner load and if wii or channel game try cached banner id6 only*/
	{
		strncpy(cached_banner, fmt("%s/%s.bnr", m->m_bnrCacheDir.c_str(), GameHdr->id), 255);
		fsop_GetFileSizeBytes(cached_banner, &cached_bnr_size);
		if(cached_bnr_size > 0)
		{
			cached_bnr_file = (u8*)MEM2_lo_alloc(cached_bnr_size);
			if(cached_bnr_file != NULL)
			{
				if(fsop_ReadFileLoc(cached_banner, cached_bnr_size, (void*)cached_bnr_file))
					m_banner_loaded = true;
				else /* short read: drop it so the fallbacks below (ID3, cached banner, snapshot) can run */
				{
					MEM2_lo_free(cached_bnr_file);
					cached_bnr_file = NULL;
					cached_bnr_size = 0;
				}
			}
		}
	}

	if(custom_bnr_file != NULL)
		CurrentBanner.SetBanner(custom_bnr_file, custom_bnr_size, true, true);
	else if(cached_bnr_file != NULL)
		CurrentBanner.SetBanner(cached_bnr_file, cached_bnr_size, false, true);
	else if(GameHdr->type == TYPE_WII_GAME)
	{
		m->_extractBnr(GameHdr);
		m_banner_loaded = true;
	}
	else if(GameHdr->type == TYPE_CHANNEL || GameHdr->type == TYPE_EMUCHANNEL)
	{
		ChannelHandle.GetBanner(TITLE_ID(GameHdr->settings[0], GameHdr->settings[1]));
		m_banner_loaded = true;
	}
		
	if(!CurrentBanner.IsValid())
	{
		m_banner_loaded = false;
		m->m_gameSound.FreeMemory();
		m_banner.DeleteBanner();
		CurrentBanner.ClearBanner();
		m->m_soundThrdBusy = false;
		return NULL;
	}
	//save new wii or channel banner to cache folder, gc and custom banners are not cached
	if(cached_bnr_file == NULL && custom_bnr_file == NULL)
		fsop_WriteFile(cached_banner, CurrentBanner.GetBannerFile(), CurrentBanner.GetBannerFileSize());

	//load and init banner
	m_banner.LoadBanner(m->m_wbf1_font, m->m_wbf2_font);
	
	//get sound from wii, channel, or custom banner and load it to play with the banner
	u32 sndSize = 0;
	u8 *soundBin = CurrentBanner.GetFile("sound.bin", &sndSize);
	CurrentBanner.ClearBanner();// got sound.bin and banner for displaying is loaded so no longer need current banner.

	if(soundBin != NULL && (GameHdr->type != TYPE_GC_GAME || m->m_gc_play_banner_sound))
	{
		if(memcmp(&((IMD5Header *)soundBin)->fcc, "IMD5", 4) == 0)
		{
			u32 newSize = 0;
			u8 *newSound = DecompressCopy(soundBin, sndSize, &newSize);
			free(soundBin);// no longer needed, now using decompressed newSound
			if(newSound == NULL || newSize == 0 || !m->m_gameSound.Load(newSound, newSize))
			{
				m->m_gameSound.FreeMemory();// frees newSound
				m_banner.DeleteBanner();// the same as UnloadBanner
				m->m_soundThrdBusy = false;
				return NULL;
			}
		}
		else
			m->m_gameSound.Load(soundBin, sndSize);

		if(m->m_gameSound.IsLoaded())
			m->m_gamesound_changed = true;
		else
		{
			m->m_gameSound.FreeMemory();// frees soundBin
			m_banner.DeleteBanner();
		}
	}
	else
	{
		if(soundBin != NULL)
			free(soundBin);
		//gprintf("WARNING: No sound found in banner!\n");
		m->m_gamesound_changed = true;
		m->m_gameSound.FreeMemory();// frees previous game sound
	}
	if(GameHdr->type == TYPE_WII_GAME && m_banner.GetSelectedGame() && m->m_gamesound_changed)
		m->m_previewGameID = GameHdr->id;
	m->m_soundThrdBusy = false;
	return NULL;
}

u8 *GameSoundStack = NULL;
u32 GameSoundSize = 0x10000; //64kb
void CMenu::_playGameSound(bool keepSameSound)// starts banner and gamesound loading thread
{
	/* keepSameSound: keep a stand-in sound that has been played (not one still waiting to start,
	   m_gamesound_changed), so the thread can leave it be if the next game has the same one */
	_stopGameSoundThread();
	/* moved between a Wii game and its mods or game apps: the banner and its sound are the same, so
	   both simply go on (or stay quiet, if the sound has finished) */
	const dir_discHdr *GameHdr = CoverFlow.getHdr();
	if(keepSameSound && m_bnrSndVol != 0 && GameHdr->type == TYPE_WII_GAME && m_previewGameID == GameHdr->id)
		return;
	keepSameSound = keepSameSound && !m_gamesound_changed && !m_gameSoundKey.empty() && m_gameSound.IsLoaded();
	_cleanupBanner(true, keepSameSound);
	m_keepSameSound = keepSameSound;
	m_soundMayKeep = keepSameSound;
	m_gamesound_changed = false;
	if(m_bnrSndVol == 0) 
		return;

	if(m_gameSoundThread != LWP_THREAD_NULL)
		_stopGameSoundThread();
	GameSoundStack = (u8*)MEM2_lo_alloc(GameSoundSize);
	LWP_CreateThread(&m_gameSoundThread, _gameSoundThread, this, GameSoundStack, GameSoundSize, 60);
}

void CMenu::_stopGameSoundThread()//stops banner and gamesound loading thread
{
	if(m_gameSoundThread == LWP_THREAD_NULL)
		return;

	if(LWP_ThreadIsSuspended(m_gameSoundThread))
		LWP_ResumeThread(m_gameSoundThread);

	while(m_soundThrdBusy)
		usleep(500);

	LWP_JoinThread(m_gameSoundThread, NULL);
	m_gameSoundThread = LWP_THREAD_NULL;

	if(GameSoundStack)
		MEM2_lo_free(GameSoundStack);
	GameSoundStack = NULL;
}
