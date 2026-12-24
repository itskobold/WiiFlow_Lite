/* Per-game controller mappings: the controller button in the game menu (between favourite and
   settings) opens a page for each scheme that can be remapped for the title: a controller, or for
   Wii games each controller the game reads that the DS4 can stand in for (controls_maps.cpp has
   the schemes, their inputs and defaults).

   Each page lists the scheme's inputs with the button each is on. Selecting one (A) shows
   "Press..." in it, highlighted: the next button pressed on that page's controller (any player)
   is put on the input and taken off any other input that had it, and the page is saved at once,
   to settings/controls.ini. Nothing pressed for 5 seconds leaves it as it was.

   Which controller a press counts from:
   - sideways Wii Remote, Wii Remote + Nunchuk: a Wii Remote (with a real Nunchuk for the latter)
   - Classic Controller: a Classic Controller or Wii U Pro Controller
   - GameCube: a GameCube controller
   - DS4: in WiiFlow's menus fakemote shows a DS4 as a Wii Remote + Nunchuk whose Nunchuk never
     moves (its motion is all zeros), which tells it from a real one; its buttons are read back
     through fakemote's map. That map has no Wii button for L2, R2, L3 and R3; a DS4 switched to
     a Classic Controller (L2 + R2 + L3 + R3) shows L2 and R2 as ZL and ZR, so a Classic
     Controller's buttons count on the DS4's pages too, read the same way.

   A Wii game's saved pages go to fakemote in its launch hint (_savedWiiMaps), a plugin game's to
   its emulator (_launchControls), a GameCube game's to Nintendont in its config, and the DS4's to
   fakemote as for a plugin game (_launchGCControls). A game app (menu_game_apps.cpp) has mappings of its own.

   Greyed out (no schemes): homebrew, GameCube games that start in Devolution or the Slippi
   Nintendont, the Homebrew Channel, plugins that aren't one of the six emulators, and the Wii games fakemote
   can't stand in for (a guitar or MotionPlus is required). */

#include <stdlib.h>
#include <ogc/lwp_watchdog.h>
#include "menu.hpp"
#include "controls_maps.hpp"
#include "channel/fakemote_hint.hpp"
#include "loader/sys.h"
#include "loader/utils.h"

using namespace ctl;

extern const u8 ctrlpad_png[];

#define CTRL_FILENAME "controls.ini"
#define CTRL_ROWS 8
#define CAPTURE_TIMEOUT_MS 5000

static string ctrlDomain;// the game's key: its section in controls.ini
static const Scheme *ctrlSchemes[MAX_SCHEMES];
static int ctrlSchemeCount = 0;
static int ctrlPage = 0;
static Assign ctrlVals[MAX_INPUTS];// the page's inputs' buttons
static int ctrlCapture = -1;// the input waiting for a press
static u64 ctrlCaptureStart = 0;
static u8 ctrlStickDir[WPAD_MAX_WIIMOTES][3];// last direction of each player's Classic, Wii U Pro and GameCube right stick

/* Wii games that need a guitar or MotionPlus (WiiTDB), by the first 3 characters of the ID */
static const char *const lockedWiiGames[] = {
	"RGH",// Guitar Hero III
	"SXA",// Guitar Hero World Tour
	"SXB",// Guitar Hero: Metallica
	"SXE",// Guitar Hero 5
	"SXI",// Guitar Hero: Warriors of Rock
	"SOU",// Skyward Sword
	"RZT",// Wii Sports Resort
};

int CMenu::_controlSchemes(const dir_discHdr *hdr, const Scheme **out)
{
	if(hdr == NULL)
		return 0;
	switch(hdr->type)
	{
		case TYPE_WII_GAME:// a Riivolution mod or game app has its game's ID
			for(u8 i = 0; i < ARRAY_SIZE(lockedWiiGames); ++i)
				if(strncmp(hdr->id, lockedWiiGames[i], 3) == 0)
					return 0;
			return wiiSchemes(hdr->id, false, out);
		case TYPE_CHANNEL:
		case TYPE_EMUCHANNEL:
		{
			u64 title = TITLE_ID(hdr->settings[0], hdr->settings[1]);
			if(title == HBC_OHBC || title == HBC_LULZ || title == HBC_108 || title == HBC_JODI || title == HBC_HAXX)
				return 0;// whatever it starts runs under its title, and homebrew stays as it is
			return wiiSchemes(hdr->id, _vcPlatform(hdr) != NULL, out);
		}
		case TYPE_PLUGIN:
		{
			int emu = FakemoteHint_Emulator(m_plugin.GetDolName(hdr->settings[0]));
			if(emu == FMEMU_NONE)
				return 0;
			string magic = sfmt("%08x", hdr->settings[0]);
			bool gba = m_platform.has("PLUGINS", magic) && strcasecmp(m_platform.getString("PLUGINS", magic).c_str(), "GBA") == 0;
			return emulatorSchemes(emu, gba, out);
		}
		case TYPE_GC_GAME:
			if(!m_nintendont_installed || _gcLoader(hdr->id) != NINTENDONT || _gcSlippi(hdr->id))
				return 0;
			return gameCubeSchemes(out);
		default:// homebrew
			return 0;
	}
}

/* The colour most of a texture's opaque pixels have (RGBA8 textures only) */
static bool mainColour(const TexData &tex, u8 rgb[3])
{
	if(tex.data == NULL || tex.format != GX_TF_RGBA8 || tex.width == 0 || tex.height == 0)
		return false;
	struct { u32 rgb, count; } seen[8];
	u8 nSeen = 0;
	/* 4x4 pixel tiles of 64 bytes: 16 alpha-red pairs, then 16 green-blue pairs */
	u32 tiles = (tex.width / 4) * (tex.height / 4);
	for(u32 t = 0; t < tiles; ++t)
	{
		const u8 *d = tex.data + t * 64;
		for(u8 k = 0; k < 16; ++k)
		{
			if(d[2 * k] != 0xFF)
				continue;
			u32 c = d[2 * k + 1] << 16 | d[32 + 2 * k] << 8 | d[33 + 2 * k];
			u8 i;
			for(i = 0; i < nSeen && seen[i].rgb != c; ++i)
				;
			if(i < nSeen)
				++seen[i].count;
			else if(nSeen < ARRAY_SIZE(seen))
			{
				seen[nSeen].rgb = c;
				seen[nSeen].count = 1;
				++nSeen;
			}
		}
	}
	if(nSeen == 0)
		return false;
	u8 best = 0;
	for(u8 i = 1; i < nSeen; ++i)
		if(seen[i].count > seen[best].count)
			best = i;
	rgb[0] = seen[best].rgb >> 16;
	rgb[1] = seen[best].rgb >> 8;
	rgb[2] = seen[best].rgb;
	return true;
}

/* A button that does nothing for this title keeps the theme's colour, faded to this alpha */
static const u8 OFF_ALPHA = 0x60;

/* Every pixel of an RGBA8 texture made this colour (NULL: left in its own), its alpha scaled by
   alpha / 255 */
static void tint(TexData &tex, const u8 *rgb, u8 alpha)
{
	if(tex.data == NULL || tex.format != GX_TF_RGBA8)
		return;
	u32 tiles = (tex.width / 4) * (tex.height / 4);
	for(u32 t = 0; t < tiles; ++t)
	{
		u8 *d = tex.data + t * 64;
		for(u8 k = 0; k < 16; ++k)
		{
			d[2 * k] = (u8)(d[2 * k] * alpha / 255);
			if(rgb == NULL)
				continue;
			d[2 * k + 1] = rgb[0];
			d[32 + 2 * k] = rgb[1];
			d[33 + 2 * k] = rgb[2];
		}
	}
	DCFlushRange(tex.data, tex.dataSize);
}

/* The controller icon in the colours of the theme's settings button (white, and its accent when
   selected), and faded for a title with nothing to remap. */
void CMenu::_makeControlsIcon(const TexData &settings, const TexData &settingsSel)
{
	for(u8 i = 0; i < ARRAY_SIZE(m_gameCtrlTex); ++i)
		TexHandle.Cleanup(m_gameCtrlTex[i]);
	m_gameCtrlState = -1;
	TexData icon;
	if(TexHandle.fromPNG(icon, ctrlpad_png, GX_TF_RGBA8) != TE_OK)
		return;
	u8 normal[3] = { 0xFF, 0xFF, 0xFF };
	u8 selected[3] = { 0x15, 0xB1, 0xFE };
	mainColour(settings, normal);
	mainColour(settingsSel, selected);
	const u8 *colours[3] = { normal, selected, normal };
	const u8 alphas[3] = { 0xFF, 0xFF, OFF_ALPHA };
	for(u8 i = 0; i < ARRAY_SIZE(m_gameCtrlTex); ++i)
		if(TexHandle.CopyTexture(icon, m_gameCtrlTex[i]))
			tint(m_gameCtrlTex[i], colours[i], alphas[i]);
	TexHandle.Cleanup(icon);
}

/* The settings button's images: the theme's own two, and a faded copy for a title with no
   settings of its own */
void CMenu::_makeSettingsIcon(const TexData &normal, const TexData &selected)
{
	TexHandle.Cleanup(m_gameSetTex[2]);// the only one that isn't the theme's
	m_gameSetTex[0] = normal;
	m_gameSetTex[1] = selected;
	if(TexHandle.CopyTexture(normal, m_gameSetTex[2]))
		tint(m_gameSetTex[2], NULL, OFF_ALPHA);
	m_gameSetState = -1;
}

/* The settings button for this title: greyed out and passed over when it has none */
void CMenu::_updateSettingsBtn(const dir_discHdr *hdr)
{
	int state = _hasGameSettings(hdr) ? 0 : 2;
	if(state == m_gameSetState)
		return;
	m_gameSetState = state;
	if(state == 0)
		m_btnMgr.setBtnTexture(m_gameBtnSettings, m_gameSetTex[0], m_gameSetTex[1], false);
	else
		m_btnMgr.setBtnTexture(m_gameBtnSettings, m_gameSetTex[2], m_gameSetTex[2], false);
	m_btnMgr.setDisabled(m_gameBtnSettings, state != 0);
}

/* The controller button for this title: greyed out and passed over when it has nothing to remap */
void CMenu::_updateControlsBtn(const dir_discHdr *hdr)
{
	const Scheme *schemes[MAX_SCHEMES];
	int state = _controlSchemes(hdr, schemes) > 0 ? 0 : 2;
	if(state == m_gameCtrlState)
		return;
	m_gameCtrlState = state;
	if(state == 0)
		m_btnMgr.setBtnTexture(m_gameBtnControls, m_gameCtrlTex[0], m_gameCtrlTex[1], false);
	else
		m_btnMgr.setBtnTexture(m_gameBtnControls, m_gameCtrlTex[2], m_gameCtrlTex[2], false);
	m_btnMgr.setDisabled(m_gameBtnControls, state != 0);
}

/* The page's fields: two columns of an input's name and a button showing what it's on. Placed in
   code (no theme keys), in the theme's fonts and button images. */
void CMenu::_initConfigControlsMenu(void)
{
	SFont lblFont = theme.lblFont;
	lblFont.lineSpacing = lblFont.fSize;// text is centred on its line height
	SFont btnFont = theme.btnFont;
	btnFont.lineSpacing = btnFont.fSize;
	SButtonTextureSet texSet;
	texSet.left = theme.btnTexL;
	texSet.right = theme.btnTexR;
	texSet.center = theme.btnTexC;
	texSet.leftSel = theme.btnTexLS;
	texSet.rightSel = theme.btnTexRS;
	texSet.centerSel = theme.btnTexCS;
	for(int i = 0; i < MAX_INPUTS; ++i)
	{
		int col = i / CTRL_ROWS, row = i % CTRL_ROWS;
		int x = 20 + col * 310, y = 82 + row * 39;
		m_ctrlLbl[i] = m_btnMgr.addLabel(lblFont, L"", x, y, 148, 34, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
		m_ctrlBtn[i] = m_btnMgr.addButton(btnFont, L"", x + 152, y, 138, 34, theme.btnFontColor, texSet, theme.clickSound, NULL);
		m_btnMgr.setFixedSize(m_ctrlBtn[i]);
		m_btnMgr.hide(m_ctrlLbl[i], 0, 0, 1.f, -1.f, true);
		m_btnMgr.hide(m_ctrlBtn[i], 0, 0, 1.f, -1.f, true);
	}
}

void CMenu::_hideConfigControls(bool instant)
{
	m_btnMgr.hide(m_gameSettingsLblTitle, instant);
	m_btnMgr.hide(m_gameSettingsBtnBack, instant);
	m_btnMgr.hide(m_gameSettingsLblPage, instant);
	m_btnMgr.hide(m_gameSettingsBtnPageM, instant);
	m_btnMgr.hide(m_gameSettingsBtnPageP, instant);
	for(u8 i = 0; i < ARRAY_SIZE(m_gameSettingsLblUser); ++i)
		if(m_gameSettingsLblUser[i] != -1)
			m_btnMgr.hide(m_gameSettingsLblUser[i], instant);
	_hideConfigButtons(instant);
	for(int i = 0; i < MAX_INPUTS; ++i)
	{
		m_btnMgr.setHighlight(m_ctrlBtn[i], false);
		m_btnMgr.hide(m_ctrlLbl[i], instant);
		m_btnMgr.hide(m_ctrlBtn[i], instant);
	}
}

/* The page's buttons, from controls.ini, or the scheme's defaults */
void CMenu::_loadControlPage(void)
{
	const Scheme &s = *ctrlSchemes[ctrlPage];
	for(int i = 0; i < s.count; ++i)
	{
		string val = m_ctrlCfg.getString(ctrlDomain, sfmt("%s.%s", s.key, s.inputs[i].key));
		if(!assignFromString(val, ctrlVals[i]))
			ctrlVals[i] = defaultAssign(s, i);
	}
}

void CMenu::_showControlField(int i)
{
	if(i == ctrlCapture)
		m_btnMgr.setText(m_ctrlBtn[i], _t("ctrl1", L"Press..."));
	else
		m_btnMgr.setText(m_ctrlBtn[i], wstringEx(assignText(ctrlVals[i])));
	m_btnMgr.setHighlight(m_ctrlBtn[i], i == ctrlCapture);
}

void CMenu::_showConfigControls(void)
{
	_setBg("GAME_SETTINGS/BG");
	for(u8 i = 0; i < ARRAY_SIZE(m_gameSettingsLblUser); ++i)
		if(m_gameSettingsLblUser[i] != -1)
			m_btnMgr.show(m_gameSettingsLblUser[i]);
	m_btnMgr.show(m_gameSettingsBtnBack);
	_hideConfigButtons();

	const Scheme &s = *ctrlSchemes[ctrlPage];
	m_btnMgr.setText(m_gameSettingsLblTitle, s.title);
	m_btnMgr.show(m_gameSettingsLblTitle);
	if(ctrlSchemeCount > 1)
	{
		m_btnMgr.setText(m_gameSettingsLblPage, wfmt(L"%i / %i", ctrlPage + 1, ctrlSchemeCount));
		m_btnMgr.show(m_gameSettingsLblPage);
		m_btnMgr.show(m_gameSettingsBtnPageM);
		m_btnMgr.show(m_gameSettingsBtnPageP);
	}
	else
	{
		m_btnMgr.hide(m_gameSettingsLblPage);
		m_btnMgr.hide(m_gameSettingsBtnPageM);
		m_btnMgr.hide(m_gameSettingsBtnPageP);
	}
	for(int i = 0; i < MAX_INPUTS; ++i)
	{
		if(i < s.count)
		{
			m_btnMgr.setText(m_ctrlLbl[i], s.inputs[i].label);
			_showControlField(i);
			m_btnMgr.show(m_ctrlLbl[i]);
			m_btnMgr.show(m_ctrlBtn[i]);
		}
		else
		{
			m_btnMgr.setHighlight(m_ctrlBtn[i], false);
			m_btnMgr.hide(m_ctrlLbl[i]);
			m_btnMgr.hide(m_ctrlBtn[i]);
		}
	}
}

/* a Wii Remote button; sideways: the d-pad as the Remote is held, its d-pad on the left */
static u8 wiiButton(u32 bits, bool sideways)
{
	static const struct { u32 bit; u8 b, side; } map[] = {
		{ WPAD_BUTTON_A, W_A, W_A }, { WPAD_BUTTON_B, W_B, W_B }, { WPAD_BUTTON_1, W_1, W_1 }, { WPAD_BUTTON_2, W_2, W_2 },
		{ WPAD_BUTTON_PLUS, W_PLUS, W_PLUS }, { WPAD_BUTTON_MINUS, W_MINUS, W_MINUS }, { WPAD_BUTTON_HOME, W_HOME, W_HOME },
		{ WPAD_BUTTON_UP, W_UP, W_LEFT }, { WPAD_BUTTON_DOWN, W_DOWN, W_RIGHT },
		{ WPAD_BUTTON_LEFT, W_LEFT, W_DOWN }, { WPAD_BUTTON_RIGHT, W_RIGHT, W_UP },
	};
	for(u8 i = 0; i < ARRAY_SIZE(map); ++i)
		if(bits & map[i].bit)
			return sideways ? map[i].side : map[i].b;
	return NONE;
}

static u8 classicButton(u32 bits)
{
	static const struct { u32 bit; u8 b; } map[] = {
		{ WPAD_CLASSIC_BUTTON_A, C_A }, { WPAD_CLASSIC_BUTTON_B, C_B }, { WPAD_CLASSIC_BUTTON_X, C_X }, { WPAD_CLASSIC_BUTTON_Y, C_Y },
		{ WPAD_CLASSIC_BUTTON_FULL_L, C_L }, { WPAD_CLASSIC_BUTTON_FULL_R, C_R }, { WPAD_CLASSIC_BUTTON_ZL, C_ZL }, { WPAD_CLASSIC_BUTTON_ZR, C_ZR },
		{ WPAD_CLASSIC_BUTTON_PLUS, C_PLUS }, { WPAD_CLASSIC_BUTTON_MINUS, C_MINUS }, { WPAD_CLASSIC_BUTTON_HOME, C_HOME },
		{ WPAD_CLASSIC_BUTTON_UP, C_UP }, { WPAD_CLASSIC_BUTTON_DOWN, C_DOWN }, { WPAD_CLASSIC_BUTTON_LEFT, C_LEFT }, { WPAD_CLASSIC_BUTTON_RIGHT, C_RIGHT },
	};
	for(u8 i = 0; i < ARRAY_SIZE(map); ++i)
		if(bits & map[i].bit)
			return map[i].b;
	return NONE;
}

static u8 gameCubeButton(u32 bits)
{
	static const struct { u32 bit; u8 b; } map[] = {
		{ PAD_BUTTON_A, G_A }, { PAD_BUTTON_B, G_B }, { PAD_BUTTON_X, G_X }, { PAD_BUTTON_Y, G_Y },
		{ PAD_TRIGGER_Z, G_Z }, { PAD_TRIGGER_L, G_L }, { PAD_TRIGGER_R, G_R }, { PAD_BUTTON_START, G_START },
		{ PAD_BUTTON_UP, G_UP }, { PAD_BUTTON_DOWN, G_DOWN }, { PAD_BUTTON_LEFT, G_LEFT }, { PAD_BUTTON_RIGHT, G_RIGHT },
	};
	for(u8 i = 0; i < ARRAY_SIZE(map); ++i)
		if(bits & map[i].bit)
			return map[i].b;
	return NONE;
}

/* fakemote's DS4 -> Wii Remote + Nunchuk map (input_device.c), the other way round */
static u8 ds4FromWii(u32 bits)
{
	static const struct { u32 bit; u8 b; } map[] = {
		{ WPAD_BUTTON_A, D_CROSS }, { WPAD_BUTTON_B, D_CIRCLE }, { WPAD_BUTTON_1, D_TRIANGLE }, { WPAD_BUTTON_2, D_SQUARE },
		{ WPAD_BUTTON_PLUS, D_OPTIONS }, { WPAD_BUTTON_MINUS, D_SHARE }, { WPAD_BUTTON_HOME, D_PS },
		{ WPAD_BUTTON_UP, D_UP }, { WPAD_BUTTON_DOWN, D_DOWN }, { WPAD_BUTTON_LEFT, D_LEFT }, { WPAD_BUTTON_RIGHT, D_RIGHT },
		{ WPAD_NUNCHUK_BUTTON_C, D_L1 }, { WPAD_NUNCHUK_BUTTON_Z, D_R1 },
	};
	for(u8 i = 0; i < ARRAY_SIZE(map); ++i)
		if(bits & map[i].bit)
			return map[i].b;
	return NONE;
}

/* a stick's direction: 0 none, 1 up, 2 down, 3 left, 4 right */
static u8 stickDirXY(int x, int y, int threshold)
{
	if(abs(x) < threshold && abs(y) < threshold)
		return 0;
	if(abs(y) >= abs(x))
		return y > 0 ? 1 : 2;
	return x < 0 ? 3 : 4;
}

static u8 stickDirAng(float mag, float ang)// ang: 0 up, 90 right, -90 left
{
	if(mag < 0.6f)
		return 0;
	if(ang >= -45.f && ang <= 45.f)
		return 1;
	if(ang > 45.f && ang < 135.f)
		return 4;
	if(ang < -45.f && ang > -135.f)
		return 3;
	return 2;
}

/* a channel's DS4, shown by fakemote as a Wii Remote + Nunchuk that never moves */
static bool isDs4(const WPADData *wd)
{
	return wd->exp.type == WPAD_EXP_NUNCHUK && wd->exp.nunchuk.accel.x == 0 && wd->exp.nunchuk.accel.y == 0 && wd->exp.nunchuk.accel.z == 0;
}

/* The button newly pressed this frame on a controller of this kind (any player), or NONE.
   Right sticks count too, as a direction pushed most of the way. */
u8 CMenu::_captureControl(u8 kind)
{
	u8 found = NONE;
	for(int chan = 0; chan < WPAD_MAX_WIIMOTES; ++chan)
	{
		const WPADData *w = wd[chan];
		bool classic = w->exp.type == WPAD_EXP_CLASSIC;
		u8 dirs[3] = { 0, 0, 0 };
		if(classic)
			dirs[0] = stickDirAng(w->exp.classic.rjs.mag, w->exp.classic.rjs.ang);
		dirs[1] = stickDirXY(WUPC_rStickX(chan), WUPC_rStickY(chan), 500);
		dirs[2] = stickDirXY(PAD_SubStickX(chan), PAD_SubStickY(chan), 50);
		u8 newDir[3];
		for(int k = 0; k < 3; ++k)
		{
			newDir[k] = dirs[k] != ctrlStickDir[chan][k] ? dirs[k] : 0;
			ctrlStickDir[chan][k] = dirs[k];
		}
		if(found != NONE)
			continue;
		u32 pressed = wii_btnsPressed[chan];
		u8 b = NONE;
		switch(kind)
		{
			case K_SIDEWAYS:
				if(!isDs4(w) && w->exp.type != WPAD_EXP_GUITARHERO3)
					b = wiiButton(pressed & 0xFFFF, true);
				break;
			case K_NUNCHUK:
				if(w->exp.type == WPAD_EXP_NUNCHUK && !isDs4(w))
				{
					b = wiiButton(pressed & 0xFFFF, false);
					if(b == NONE && (pressed & WPAD_NUNCHUK_BUTTON_C))
						b = N_C;
					else if(b == NONE && (pressed & WPAD_NUNCHUK_BUTTON_Z))
						b = N_Z;
				}
				break;
			case K_CLASSIC:
			case K_DS4:
			{
				u8 c = NONE;
				if(classic)
					c = classicButton(pressed);
				if(c == NONE)
					c = classicButton(wupc_btnsPressed[chan]);
				static const u8 rs[5] = { NONE, C_RS_UP, C_RS_DOWN, C_RS_LEFT, C_RS_RIGHT };
				if(c == NONE && newDir[0] != 0)
					c = rs[newDir[0]];
				if(c == NONE && newDir[1] != 0)
					c = rs[newDir[1]];
				if(kind == K_CLASSIC)
					b = c;
				else
				{
					b = ds4FromClassic(c);// a DS4 switched to a Classic Controller
					if(b == NONE && isDs4(w))
						b = ds4FromWii(pressed);
				}
				break;
			}
			case K_GAMECUBE:
			{
				static const u8 cs[5] = { NONE, G_C_UP, G_C_DOWN, G_C_LEFT, G_C_RIGHT };
				b = gameCubeButton(PAD_ButtonsDown(chan));
				if(b == NONE && newDir[2] != 0)
					b = cs[newDir[2]];
				break;
			}
		}
		found = b;
	}
	return found;
}

/* The game's section in controls.ini: its key, with a ROM name's brackets, which would end the
   [section], made parentheses */
static string controlsDomain(const string &key)
{
	string d = key;
	for(u32 i = 0; i < d.size(); ++i)
		if(d[i] == '[')
			d[i] = '(';
		else if(d[i] == ']')
			d[i] = ')';
	return d;
}

/* An input's buttons: the saved ones, or the scheme's default */
static Assign savedAssign(Config &cfg, const string &domain, const Scheme &s, int i)
{
	Assign a;
	if(!assignFromString(cfg.getString(domain, sfmt("%s.%s", s.key, s.inputs[i].key)), a))
		a = defaultAssign(s, i);
	return a;
}

/* Every scheme goes to the emulator, saved or not, so a game's mappings are all WiiFlow's once
   any is changed: "WFCTL:classic.a=C_A;classic.b=C_B;..." (wfctl.h in the emulators). The DS4
   isn't one of them: fakemote puts its buttons on the Classic Controller's (ds4ClassicMap).
   With nothing saved, false: the emulator keeps its own maps. The DS4 still gets its map if the
   console has DS4 defaults (Scheme::fromClassic false); the others' are what fakemote does itself. */
bool CMenu::_launchControls(const dir_discHdr *hdr, string &arg, u8 *ds4Map, u8 &ds4Count)
{
	const Scheme *schemes[MAX_SCHEMES];
	int count = _controlSchemes(hdr, schemes);
	ds4Count = 0;
	if(count == 0 || hdr->type != TYPE_PLUGIN)
		return false;
	GameKeys keys;
	_gameKeys(hdr, keys);
	string domain = controlsDomain(keys.key);
	m_ctrlCfg.load(fmt("%s/" CTRL_FILENAME, m_settingsDir.c_str()));
	const bool saved = m_ctrlCfg.hasDomain(upperCase(domain));
	Assign ds4[MAX_INPUTS], classic[MAX_INPUTS];
	const Scheme *ds4Scheme = NULL, *classicScheme = NULL;
	arg = "WFCTL:";
	for(int k = 0; k < count; ++k)
	{
		const Scheme &s = *schemes[k];
		if(s.kind == K_DS4)
		{
			ds4Scheme = &s;
			for(int i = 0; i < s.count; ++i)
				ds4[i] = savedAssign(m_ctrlCfg, domain, s, i);
			continue;
		}
		Assign *keep = s.kind == K_CLASSIC ? classic : NULL;
		if(keep)
			classicScheme = &s;
		for(int i = 0; i < s.count; ++i)
		{
			Assign a = savedAssign(m_ctrlCfg, domain, s, i);
			if(keep)
				keep[i] = a;
			arg += sfmt("%s.%s=%s;", s.key, s.inputs[i].key, assignToString(a).c_str());
		}
	}
	if(arg[arg.size() - 1] == ';')
		arg.erase(arg.size() - 1);
	if(ds4Scheme != NULL && classicScheme != NULL && (saved || !ds4Scheme->fromClassic) && ds4Scheme->count == classicScheme->count)
		ds4Count = ds4ClassicMap(ds4, classic, ds4Scheme->count, ds4Map);
	gprintf("controls for %s: %s, %u DS4 buttons\n", domain.c_str(), saved ? arg.c_str() : "default", ds4Count);
	return saved;
}

/* A GameCube game's pages, saved or default: Nintendont's two maps (NIN_CFG's PadMap: Classic
   Controller, then Nunchuk) and the DS4's for fakemote's launch hint, which shows it to Nintendont
   as a Classic Controller */
void CMenu::_launchGCControls(const char *id, u16 *padMaps, u8 *ds4Map, u8 &ds4Count)
{
	const Scheme *schemes[MAX_SCHEMES];
	const int count = gameCubeSchemes(schemes);
	const string domain = controlsDomain(string(id, strnlen(id, 6)));
	m_ctrlCfg.load(fmt("%s/" CTRL_FILENAME, m_settingsDir.c_str()));
	Assign ds4[MAX_INPUTS], classic[MAX_INPUTS], nunchuk[MAX_INPUTS];
	int ds4Inputs = 0;
	for(int k = 0; k < count; ++k)
	{
		const Scheme &s = *schemes[k];
		Assign *vals = s.kind == K_DS4 ? ds4 : s.kind == K_CLASSIC ? classic : nunchuk;
		for(int i = 0; i < s.count; ++i)
			vals[i] = savedAssign(m_ctrlCfg, domain, s, i);
		if(s.kind == K_DS4)
			ds4Inputs = s.count;
		else
			nintendontMap(s, vals, padMaps + (s.kind == K_CLASSIC ? 0 : NIN_MAP_INPUTS));
	}
	ds4Count = ds4ClassicMap(ds4, classic, ds4Inputs, ds4Map);
	gprintf("controls for %s: %s, %u DS4 buttons\n", domain.c_str(), m_ctrlCfg.hasDomain(upperCase(domain)) ? "saved" : "default", ds4Count);
}

/* The pages of a Wii game, mod, game app or channel that have been saved, for fakemote's launch
   hint. The Wii Remote's go together: those not saved are the defaults, fakemote's own. */
void CMenu::_savedWiiMaps(const dir_discHdr *hdr, FakemoteMaps &maps)
{
	memset(&maps, 0, sizeof(maps));
	const Scheme *schemes[MAX_SCHEMES];
	int count = _controlSchemes(hdr, schemes);
	if(count == 0 || hdr->type == TYPE_PLUGIN)
		return;
	GameKeys keys;
	_gameKeys(hdr, keys);
	string domain = controlsDomain(keys.key);
	m_ctrlCfg.load(fmt("%s/" CTRL_FILENAME, m_settingsDir.c_str()));
	if(!m_ctrlCfg.hasDomain(upperCase(domain)))
		return;
	Assign vals[MAX_INPUTS];
	for(int k = 0; k < count; ++k)
	{
		const Scheme &s = *schemes[k];
		if(!m_ctrlCfg.has(domain, sfmt("%s.%s", s.key, s.inputs[0].key)))
			continue;// a page is saved whole, or not at all
		bool wii = false;
		for(int m = 0; m < WII_MAPS; ++m)
			wii = wii || wiiMapScheme(m) == &s;
		if(wii)
		{
			maps.hasWii = true;
			continue;
		}
		for(int i = 0; i < s.count; ++i)
			vals[i] = savedAssign(m_ctrlCfg, domain, s, i);
		maps.classicCount = wiiClassicMap(s, vals, maps.classic);
	}
	for(int m = 0; maps.hasWii && m < WII_MAPS; ++m)
	{
		const Scheme &s = *wiiMapScheme(m);
		for(int i = 0; i < s.count; ++i)
			vals[i] = savedAssign(m_ctrlCfg, domain, s, i);
		wiiButtonMap(m, vals, maps.wii + m * WII_MAP_BUTTONS);
	}
	gprintf("controls for %s: %u DS4 buttons as a Classic Controller, Wii Remote maps %s\n", domain.c_str(), maps.classicCount, maps.hasWii ? "saved" : "default");
}

void CMenu::_configControls(const dir_discHdr *hdr)
{
	ctrlSchemeCount = _controlSchemes(hdr, ctrlSchemes);
	if(ctrlSchemeCount == 0)
		return;
	GameKeys keys;
	_gameKeys(hdr, keys);
	ctrlDomain = controlsDomain(keys.key);
	m_ctrlCfg.load(fmt("%s/" CTRL_FILENAME, m_settingsDir.c_str()));
	ctrlPage = 0;
	ctrlCapture = -1;
	_loadControlPage();
	_showConfigControls();
	while(!m_exit)
	{
		_mainLoopCommon();
		const Scheme &s = *ctrlSchemes[ctrlPage];
		if(ctrlCapture >= 0)
		{
			/* every button goes to the input: none works the menu until it's done */
			u8 b = _captureControl(s.kind);
			int i = ctrlCapture;
			if(b != NONE)
			{
				assignButton(ctrlVals, s.count, i, b);
				for(int k = 0; k < s.count; ++k)// the whole scheme, so the file has all of it
					m_ctrlCfg.setString(ctrlDomain, sfmt("%s.%s", s.key, s.inputs[k].key), assignToString(ctrlVals[k]));
				m_ctrlCfg.save();
				m_btnMgr.playClick();
			}
			else if(ticks_to_millisecs(diff_ticks(ctrlCaptureStart, gettick())) < CAPTURE_TIMEOUT_MS)
				continue;
			ctrlCapture = -1;
			for(int k = 0; k < s.count; ++k)
				_showControlField(k);
			continue;
		}
		if(BTN_B_PRESSED)
		{
			_shortcutClick();
			break;
		}
		else if(BTN_HOME_PRESSED)// the Home menu on top of this one
		{
			_shortcutClick();
			_hideConfigControls();
			if(_homeFromMenu())
				break;
			_showConfigControls();
			continue;
		}
		int page = ctrlPage;
		if(BTN_UP_PRESSED)
			m_btnMgr.stepDir(0, -1);
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.stepDir(0, 1);
		/* left and right move between the columns, and past them to the next page */
		else if(BTN_LEFT_PRESSED && m_btnMgr.stepDir(-1, 0) != 1)
			page = ctrlPage - 1;
		else if(BTN_RIGHT_PRESSED && m_btnMgr.stepDir(1, 0) != 1)
			page = ctrlPage + 1;
		else if(BTN_MINUS_PRESSED || (BTN_A_PRESSED && m_btnMgr.selected(m_gameSettingsBtnPageM)))
			page = ctrlPage - 1;
		else if(BTN_PLUS_PRESSED || (BTN_A_PRESSED && m_btnMgr.selected(m_gameSettingsBtnPageP)))
			page = ctrlPage + 1;
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(m_gameSettingsBtnBack))
				break;
			for(int i = 0; i < s.count; ++i)
				if(m_btnMgr.selected(m_ctrlBtn[i]))
				{
					ctrlCapture = i;
					ctrlCaptureStart = gettick();
					/* a stick already pushed doesn't count until it's let go */
					u8 kind = s.kind;
					_captureControl(kind);
					_showControlField(i);
					break;
				}
		}
		if(page != ctrlPage && ctrlSchemeCount > 1)
		{
			ctrlPage = (page + ctrlSchemeCount) % ctrlSchemeCount;
			if(BTN_LEFT_PRESSED || BTN_MINUS_PRESSED)
				m_btnMgr.click(m_gameSettingsBtnPageM);
			else if(BTN_RIGHT_PRESSED || BTN_PLUS_PRESSED)
				m_btnMgr.click(m_gameSettingsBtnPageP);
			_loadControlPage();
			_showConfigControls();
		}
	}
	_hideConfigControls();
	ctrlCapture = -1;
}
