#ifndef __MENU_HPP
#define __MENU_HPP
//#define SHOWMEMGECKO

#include <ogc/pad.h>
#include <vector>
#include <map>
#include <string>

#include "btnmap.h"
#include "channel/banner.h"
#include "channel/channels.h"
#include "cheats/gct.h"
#include "devicemounter/DeviceHandler.hpp"
#include "fileOps/fileOps.h"
#include "gecko/gecko.hpp"
#include "gecko/wifi_gecko.hpp"
#include "gui/coverflow.hpp"
#include "gui/cursor.hpp"
#include "gui/fanart.hpp"
#include "gui/gui.hpp"
#include "list/ListGenerator.hpp"
#include "list/TitleDB.hpp"
#include "loader/disc.h"
#include "loader/sys.h"
#include "loader/gc_disc_dump.hpp"
#include "loader/wbfs.h"
#include "loader/riivmods.hpp"
#include "music/gui_sound.h"
#include "music/MusicPlayer.hpp"
#include "plugin/plugin.hpp"
#include "sicksaxis-wrapper/sicksaxis-wrapper.h"
#include "wiiuse/wpad.h"
#include "wupc/wupc.h"
#include "wiidrc/wiidrc.h"

using std::string;
using std::vector;
using std::min;

namespace ctl { struct Scheme; }
struct FakemoteMaps;

/* [GENERAL] theme when every start, and every time it's chosen, gets one of the themes */
#define RANDOM_THEME	"Random"
/* the users (menu_users.cpp) and their saves (menu_saves.cpp), on the USB drive */
#define USB_PROFILES_DIR	"WIIFLOW PROFILES"
#define USERS_DELETED	"Deleted"// a folder beside the users', with the last ones deleted
#define ICON_GUEST	"guest"// not a set's icon: nobody else can have these two
#define ICON_ADD	"add"
#define USERS_GUEST			"Guest"

/* a user's icon, loaded (menu_icons.cpp) */
struct ProfileIcon
{
	string id;
	TexData tex;
};

/* a volume, 0 to SLIDER_MAX: a knob on a track (menu_scroll.cpp) */
#define SLIDER_MAX	255
struct Slider
{
	s16 track, knob;// the track is what the pointer and the d-pad select
	int x, y, w, h;// its row's height: the track is thinner
	int val;
	bool hot;// selected or held
	bool shown;
	TexData tex, texS;
};

class CMenu
{
public: // functions called from outside CMenu
	CMenu();
	bool init(bool usb_mounted);
	int main(void);
	void directlaunch(const char *GameID);
	void relaunchTitle(u64 titleId);
	void _freePlayerSlots(void);
	void _savePairings(void);
	void _editSysconfs(bool (*edit)(u8 *conf, const void *arg), const void *arg, const char *what);
	
	const char *getBoxPath(const dir_discHdr *element);
	const char *getFrontPath(const dir_discHdr *element);
	const char *getBlankCoverPath(const dir_discHdr *element);
	const char *getCoverName(const dir_discHdr *element);// cover png / wfc name, no extension
	/* for the cover loader thread: no shared fmt() buffers or member state */
	void getCoverNameBuf(const dir_discHdr *element, char *buf, size_t size);
	bool getBlankCoverNameBuf(const dir_discHdr *element, char *buf, size_t size);// blank cover file name
	
	// gc_disc_dump
	u64 m_thrdTotal;
	void update_pThread(u64 amount, bool add = true);
	void GC_Messenger(int message, int info, char *cinfo);
	
	// proxy settings
	bool proxyUseSystem;
	char proxyAddress[256];
	u16 proxyPort;
	char proxyUsername[33];
	char proxyPassword[33];

private:
	u8 m_prev_view;
	u8 m_current_view;
	u8 enabledPluginsCount;
	bool m_getFavs;
	bool m_newGame;
	bool show_mem;
	bool cacheCovers;
	bool Auto_hide_icons;
	bool m_snapshot_loaded;
	bool customBg;
	vector<dir_discHdr> m_gameList;
	vector<string> tiers;
	vector<string> sm_numbers;
	string sm_numbers_backup;
	string sm_tiers_backup;
	
	CFanart m_fa;
	Config m_cfg;
	Config m_loc;
	Config m_source;
	Config m_gcfg1;
	Config m_gcfg2;
	Config m_theme;
	Config m_coverflow;
	Config m_platform;
	
	u8 *m_base_font;
	u32 m_base_font_size;
	u8 *m_wbf1_font;
	u8 *m_wbf2_font;
	u8 *m_file;
	u8 *m_buffer;
	u8 m_aa;
	u8 m_numCFVersions;
	u8 m_max_source_btn;
	u8 curCustBg;
	char cf_domain[16];
	volatile bool m_exit;
	bool m_use_source;// source_menu.ini found & ok to use source menu/flow
	bool m_refreshGameList;
	bool m_bnr_settings;
	bool m_directLaunch;
	bool m_relaunching;// relaunchTitle: a channel's Reset restarting it
	bool m_locked;
	bool m_favorites;
	bool m_music_info;
	bool m_devo_installed;
	bool m_nintendont_installed;
	bool m_reload;
	u8 m_homeDepth;// > 0 while the Home menu (or one of its submenus) is open
	bool m_homeClose;// Home pressed in a Home menu submenu: close the Home menu
	bool m_reloadCacheReq;// Reload Cache chosen in the Home menu: reload the games list
	bool m_use_wifi_gecko;
	//bool m_init_network;
	bool m_source_autoboot;
	dir_discHdr m_autoboot_hdr;
	s16 m_showtimer;
	s16 m_musicTimer;
	string m_curLanguage;
	string m_themeName;// the chosen theme, or the one picked for RANDOM_THEME
	string m_themeShown;// the one m_theme and the Theme menu's looks are of
	string m_themeLoaded;// the one everything else is of

// Dir strings
	string m_appDir;
	string m_imgsDir;
	string m_binsDir;
	string m_dataDir;
	
	string m_cacheDir;
	string m_listCacheDir;
	string m_bnrCacheDir;
	string m_customBnrDir;
	
	string m_txtCheatDir;
	string m_cheatDir;
	string m_wipDir;
	
	string m_settingsDir;
	string m_languagesDir;
	string m_helpDir;
	string m_screenshotDir;
	
	string m_wiiTDBDir;
	string m_boxPicDir;
	string m_picDir;
	string m_themeDir;
	string m_themeDataDir;
	bool m_themeFolder;// the theme is a folder with a theme.ini, on top of the shared imgs/layout.ini
	string m_coverflowsDir;
	string m_musicDir;
	string m_videoDir;
	string m_fanartDir;
	string m_bckgrndsDir;

	string m_sourceDir;
	string m_sourceBaseDir;// without an older theme's own folder in it
	string m_pluginsDir;
	string m_pluginDataDir;
	string m_cartDir;
	string m_snapDir;


// Nand Emulation
	char emu_nands_dir[32];		// the channels emuNAND's folder ([CHANNELS] emunand_dir), "" = the top of the device
	char save_nands_dir[32];	// the saves emuNAND's ([WII] save_emunand_dir, "/" = the top)
	string m_saveExtGameId;
	bool m_forceext;

// GC sound stuff
	bool m_gc_play_banner_sound;
	bool m_gc_play_default_sound;
	
// Explorer stuff
	bool m_txt_view;
	const char *m_txt_path;

// Background image stuff
	TexData m_curBg;
	TexData m_screenBg[2];// the last two screens' backgrounds, see _setBg
	string m_screenBgName[2];
	const TexData *m_prevBg;
	const TexData *m_nextBg;
	const TexData *m_lqBg;
	u8 m_bgCrossFade;
// Background textures
	TexData m_gameBg;
	TexData m_gameBgLQ;
	TexData m_mainBg;
	TexData m_mainBgLQ;
	TexData m_mainCustomBg[2];
	
// Main Coverflow
	s16 m_mainBtnConfig;
	s16 m_mainBtnHome;
	s16 m_mainBtnFavoritesOn;
	s16 m_mainBtnFavoritesOff;
	s16 m_mainLblCurMusic;
	s16 m_mainLblLetter;
	s16 m_mainLblNotice;
	s16 m_mainLblMessage;
	s16 m_mainBtnNext;
	s16 m_mainBtnPrev;
	s16 m_mainBtnDVD;
	s16 m_mainBtnGamecube;
	s16 m_mainBtnPlugin;
	s16 m_mainBtnWii;
	s16 m_mainBtnChannel;
	s16 m_mainBtnHomebrew;
	s16 m_mainBtnSource;
	s16 m_mainLblUser[6];
	s16 m_mem1FreeSize;
	s16 m_mem2FreeSize;
#ifdef SHOWMEMGECKO
	unsigned int mem1old;
	unsigned int mem1;
	unsigned int mem2old;
	unsigned int mem2;
#endif

// Main Config menus
	s16 m_configBtnBack;
	s16 m_configLblTitle;	
	s16 m_configLblUser[4];
	
	s16 m_configLbl1;
	s16 m_configLbl2;
	s16 m_configLbl3;
	s16 m_configLbl4;

	s16 m_configBtn1;
	s16 m_configBtn2;
	s16 m_configBtn3;
	s16 m_configBtn4;

	s16 m_configLbl1Val;
	s16 m_configBtn1M;
	s16 m_configBtn1P;

	s16 m_configLbl2Val;
	s16 m_configBtn2M;
	s16 m_configBtn2P;

	s16 m_configLbl3Val;
	s16 m_configBtn3M;
	s16 m_configBtn3P;

	s16 m_configLbl4Val;
	s16 m_configBtn4M;
	s16 m_configBtn4P;

// checkbox menus
	s16 m_checkboxLblTxt[11];
	s16 m_checkboxBtn[11];

// Download menu
	s16 m_downloadLblTitle;
	s16 m_downloadBtnBack;
	s16 m_downloadLblGameTDB;
	s16 m_downloadLblUser[4];
	s16 m_downloadPBar;
	s16 m_downloadLblMessage;
	s16 m_downloadLblDialog;
	//download cover settings
	s16 m_downloadLblCoverPrio;
	s16 m_downloadLblPrio;
	s16 m_downloadBtnPrioM;
	s16 m_downloadBtnPrioP;
	s16 m_downloadPrioVal;
	enum CoverPrio
	{
		C_TYPE_PRIOA = (1<<0),//C_TYPE_ACUSTM
		C_TYPE_PRIOB = (1<<1),//C_TYPE_BCUSTM
		C_TYPE_EN =    (1<<2),
		C_TYPE_JA =    (1<<3),
		C_TYPE_FR =    (1<<4),
		C_TYPE_DE =    (1<<5),
		C_TYPE_ES =    (1<<6),
		C_TYPE_IT =    (1<<7),
		C_TYPE_NL =    (1<<8),
		C_TYPE_PT =    (1<<9),
		C_TYPE_RU =    (1<<10),
		C_TYPE_KO =    (1<<11),
		C_TYPE_ZHCN =  (1<<12),
		C_TYPE_AU =    (1<<13),
		C_TYPE_ONOR =  (1<<14),//C_TYPE_ONCU
		C_TYPE_ONCU =  (1<<15),//C_TYPE_ANB
		
	};
	enum CoverType
	{
		BOX = 1,
		CBOX,
		FLAT,
		CFLAT,
	};
	s16 m_downloadLblRegion;
	enum Regions
	{
		EN = 1,
		JA,
		FR,
		DE,		
		ES,
		IT,
		NL,
		PT,
		RU,
		KO,
		ZHCN,
		AU,
	};
	s16 m_downloadBtnEN;
	s16 m_downloadBtnJA;
	s16 m_downloadBtnFR;
	s16 m_downloadBtnDE;
	s16 m_downloadBtnES;
	s16 m_downloadBtnIT;
	s16 m_downloadBtnNL;
	s16 m_downloadBtnPT;
	s16 m_downloadBtnRU;
	s16 m_downloadBtnKO;
	s16 m_downloadBtnZHCN;
	s16 m_downloadBtnAU;
	s16 m_downloadBtnENs;
	s16 m_downloadBtnJAs;
	s16 m_downloadBtnFRs;
	s16 m_downloadBtnDEs;
	s16 m_downloadBtnESs;
	s16 m_downloadBtnITs;
	s16 m_downloadBtnNLs;
	s16 m_downloadBtnPTs;
	s16 m_downloadBtnRUs;
	s16 m_downloadBtnKOs;
	s16 m_downloadBtnZHCNs;
	s16 m_downloadBtnAUs;
// Game menu
	enum
	{
		LOAD_IOS_FAILED = 0,
		LOAD_IOS_SUCCEEDED,
		LOAD_IOS_NOT_NEEDED
	};
	s16 m_gameBtnFavoriteOn;
	s16 m_gameBtnFavoriteOff;
	s16 m_gameBtnControls;// the game's controller mappings, in the theme's delete button's place
	TexData m_gameCtrlTex[3];// its controller icon in the theme's colours: normal, selected, disabled
	int m_gameCtrlState;// which of those the button shows (-1 = none yet)
	s16 m_gameBtnSettings;
	TexData m_gameSetTex[3];// the settings button's images: the theme's normal and selected, and a faded copy (ours)
	int m_gameSetState;// which of those the button shows (-1 = none yet)
	s16 m_gameBtnPlay;
	s16 m_gameBtnBack;
	s16 m_gameLblUser[5];
	s16 m_gameLblPlayingAs;// the plate behind it
	s16 m_gameBtnPlayingAs;// who is logged in, above the preview; opens the login screen
	void _showPlayingAs(void);
	int snapbg_x, snapbg_y, snapbg_w, snapbg_h;
	/* the game menu's preview (screenshot, boot screen, trailer): twice the theme's snapshot
	   area, no frame, drawn behind the selected box (_drawPreview) */
	int m_previewX, m_previewY, m_previewW, m_previewH;
	int m_snapX, m_snapY, m_snapW, m_snapH;// the screenshot fitted into it
	bool m_previewShown;
	u8 m_previewAlpha;
	void _drawPreview(void);
	TexData m_bannerTex;// the banner, drawn into it each frame when not zoomed
	bool m_bannerTexReady;
	void _layoutGameButtons(int slots[3][4]);
	void _makeControlsIcon(const TexData &settings, const TexData &settingsSel);
	void _makeSettingsIcon(const TexData &normal, const TexData &selected);
	void _updateControlsBtn(const dir_discHdr *hdr);
	void _updateSettingsBtn(const dir_discHdr *hdr);
	void _fitPreview(int srcW, int srcH, int &x, int &y, int &w, int &h);
// disc 2 prompt menu
	s16 m_promptLblQuestion;
	s16 m_promptBtnChoice1;
	s16 m_promptBtnChoice2;
// Parental code menu
	s16 m_codeLblTitle;
	s16 m_codeBtnKey[10];
	s16 m_codeBtnBack;
	s16 m_codeBtnErase;
	s16 m_codeLblUser[4];
// wbfs menu 
	s16 m_wbfsLblTitle;
	s16 m_wbfsPBar;
	s16 m_wbfsBtnGo;
	s16 m_wbfsLblDialog;
	s16 m_wbfsLblMessage;
	s16 m_wbfsLblUser[4];
	enum WBFS_OP
	{
		WO_ADD_GAME,
		WO_REMOVE_GAME,
		WO_FORMAT,
		WO_COPY_GAME,
	};
//Game Settings menus
	s16 m_gameSettingsLblPage;
	s16 m_gameSettingsBtnPageM;
	s16 m_gameSettingsBtnPageP;
	s16 m_gameSettingsBtnBack;
	s16 m_gameSettingsLblTitle;
	s16 m_gameSettingsLblUser[3 * 2];
//Cheat menu
	s16 m_cheatBtnBack;
	s16 m_cheatBtnApply;
	s16 m_cheatBtnDownload;
	s16 m_cheatLblTitle;
	s16 m_cheatLblPage;
	s16 m_cheatBtnPageM;
	s16 m_cheatBtnPageP;
	s16 m_cheatLblItem[4];
	s16 m_cheatBtnItem[4];
	s16 m_cheatLblUser[4];
// Gameinfo menu
	s16 m_gameLblSnap;
	s16 m_gameLblOverlay;
	TexData m_game_snap;
	TexData m_game_overlay;
	TexData m_snap;
	TexData m_cart;
	TexData m_overlay;
	TexData m_rating;
	TexData m_wifi;
	TexData m_controlsreq[4];
	TexData m_controls[4];

// controller stuff
	WPADData *wd[WPAD_MAX_WIIMOTES];

	u32 wii_btnsPressed[WPAD_MAX_WIIMOTES];
	u32 wii_btnsHeld[WPAD_MAX_WIIMOTES];
	u32 m_guitarStick[WPAD_MAX_WIIMOTES];// a guitar's stick as d-pad buttons, last frame
	bool m_guitarStrumSideways;// the strum bar moves the cover flow (main screen)
	u32 wupc_btnsPressed[WPAD_MAX_WIIMOTES];
	u32 wupc_btnsHeld[WPAD_MAX_WIIMOTES];
	u32 gc_btnsPressed;
	u32 gc_btnsHeld;
	u32 ds3_btnsPressed;
	
	bool wBtn_Pressed(int btn, u8 ext);
	bool wBtn_PressedChan(int btn, u8 ext, int &chan);
	bool wBtn_Held(int btn, u8 ext);
	bool wBtn_HeldChan(int btn, u8 ext, int &chan);
	u32 wiidrc_to_pad(u32 btns);
	u32 ds3_to_pad(u32 btns);
	
	bool wii_btnRepeat(u8 btn);
	u8 m_wpadLeftDelay;
	u8 m_wpadDownDelay;
	u8 m_wpadRightDelay;
	u8 m_wpadUpDelay;
	u8 m_wpadADelay;
	//u8 m_wpadBDelay;

	bool gc_btnRepeat(s64 btn);
	u8 m_padLeftDelay;
	u8 m_padDownDelay;
	u8 m_padRightDelay;
	u8 m_padUpDelay;
	u8 m_padADelay;
	//u8 m_padBDelay;

	float left_stick_angle[WPAD_MAX_WIIMOTES];
	float left_stick_mag[WPAD_MAX_WIIMOTES];
	float right_stick_angle[WPAD_MAX_WIIMOTES];
	float right_stick_mag[WPAD_MAX_WIIMOTES];
	s32   right_stick_skip[WPAD_MAX_WIIMOTES];
	float wmote_roll[WPAD_MAX_WIIMOTES];
	s32	  wmote_roll_skip[WPAD_MAX_WIIMOTES];
	bool  enable_wmote_roll;
	
	void SetupInput(bool reset_pos = false);
	void _spinnerInput(void);
	void ScanInput(void);
	
	void ButtonsPressed(void);
	bool _anyBtnPressed(void);
	void ButtonsHeld(void);
	void GuitarButtons(void);

	void LeftStick();
	bool lStick_Up(void);
	bool lStick_Right(void);
	bool lStick_Down(void);
	bool lStick_Left(void);

	bool rStick_Up(void);
	bool rStick_Right(void);
	bool rStick_Down(void);
	bool rStick_Left(void);

	bool wRoll_Left(void);
	bool wRoll_Right(void);

	bool WPadIR_Valid(int chan);
	bool WPadIR_ANY(void);

	CCursor m_cursor[WPAD_MAX_WIIMOTES];
	u8 pointerhidedelay[WPAD_MAX_WIIMOTES];
	u16 stickPointer_x[WPAD_MAX_WIIMOTES];
	u16 stickPointer_y[WPAD_MAX_WIIMOTES];
	bool m_show_pointer[WPAD_MAX_WIIMOTES];
	bool ShowPointer(void);
	time_t no_input_time;
	u32 NoInputTime(void);
	
// Zones
	struct SZone
	{
		int x;
		int y;
		int w;
		int h;
		bool hide;
	};
	SZone m_mainPrevZone;
	SZone m_mainNextZone;
	SZone m_mainButtonsZone;
	SZone m_mainButtonsZone2;
	SZone m_mainButtonsZone3;
	SZone m_gameButtonsZone;
	void ShowZone(SZone zone, bool &showZone);
	void ShowMainZone(void);
	void ShowMainZone2(void);
	void ShowMainZone3(void);
	void ShowPrevZone(void);
	void ShowNextZone(void);
	void ShowGameZone(void);
	bool m_show_zone_main;
	bool m_show_zone_main2;
	bool m_show_zone_main3;
	bool m_show_zone_prev;
	bool m_show_zone_next;
	bool m_show_zone_game;

// GUI Theme stuff
	struct ThemeImg
	{
		TexData tex;
		bool shared;// from the shared images, not the theme's
	};
	typedef std::map<string, ThemeImg> TexSet;
	typedef std::map<string, GuiSound*> SoundSet;
	struct SThemeData
	{
		TexSet texSet;
		TexSet menuSet;// the Theme menu's while it shows another theme than the loaded one
		TexSet nextSet;// the one being loaded
		vector<SFont> fontSet;
		SoundSet soundSet;
		SFont btnFont;
		SFont lblFont;
		SFont titleFont;
		SFont txtFont;
		CColor btnFontColor;
		CColor lblFontColor;
		CColor txtFontColor;
		CColor titleFontColor;
		TexData btnTexL;
		TexData btnTexR;
		TexData btnTexC;
		TexData btnTexLS;
		TexData btnTexRS;
		TexData btnTexCS;
		TexData checkboxoff;
		TexData checkboxoffs;
		TexData checkboxon;
		TexData checkboxons;
		TexData pbarTexL;
		TexData pbarTexR;
		TexData pbarTexC;
		TexData pbarTexLS;
		TexData pbarTexRS;
		TexData pbarTexCS;
		TexData btnTexPlus;
		TexData btnTexPlusS;
		TexData btnTexMinus;
		TexData btnTexMinusS;
		GuiSound *clickSound;
		GuiSound *hoverSound;
		GuiSound *cameraSound;
	};
	SThemeData theme;
	
	TexSet *m_texSet;// the one _img looks in and loads to: texSet but in the Theme menu
	vector<string> *m_imgNames;// when set, _img notes what it's asked for
	bool m_rebuilding;// _buildMenus is making the menus again, for another theme
	wstringEx _themeLabel(void);
	string _randomTheme(const string &not_this);
	void _loadThemeIni(void);
	void _loadThemeDefaults(void);// its colours and images for elements without their own
	void _loadCursors(void);
	void _freeTexSet(TexSet &set);
	bool _loadSome(const vector<string> &names, u32 &next);
	void _applyTheme(void);
	void _buildMenus(void);
	SFont _dfltFont(u32 fontSize, u32 lineSpacing, u32 weight, u32 index, const char *genKey);
	SFont _font(const char *domain, const char *key, SFont def_font);
	SFont _boldFont(const SFont &like);
	/* the theme's files: <theme folder>/<name>, else the shared <app folder>/imgs/<name> */
	string _themePath(const string &name);
	TexData _img(const string &name);
	TexData _texture(const char *domain, const char *key, const TexData &def);
	TexData _texture(const char *domain, const char *key, const char *defName);
	TexData _bgTexture(const char *domain) { return _texture(domain, "texture", "background.png"); }
	GuiSound *_sound(CMenu::SoundSet &soundSet, const char *filename, const u8 * snd, u32 len, const char *name, bool isAllocated);
	u16 _textStyle(const char *domain, const char *key, u16 def, bool coverflow = false);
	SButtonTextureSet _btnTexSet(const char *domain);
	void _setBtnLook(s16 id, const char *domain, const CColor &color);
	void _setSpinner(s16 minus, s16 value, s16 plus, const char *domain);
	void _setPicBtnLook(s16 id, const char *domain, const TexData &texNormal, const TexData &texSelected);
	s16 _addButton(const char *domain, SFont font, const wstringEx &text, int x, int y, u32 width, u32 height, const CColor &color);
	s16 _addPicButton(const char *domain, const TexData &texNormal, const TexData &texSelected, int x, int y, u32 width, u32 height);
	s16 _addPicButton(const char *domain, const char *defNormal, const char *defSelected, int x, int y, u32 width, u32 height);
	s16 _addLabel(const char *domain, SFont font, const wstringEx &text, int x, int y, u32 width, u32 height, const CColor &color, s16 style);
	s16 _addLabel(const char *domain, SFont font, const wstringEx &text, int x, int y, u32 width, u32 height, const CColor &color, s16 style, const TexData &bg);
	s16 _addProgressBar(const char *domain, int x, int y, u32 width, u32 height);
	void _setHideAnim(s16 id, const char *domain, int dx, int dy, float scaleX, float scaleY);
	void _addUserLabels(s16 *ids, u32 size, const char *domain);
	void _addUserLabels(s16 *ids, u32 start, u32 size, const char *domain);

//main coverflow functions
	void _loadCFCfg();
	void _loadCFLayout(int version, bool forceAA = false, bool otherScrnFmt = false);
	Vector3D _getCFV3D(const string &domain, const string &key, const Vector3D &def, bool otherScrnFmt = false);
	int _getCFInt(const string &domain, const string &key, int def, bool otherScrnFmt = false);
	float _getCFFloat(const string &domain, const string &key, float def, bool otherScrnFmt = false);
	void _setAA(int aa);
	int _getCFVersion(void);
	
// Menu Inits
	void _initMainMenu();
	void _initErrorMenu();
	void _initConfigMenu();
	void _initConfigGCMenu();
	void _initConfigHB();
	void _initBoot(void);
	void _initNandEmuMenu();
	void _initPartitionsCfgMenu();
	void _initPathsMenu();
	void _initDownloadMenu();
	void _initCodeMenu();
	void _initGameMenu();
	void _initConfigGameMenu();
	void _initCheatSettingsMenu();
	void _initCoverBanner();
	void _initWBFSMenu();
	void _initHomeAndExitToMenu();
	void _initAboutMenu();
	void _initExplorer();
	void _initWad();
	void _initSourceMenu();
	void _initPluginSettingsMenu();
// menu texts
	void _textError(void);
	void _textConfig(void);
	void _textConfigGC(void);
	void _textConfigHB(void);
	void _textBoot(void);
	void _textNandEmu(void);
	void _textPartitionsCfg(void);
	void _textPaths(void);
	void _textDownload(void);
	void _textCode(void);
	void _textGame(void);
	void _textConfigGame(void);
	void _textCheatSettings(void);
	void _textCoverBanner(void);
	void _textWBFS(void);
	void _textHome(void);
	void _textExitTo(void);
	void _textAbout(void);
	void _textExplorer(void);
	void _textWad(void);
	void _textSource(void);
	void _textPluginSettings(void);
// menu hides
	void _shortcutClick(void) { m_btnMgr.playClick(); }// a shortcut (B, Home, d-pad...) changed the screen
	void _hideMain(bool instant = false);
	void _keepCurrentItem(void);
	void _hideError(bool instant = false);
	void _hideConfigMain(bool instant = true);
	void _hideConfigButtons(bool instant = true);
	void _hideConfigGC(bool instant = true);
	void _hideConfigHB(bool instant = true);
	void _hideBoot(bool instant = true);
	void _hideNandEmu(bool instant = true);
	void _hidePartitionsCfg(bool instant = true);
	void _hidePaths(bool instant = true);
	void _hideDownload(bool instant = true);
	void _hideCode(bool instant = false);
	void _hideGame(bool instant = false, bool keepVideo = false);
	void _drawFullPreview(const TexData &tex);
	void _hideConfigGame(bool instant = true);
	void _hideConfigGCGame(bool instant = true);
	void _hideCheatSettings(bool instant = false);
	void _hideCoverBanner(bool instant = true);
	void _hideWBFS(bool instant = false);
	void _hideHome(bool instant = false);
	void _hideExitTo(bool instant = false);
	void _hideAbout(bool instant = false);
	void _hideExplorer(bool instant = false);
	void _hideWad(bool instant = false);
	void _hideSource(bool instant = false);
	void _hidePluginSettings(bool instant = false);
// menu shows
	void _showMain(void);
	void _showCF(bool refreshList = false);
	void _showTotalGames(const int numberOfGames);
	void _showError(void);
	void _showConfigMain(void);
	void _showConfigGC(void);
	void _showConfigHB(void);
	void _showBoot(void);
	void _showNandEmu(void);
	void _showPartitionsCfg(void);
	void _showPaths(void);
	void _showDownload(void);
	void _showCode(void);
	void _showGame(void);
	void _showConfigGame(void);
	void _showConfigGCGame(void);
	void _showCheatSettings(void);
	void _showCoverBanner(void);
	void _showWBFS(WBFS_OP op);
	void _showHome(void);
	void _showExitTo(void);
	void _showAbout(void);
	void _showExplorer(void);
	void _showWad(void);
	void _showSource(void);
	void _updateSourceBeads(void);
	void _showPluginSettings(void);
// menu main functions
	void _error(const wstringEx &msg);
	void _configMain(void);
	void _configGC(void);
	void _ConfigHB();
	void _Boot();
	int _NandEmuCfg(void);
	void _partitionsCfg(void);
	void _Paths();
	void _download(string gameId = string(), int dl_type = 0);
	bool _code(char code[4], bool erase = false);
	void _game(bool launch = false);
	bool _hasGameSettings(const dir_discHdr *hdr);// false: nothing of its own to set (button greyed out)
	void _configGame(const dir_discHdr *GameHdr, bool disc = false);
	void _configGCGame(const dir_discHdr *GameHdr, bool disc = false);
	/* per-game controller mappings (menu_config_controls.cpp): a page per scheme (controller,
	   or the controller a Wii game reads) that can be remapped for the title */
	int _controlSchemes(const dir_discHdr *hdr, const ctl::Scheme **out);// 0: nothing to remap (button greyed out)
	void _initConfigControlsMenu(void);
	void _configControls(const dir_discHdr *hdr);
	void _showConfigControls(void);
	void _hideConfigControls(bool instant = false);
	void _showControlField(int i);
	void _loadControlPage(void);
	u8 _captureControl(u8 kind);
	/* a plugin game's saved mappings for the emulator it starts, if it has any: the argument
	   (wfctl.h in the emulators) and the DS4's map for fakemote's launch hint */
	bool _launchControls(const dir_discHdr *hdr, string &arg, u8 *ds4Map, u8 &ds4Count);
	void _launchGCControls(const char *id, u16 *padMaps, u8 *ds4Map, u8 &ds4Count);
	u8 _gcLoader(const char *id);
	bool _gcSlippi(const char *id);
	void _savedWiiMaps(const dir_discHdr *hdr, FakemoteMaps &maps);// a Wii game's, for the launch hint
	s16 m_ctrlLbl[16];// the page's inputs, in two columns
	s16 m_ctrlBtn[16];// and the button each is on
	Config m_ctrlCfg;// settings/controls.ini
	void _CheatSettings();
	void _CoverBanner(void);
	bool _wbfsOp(WBFS_OP op);
	bool _Home();
	bool _homeFromMenu(void);
	wstringEx _homeTitle(void);
	string _soundscapePath(void);
	void _applyThemeCfg(void);
	string _cfgTheme(void);
	void _newRandomTheme(void);
	/* menu_users.cpp */
	Config m_profiles;// who there is, and who is logged in
	Config m_profile;// the logged in user's own settings
	string m_user;// logged in; empty: nobody
	bool m_loginLoad = false;// from the login to the games: loading behind a bar, over the background
	volatile float m_loginProgress = 0.f;
	void _setLoginProgress(float progress);
	void _endLoginLoad(void);
	void _loadProfiles(void);
	void _finishMove(void);
	bool _moveProfile(const string &name, const string &to);
	void _setUserIcon(const string &user, const string &icon);
	string _renameProfile(const string &name);
	bool _confirm(const wstringEx &question, const wstringEx &yes, const wstringEx &no);
	bool _moveSaves(const string &from, const string &to);
	void _dropDeleted(const string &user);
	void _openProfile(const string &name);
	Config &_themeCfg(void);
	void _login(const string &name);
	bool _users(bool switching = false);
	bool _switchUser(void);
	bool m_switchingUser = false;// from another menu, which goes on afterwards
	wstringEx _userLabel(void);
	void _showUsers(const string &selected);
	void _hideUsers(bool instant = false);
	string _addProfile(void);
	bool _keyboard(const wstringEx &title, string &text, u32 maxLength);
	void _showKeyboard(const wstringEx &title);
	void _hideKeyboard(bool instant = false);
	void _updateKeyboard(const string &text, u32 maxLength);
	void _initUsersMenu(void);
	void _textUsers(void);
	void _updateBeads(const s16 *beads, const s16 *btns, u32 count);
	void _addGlass(const char *domain, const char *beadName, bool onGlass, SFont font, int x, int y, int w, int h, s16 &bead, s16 &btn);
	/* menu_icons.cpp */
	enum IconFit { ICON_WHOLE, ICON_CENTRED, ICON_FITTED };// the picture as it is; what's in it in the middle; and no larger than the Guest's
	bool _loadIcon(ProfileIcon &icon, const string &id, u32 w, u32 h, IconFit fit = ICON_WHOLE);
	void _freeIcon(ProfileIcon &icon);
	void _showIcon(s16 label, ProfileIcon &icon, int x, int y);
	s16 _addIconLabel(void);
	string _userIcon(const string &user);
	bool _pickIcon(string &icon);
	void _showIconPicker(int select);
	void _hideIconPicker(bool instant = false);
	void _showIconPage(int select);
	void _dropPageIcons(void);
	enum { PROFILE_NONE, PROFILE_BACK, PROFILE_RENAME, PROFILE_ICON, PROFILE_DELETE };
	int _profileChoice(void);
	string _profilePage(const string &who);
	void _showProfilePage(const string &name);
	void _hideProfilePage(bool instant = false);
	void _initIconMenus(void);
	void _textIconMenus(void);
	void _ThemeMenu(void);
	void _themeSpin(int i, int direction);
	void _themeLook(void);
	void _themePreview(bool now = false);
	void _setThemeVolume(int i, int volume);
	void _initThemeMenu(void);
	void _textThemeMenu(void);
	void _showThemeMenu(void);
	void _hideThemeMenu(bool instant = false);
	void _launchDisc(void);
	/* menu_startup.cpp */
	bool _usbDrivePresent(bool remount);
	bool _requireUsb(bool backAllowed);
	void _welcome(void);
	void _launchDiscTray(bool configHeld);
	bool _streamsSet(void);
	void _startStreams(void);
	void _prepareStream(void);
	enum StreamEnd
	{
		STREAM_CLOSED,	// with B
		STREAM_HOME,	// with HOME: it waits, to be gone back to
		STREAM_FAILED	// or given up while it was loading
	};
	StreamEnd _playStream(bool back = false);
	bool _waitForStream(void);
	void _initStreamMenu(void);
	void _hideStreamTitle(bool instant);
	void _showStreamTitle(int entry);
	void _streamError(void);
	static bool _streamNetwork(void *obj);
	bool _ExitTo();
	void _shutDown(void);
	bool _askShutDown(void);
	void _about(bool help = false);
	void _Explorer(void);
	void _Wad(const char *wad_path = NULL);
	bool _Source();
	void _PluginSettings();

//nand emu functions
	int _FindEmuPart(bool savesnand, bool searchvalid);
	string _nandPath(bool savesnand, const string &name);
	string _nandsDir(bool savesnand, int part);
	bool _checkSave(string id, int nand_type);
	bool _TestEmuNand(int epart, const char *path, bool indept);
	void _getEmuNands(void);
	void _FullNandCheck(void);
	void _listEmuNands(const char *path, vector<string> &nands);
	int _ExtractGameSave(string gameId);
	int _FlashGameSave(string gameId);
	static void * _NandDumper(void *obj);
	static void * _NandFlasher(void *obj);
	float m_progress;
	float m_fprogress;
	int m_fileprog;
	int m_filesize;
	int m_dumpsize;
	int m_filesdone;
	int m_foldersdone;
	int m_nandexentry;
//explorer menu
	const char *_FolderExplorer(const char *startPath);
	void _wadExplorer(void);
	void _refreshExplorer(s8 direction = 0);
//source menu
	void _setSrcOptions(void);
	void _updateSourceBtns(void);
	void _loadSourceImg(TexData &tex, const char *name, bool selected);
	void _buildSourceBtnList(void);
	void _selectSourceBtn(void);
	void _saveSourceSel(void);
	void _buildSeriesList(void);
	void _sortSeriesList(void);
	/* where a game's settings are kept: gameconfig1.ini's [FAVORITES], [PLAYCOUNT] and
	   [LASTPLAYED] (with _PLUGINS for plugin games), and titlesdump.ini (see _gameKeys) */
	struct GameKeys
	{
		bool plugin;
		string key;// in [PLAYCOUNT], [LASTPLAYED]
		string favKey;// in [FAVORITES]
		string dumpDomain, dumpKey;// in titlesdump.ini
		const char *fav() const { return plugin ? "FAVORITES_PLUGINS" : "FAVORITES"; }
		const char *playcount() const { return plugin ? "PLAYCOUNT_PLUGINS" : "PLAYCOUNT"; }
		const char *lastplayed() const { return plugin ? "LASTPLAYED_PLUGINS" : "LASTPLAYED"; }
	};
	void _gameKeys(const dir_discHdr *hdr, GameKeys &k);
	void _moveOldKeys(const dir_discHdr *hdr, const GameKeys &k);
	bool _isFavorite(const GameKeys &k);
	bool _isFavorite(const dir_discHdr *hdr);
	string _foldTitle(const dir_discHdr *hdr);
	string _countKey(const dir_discHdr *hdr);
	string _seriesListSig(void);
	static string _seriesKey(const string &series);
	void _updateSeriesTiles(void);
	void _selectSeriesTile(void);
//scrolling lists (menu_scroll.cpp)
	struct ScrollBar
	{
		int x, y, w, h;
		int thumbY, thumbH;// the thumb where it was last put
		int grab;// dragging the thumb: where it was grabbed, from its top; -1 when not
		bool hot;// held or pointed at: the selected image
		s16 track, thumb;
		TexData tex, texS;
	};
	void _initScrollBar(ScrollBar &bar, int x, int y, int w, int h);
	void _hideScrollBar(ScrollBar &bar, bool instant);
	void _updateScrollBar(ScrollBar &bar, u32 top, u32 shown, u32 n);
	bool _dragScrollBar(ScrollBar &bar, u32 &top, u32 shown, u32 n);
	bool _scrollList(u32 &top, int rows, u32 shown, u32 n);
	int _listStep(bool &held);
	int _listScroll(u32 shown);
	void _initSlider(Slider &s, const char *track, const char *knob, int x, int y, int w, int h);
	void _sliderLook(Slider &s, const char *track);
	void _showSlider(Slider &s, bool instant = false);
	void _hideSlider(Slider &s, bool instant);
	void _drawSlider(Slider &s, int val, bool hot);
	bool _runSliders(Slider *sliders, int count, int &changed);
	ScrollBar m_seriesBar;
	ScrollBar m_configBar;
//main settings
	void _buildConfigRows(void);
	void _updateConfigRows(bool scrolled);
	int _configSlot(void);
	void _selectConfigRow(int row);
	void _stepConfigRow(int dir, bool held);
	void _configSection(int dir);
	void _loadReturnChannels(void);
	wstringEx _configValue(int id);
	void _configChange(int id, int dir);
	void _configSlide(int r, int val);
	void _configGo(int id);
	void _switchSourceMenu(bool fromSetupBtn);
//select plugins menu
	void _updatePluginText(void);
	void _updatePluginCheckboxes(void);
//download menu functions
	void _setThrdMsg(const wstringEx &msg, float progress);
	void _setDumpMsg(const wstringEx &msg, float progress, float fileprog);
	void _downloadProgress(void *obj, int size, int position);
	int _coverDownloader();
	int _gametdbDownloaderAsync();
	int _bannerDownloader();
	int _downloadCheatFileAsync();
	//void _downloadUrl(const char *url, u8 **dl_file, u32 *dl_size);
	//static void * _downloadUrlAsync(void *obj);
	//static u8 downloadStack[8192];
	//static const u32 downloadStackSize;
	//void _netInit();
	void _initAsyncNetwork();
	static s32 _networkComplete(s32 result, void *usrData);
	bool _isNetworkAvailable();
	s32 _initNetwork();
	static void * _pThread(void *obj);
	void _start_pThread(void);
	void _stop_pThread(void);
	lwp_t m_thrdPtr;
	volatile bool m_thrdInstalling;
	volatile bool m_thrdUpdated;
	volatile bool m_thrdDone;
	vu64 m_thrdWritten;
// wbfs menu functions
	static void _addDiscProgress(int status, int total, void *user_data);
	static void _ShowProgress(int dumpstat, int dumpprog, int filestat, int fileprog, int files, int folders, const char *tmess, void *user_data);
	static void * _gameInstaller(void *obj);
	static void * _GCcopyGame(void *obj);
	bool _searchGamesByID(const char *gameId);
	int _GCgameInstaller();
// game selected menu functions
	void _extractBnr(const dir_discHdr *hdr);
	void _setCurrentItem(const dir_discHdr *hdr);
	/* a coverflow position key: the favourites-only list keeps its own ("current_item_fav") */
	string _posKey(const char *key) { return m_favorites ? string(key) + "_fav" : string(key); }
	void _cleanupBanner(bool gamechange = false, bool keepSound = false);
	void _cleanupVideo();
	bool _startVideo();
	void _playGameSound(bool keepSameSound = false);
	void _stopGameSoundThread(void);
	static void * _gameSoundThread(void *obj);
	GuiSound m_gameSound;
	volatile bool m_gameSelected;
	volatile bool m_soundThrdBusy;
	lwp_t m_gameSoundThread;
	bool m_gamesound_changed;
	/* m_gameSoundKey: which stand-in preview sound m_gameSound holds (a plugin's default sound or
	   game sound file, the GC default), empty for a game's own banner sound. m_keepSameSound tells
	   the sound thread that moving to the next game may keep that sound rather than replay it;
	   m_soundMayKeep: while that thread works out whether it keeps it, the music isn't faded */
	string m_gameSoundKey;
	bool m_keepSameSound;
	bool m_soundMayKeep;
	/* the ID of the Wii game whose banner and sound are loaded, empty for anything else: its mods and
	   game apps have the same ID and preview, so moving between them leaves it as it is */
	string m_previewGameID;
	u8 m_bnrSndVol;
	bool m_video_playing;
	
// gamelist functions
	bool _loadList(bool allSeries = false);
	void _loadSeriesList(void);
	bool _loadWiiList(void);
	bool _loadGamecubeList(void);
	struct ChannelFilter
	{
		const vector<string> *enabled;// NULL for the channels list, else platforms of the enabled plugins
		vector<string> installed;// platforms of all plugins
		bool vcWithPlugins;// VC titles are listed apart from the channels
		bool otherVcBtn;// a source button lists the VC titles of consoles without a plugin
		bool otherVC;// add those titles
		bool softwareBtn;// a source button lists the channels that are not games
		bool software;// add those channels
		bool hbcBtn;// a source button lists homebrew (a homebrew plugin magic): the Homebrew Channel goes there
		bool hbc;// add the Homebrew Channel
		vector<string> hidden;// IDs (or their beginnings) never listed
	};
	bool _channelAppListed(const char *folder);
	void _addChannelApps(void);
	bool _loadChannelList(const vector<string> *vcPlatforms = NULL, bool otherVC = false, bool software = false, bool hbc = false);
	bool _loadPluginList(void);
	string _pluginPlatform(u32 magic);
	const char *_vcPlatform(const dir_discHdr *hdr);
	/* settings/titles.ini (list/TitleDB.hpp): titles and sort keys of m_gameList */
	void _applyTitles(void);
	void _titleKey(const dir_discHdr *hdr, string &section, string &key, string &implicitParent);
	vector<string> m_sortKeys;// by m_gameList index, set by _applyTitles
	vector<string> m_franchises;// by m_gameList index: its series (see m_series), set by _applyTitles
	/* series view: the games of one series from every console. A series is a titles.ini franchise
	   up to its "/" ("Donkey Kong/Donkey Kong Land" is Donkey Kong; "Other/<name>" is Other). */
	string m_series;// the series listed, "" when a console is
	struct SeriesInfo { string name; u32 games; };
	vector<SeriesInfo> m_seriesList;// the Select Series tiles, most games first
	/* every game Select Series counts, kept while the lists it was made from stay the same */
	struct SeriesGame { string series, countKey; GameKeys keys; };
	vector<SeriesGame> m_seriesGames;
	string m_seriesGamesSig;// _seriesListSig() of m_seriesGames, "" until it is made
	string m_seriesDomain;// a series' wiiflow_lite.ini section, for _domainFromView
	bool _sourceBtnHasMagic(const char *token, bool prefix = false);
	void _addChannels(const ChannelFilter &filter);
	/* Riivolution mods launched through Friivolution (menu_riivolution.cpp) */
	struct RiivModEntry
	{
		string xml;// file name in /riivolution/
		riiv::Mod mod;
	};
	vector<RiivModEntry> m_riivMods;
	void _addRiivolutionMods(size_t firstGame);
	const RiivModEntry *_riivMod(const dir_discHdr *hdr);
	const char *_riivCoverName(const dir_discHdr *hdr);
	bool _riivCoverNameBuf(const dir_discHdr *hdr, char *buf, size_t size);
	string _riivModKey(const dir_discHdr *hdr);
	int _riivEnabledId(const dir_discHdr *hdr);
	void _showConfigRiivMod(const dir_discHdr *hdr);
	void _configRiivMod(const dir_discHdr *hdr);
	bool _riivModReady(const dir_discHdr *hdr, string *boot);
	void _launchRiivolutionMod(dir_discHdr *hdr);
	/* Homebrew apps that play a Wii game, listed with it (menu_game_apps.cpp) */
	struct GameAppEntry
	{
		string folder;// in apps/
		string id;// game ID (or its start) the app plays
		string title;
	};
	vector<GameAppEntry> m_gameApps;
	/* a game app WiiFlow starts itself ([APP_<FOLDER>] codes=...), set just before _launchWii */
	string m_appCodes;// folder of its <ID6>.gct and gc.txt; empty: a normal game
	string m_appCard;// its virtual SD card's folder
	string m_appNand;// its own saves emuNAND's name
	string _gameAppCodes(const GameAppEntry *app);
	string _gameAppNand(const dir_discHdr *hdr);
	string _ctgprConfigFile(const GameAppEntry *app);
	void _showConfigCtgpr(const string &conf);
	void _configCtgpr(const dir_discHdr *hdr);
	string _savesNandName(void);
	void _addGameApps(size_t firstGame);
	const GameAppEntry *_gameApp(const dir_discHdr *hdr);
	const char *_gameAppCoverName(const dir_discHdr *hdr);
	bool _gameAppCoverNameBuf(const dir_discHdr *hdr, char *buf, size_t size);
	bool _gameAppReady(const dir_discHdr *hdr, string *boot);
	/* separate saves for games with game apps, kept on the saves emuNAND (menu_saves.cpp) */
	string _saveTitleDir(const char *id4, const wchar_t *title);
	void _savesToUsb(void);
	void _miisToNand(void);
	bool _prepareSave(const dir_discHdr *hdr);
	string _savesNandRoot(void);
	string _channelsNandRoot(void);
	/* the saves drive (USB): GameCube memory cards, WiiWare/VC saves, emulators (menu_saves.cpp) */
	bool _usbSavesOn(void);
	bool _usbSavesReady(void);
	void _mountUsbSaves(void);
	string _channelSaveDir(const dir_discHdr *hdr);

	bool _prepareUsbSaves(const dir_discHdr *hdr);
	vector<string> _slotBCards(void);
	void _setSavesUser(const string &user);
	const string &_savesUser(void);
	string _savesPath(void);
	string _savesArg(u32 magic);
	wstringEx _slotBCardText(const string &card);
	void _cycleSlotBCard(const string &id, s8 direction);
	void _launchGameApp(dir_discHdr *hdr);
	bool _loadHomebrewList(const char *HB_Dir, bool channelApps = false);
	void _initCF(void);
	
//background handling functions
	void _getCustomBgTex(void);
	bool _composeFlowBg(TexData &bg, const string &name);
	void _setMainBg(void);
	void _setBg(const TexData &bgTex, const TexData &bglqTex);
	void _setBg(const char *domain, const char *defDomain = NULL);
	bool _setScreenBg(const string &name);
	void _updateBg(void);
	void _drawBg(void);

//source menu pages (tiers)
	bool _srcTierBack(bool home);
	void _srcTierLoad(string fn);
	void _restoreSrcTiers();
	
// misc functions
	void listThemes(const char * path, vector<string> &themes);
	bool _themeExists(const string &name);
	void _resetGCSettings(const string &id);
	void RemoveCover(const char *id);
	void _setPartition(s8 direction = 0, u8 partition = 0, u8 coverflow = 0);
	int _cacheCovers(void);
	int _cacheCover(const dir_discHdr *hdr, bool smallBox);
	void _mainLoopCommon(bool withCF = false, bool adjusting = false);
	void _loadDefaultFont(void);
	void _cleanupDefaultFont();
	void cleanup(void);
	void _Theme_Cleanup();
	void _stopSounds(void);
	void TempLoadIOS(int IOS = 0);
	void _freeForLaunch();
	void exitHandler(int ExitTo);
	const char *_domainFromView(void);
	void _showWaitMessage();
	void _hideWaitMessage();
	const wstringEx _t(const char *key, const wchar_t *def = L"") { return m_loc.getWString(m_curLanguage, key, def); }
	const wstringEx _fmt(const char *key, const wchar_t *def);
	wstringEx _getNoticeTranslation(int sorting, wstringEx curLetter);
	wstringEx _optBoolToString(int b);
	void _load_installed_cioses();
	std::map<u8, u8> _installed_cios;
	typedef std::map<u8, u8>::iterator CIOSItr;// we can use this for both maps.
	std::map<u8, u8> _cios_base;

//game boot functions
	void _launch(const dir_discHdr *hdr);
	void _launchWii(dir_discHdr *hdr, bool dvd, bool disc_cfg = false);
	void _launchChannel(dir_discHdr *hdr);
	void _launchHomebrew(const char *filepath, vector<string> arguments, bool keepFakemoteHint = false);
	void _launchGC(dir_discHdr *hdr, bool disc);
	void _launchPlugin(dir_discHdr *hdr);
	void _launchShutdown();
	vector<string> _getMetaXML(const char *bootpath);
	int _loadGameIOS(u8 ios, int userIOS, const char *id, bool RealNAND_Channels = false, bool forceReload = false);
	bool _loadFile(u8 * &buffer, u32 &size, const char *path, const char *file);// gameconfig.txt and cheats.gct

//
	struct SOption { const char id[11]; const wchar_t text[16]; };

	static const SOption _GlobalVideoModes[6];
	static const SOption _VideoModes[7];
	static const SOption _languages[11];
	static const SOption _GlobalDeflickerOptions[6];
	static const SOption _DeflickerOptions[7];
	static const SOption _GlobalVideoWidths[2];
	static const SOption _VideoWidths[3];
	static const SOption _AspectRatio[3];
	static const SOption _WidescreenWiiu[3];
	static const SOption _vidModePatch[4];
	static const SOption _debugger[3];
	static const SOption _hooktype[8];
	static const SOption _privateServer[3];
	
	static const SOption _GlobalGCvideoModes[6];
	static const SOption _GCvideoModes[7];
	static const SOption _GlobalGClanguages[7];
	static const SOption _GClanguages[8];
	static const SOption _GlobalGCLoaders[2];
	static const SOption _GCLoader[3];
	static const SOption _NinEmuCard[5];

	static const SOption _NandEmu[2];
	static const SOption _SaveEmu[4];
	static const SOption _GlobalSaveEmu[3];
	
// thread stuff
	mutex_t m_mutex;
	wstringEx m_thrdMessage;
	volatile float m_thrdProgress;
	volatile float m_fileProgress;
	volatile bool m_thrdMessageAdded;
	volatile bool m_thrdStop;
	volatile bool m_thrdWorking;
	volatile bool m_thrdNetwork;
};

extern CMenu mainMenu;

#define ARRAY_SIZE(a)		(sizeof a / sizeof a[0])

#endif // !defined(__MENU_HPP)
