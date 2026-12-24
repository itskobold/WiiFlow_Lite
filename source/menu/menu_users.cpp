/* The users ("profiles"): the screen they log in on, and the on-screen keyboard a new one is named
   with. Up to USERS_MAX users and the Guest, who is always there. Whoever is logged in stays so,
   also through games and restarts, until another is chosen: Switch User in the Home menu, or
   "Playing as" above a game's preview.

   On the USB drive, in USB_PROFILES_DIR:
     profiles.ini          [PROFILES] users=<name>|<name>..., current=<name> (empty: nobody logged in),
                           last=<name> (highlighted on the login screen)
     <name>/settings.ini   what each user has for themselves: the Theme menu's settings, in [GENERAL]
                           under the names they have in wiiflow_lite.ini, whose values a new user
                           starts with
     <name>/...            their saves (menu_saves.cpp)
   All other settings are shared, and the Miis. */
#include <algorithm>
#include "menu.hpp"

#define USERS_MAX		4
#define USER_NAME_MAX	10

/* ------------------------------------------------------------------ the profiles */

static vector<string> users;// without the Guest

static string usersDir(void)
{
	return sfmt("%s:/" USB_PROFILES_DIR, DeviceName[USB1]);
}

/* reads who there is and who is logged in; before the theme is loaded, which is the user's own */
void CMenu::_loadProfiles(void)
{
	users.clear();
	m_user.clear();
	if(isWiiVC || !DeviceHandle.IsInserted(USB1))// without the drive WiiFlow asks for it and starts again
		return;
	m_profiles.unload();
	m_profiles.load(sfmt("%s/profiles.ini", usersDir().c_str()).c_str());
	vector<string> names = m_profiles.getStrings("PROFILES", "users", '|');
	for(u32 n = 0; n < names.size() && users.size() < USERS_MAX; ++n)
		if(!names[n].empty())
			users.push_back(names[n]);
	const string current = m_profiles.getString("PROFILES", "current", "");
	if(current == USERS_GUEST || std::find(users.begin(), users.end(), current) != users.end())
		_openProfile(current);
}

void CMenu::_openProfile(const string &name)
{
	static const char *own[] = { "theme", "random_theme", "soundscape", "sound_volume_music", "sound_volume_rain" };
	const string dir = usersDir() + "/" + name;
	fsop_MakeFolder(dir.c_str());
	m_user = name;
	_setSavesUser(name);
	m_profile.unload();
	m_profile.load(sfmt("%s/settings.ini", dir.c_str()).c_str());
	for(u32 k = 0; k < ARRAY_SIZE(own); ++k)
		if(!m_profile.has("GENERAL", own[k]) && m_cfg.has("GENERAL", own[k]))
			m_profile.setString("GENERAL", own[k], m_cfg.getString("GENERAL", own[k]));
	m_profile.save();
}

/* where the Theme menu's settings are: the user's, or with nobody logged in WiiFlow's */
Config &CMenu::_themeCfg(void)
{
	return m_user.empty() ? m_cfg : m_profile;
}

void CMenu::_login(const string &name)
{
	m_profiles.setString("PROFILES", "current", name);
	m_profiles.setString("PROFILES", "last", name);
	m_profiles.save();
	if(!m_user.empty())
		m_profile.save(true);
	_openProfile(name);
	gprintf("Logged in: %s\n", name.c_str());
	if(m_switchingUser)
		_newRandomTheme();
	/* switched, and the theme stays: straight back to the menu it was opened from */
	if(m_switchingUser && _cfgTheme() == m_themeLoaded)
	{
		_applyThemeCfg();
		return;
	}
	m_loginLoad = true;
	m_loginProgress = 0.f;
	_setBg(m_mainBg, m_mainBgLQ);
	m_btnMgr.setProgress(m_downloadPBar, 0.f, true);
	m_btnMgr.show(m_downloadPBar);
	const string before = m_themeLoaded;
	_applyThemeCfg();
	if(m_themeLoaded == before)
		return;
	/* everything is new: the bar goes on, and the picture that was there fades into the new wallpaper */
	m_btnMgr.setProgress(m_downloadPBar, m_loginProgress, true);
	m_btnMgr.show(m_downloadPBar, true);
	m_nextBg = NULL;
	_setBg(m_mainBg, m_mainBgLQ);
	m_prevBg = &m_curBg;
	while(m_bgCrossFade > 0 && !m_exit)
		_mainLoopCommon();
}

/* From the login to the games nothing covers the screen: the wallpaper stays, with the progress bar of
   the cache updates on it, first for the user's theme (_applyTheme), then for the games (_showCF) */
void CMenu::_setLoginProgress(float progress)
{
	m_loginProgress = progress;
	if(!m_thrdWorking)// else its thread does
		m_btnMgr.setProgress(m_downloadPBar, progress);
}

void CMenu::_endLoginLoad(void)
{
	if(!m_loginLoad)
		return;
	m_loginLoad = false;
	m_btnMgr.hide(m_downloadPBar);
}

/* the logged in user's name as it's shown */
wstringEx CMenu::_userLabel(void)
{
	return m_user == USERS_GUEST ? _t("users2", L"Guest") : wstringEx(m_user);
}

/* The login screen on top of another menu. Call it with that menu hidden; it shows itself again
   afterwards and goes on where it was: the games list is the same for everyone. Until someone else is
   chosen the user stays logged in. true: another user is */
bool CMenu::_switchUser(void)
{
	const string before = m_user;
	const bool outer = m_switchingUser;// Home on the login screen, and Switch User there
	m_switchingUser = true;
	_users(true);
	_endLoginLoad();
	m_switchingUser = outer;
	SetupInput();
	return m_user != before;
}

/* ------------------------------------------------------------------ the keyboard */

enum { KEY_SHIFT = 1, KEY_DEL };// the others are their character
struct Key
{
	char c;// small letters: Shift makes them large
	u8 row, col, width;// in half keys
};
static const Key keys[] = {
	{ '1', 0, 0, 2 }, { '2', 0, 2, 2 }, { '3', 0, 4, 2 }, { '4', 0, 6, 2 }, { '5', 0, 8, 2 }, { '6', 0, 10, 2 }, { '7', 0, 12, 2 }, { '8', 0, 14, 2 }, { '9', 0, 16, 2 }, { '0', 0, 18, 2 },
	{ 'q', 1, 0, 2 }, { 'w', 1, 2, 2 }, { 'e', 1, 4, 2 }, { 'r', 1, 6, 2 }, { 't', 1, 8, 2 }, { 'y', 1, 10, 2 }, { 'u', 1, 12, 2 }, { 'i', 1, 14, 2 }, { 'o', 1, 16, 2 }, { 'p', 1, 18, 2 },
	{ 'a', 2, 0, 2 }, { 's', 2, 2, 2 }, { 'd', 2, 4, 2 }, { 'f', 2, 6, 2 }, { 'g', 2, 8, 2 }, { 'h', 2, 10, 2 }, { 'j', 2, 12, 2 }, { 'k', 2, 14, 2 }, { 'l', 2, 16, 2 }, { '\'', 2, 18, 2 },
	{ KEY_SHIFT, 3, 0, 3 }, { 'z', 3, 3, 2 }, { 'x', 3, 5, 2 }, { 'c', 3, 7, 2 }, { 'v', 3, 9, 2 }, { 'b', 3, 11, 2 }, { 'n', 3, 13, 2 }, { 'm', 3, 15, 2 }, { KEY_DEL, 3, 17, 3 },
	{ '-', 4, 0, 2 }, { '&', 4, 2, 2 }, { ' ', 4, 4, 12 }, { '.', 4, 16, 2 }, { '!', 4, 18, 2 }
};
#define KEYS		(sizeof(keys) / sizeof(keys[0]))
#define FIRST_KEY	10// q: highlighted when the keyboard opens

static s16 lblKeyTitle;
static s16 lblField;
static s16 lblKeyBead[KEYS];
static s16 btnKey[KEYS];
static s16 btnKeyBack;
static s16 btnKeyClear;
static s16 btnKeyAccept;
static bool shift = false;

static string trimmedName(const string &name)
{
	/* it's a folder's name too: FAT drops dots at the end, macOS hides one at the start */
	size_t b = name.find_first_not_of(" ."), e = name.find_last_not_of(" .");
	return b == string::npos ? string() : name.substr(b, e - b + 1);
}

/* the glass bead under what's selected: there at once, gone in a short fade (as in the source menu) */
static void updateBeads(const s16 *beads, const s16 *btns, u32 count)
{
	m_btnMgr.noClick(true);// only looking
	for(u32 b = 0; b < count; ++b)
	{
		if(m_btnMgr.selected(btns[b]))
			m_btnMgr.show(beads[b], true);
		else
			m_btnMgr.hide(beads[b]);
	}
	m_btnMgr.noClick();
}

/* the keys' letters, the field, and Clear and Accept once there's something in it */
void CMenu::_updateKeyboard(const string &text, u32 maxLength)
{
	for(u32 k = 0; k < KEYS; ++k)
		if(keys[k].c >= 'a' && keys[k].c <= 'z')
			m_btnMgr.setText(btnKey[k], wstringEx(string(1, shift ? keys[k].c - 'a' + 'A' : keys[k].c)));
	m_btnMgr.setText(lblField, wstringEx(text.size() < maxLength ? text + "_" : text));
	if(text.empty())
		m_btnMgr.hide(btnKeyClear);
	else
		m_btnMgr.show(btnKeyClear);
	if(trimmedName(text).empty())
		m_btnMgr.hide(btnKeyAccept);
	else
		m_btnMgr.show(btnKeyAccept);
}

void CMenu::_showKeyboard(const wstringEx &title)
{
	_setBg("KEYBOARD/BG", "CODE/BG");
	m_btnMgr.setText(lblKeyTitle, title);
	m_btnMgr.show(lblKeyTitle);
	m_btnMgr.show(lblField);
	for(u32 k = 0; k < KEYS; ++k)
		m_btnMgr.show(btnKey[k]);
	m_btnMgr.show(btnKeyBack);
	m_btnMgr.deselect();
	m_btnMgr.setSelected(btnKey[FIRST_KEY]);
}

void CMenu::_hideKeyboard(bool instant)
{
	m_btnMgr.hide(lblKeyTitle, instant);
	m_btnMgr.hide(lblField, instant);
	for(u32 k = 0; k < KEYS; ++k)
	{
		m_btnMgr.hide(lblKeyBead[k], instant);
		m_btnMgr.hide(btnKey[k], instant);
	}
	m_btnMgr.hide(btnKeyBack, instant);
	m_btnMgr.hide(btnKeyClear, instant);
	m_btnMgr.hide(btnKeyAccept, instant);
}

/* Changes text; true when it was accepted. B takes the last letter away, and goes back when there's none */
bool CMenu::_keyboard(const wstringEx &title, string &text, u32 maxLength)
{
	bool accepted = false;
	const string user = m_user;
	SetupInput();
	shift = text.empty();
	_showKeyboard(title);
	_updateKeyboard(text, maxLength);
	while(!m_exit)
	{
		updateBeads(lblKeyBead, btnKey, KEYS);
		_mainLoopCommon();
		bool changed = false;
		if(BTN_HOME_PRESSED)// the Home menu on top of this one
		{
			_shortcutClick();
			_hideKeyboard();
			_homeFromMenu();
			if(m_exit || m_homeClose || m_user != user)
				break;
			_showKeyboard(title);
			changed = true;
		}
		else if(BTN_B_PRESSED)
		{
			_shortcutClick();
			if(text.empty())
				break;
			text.erase(text.size() - 1);
			shift = text.empty();
			changed = true;
		}
		else if(BTN_UP_PRESSED)
			m_btnMgr.stepDir(0, -1);
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.stepDir(0, 1);
		else if(BTN_LEFT_PRESSED)
			m_btnMgr.stepDir(-1, 0);
		else if(BTN_RIGHT_PRESSED)
			m_btnMgr.stepDir(1, 0);
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(btnKeyBack))
				break;
			if(m_btnMgr.selected(btnKeyAccept))
			{
				accepted = true;
				break;
			}
			if(m_btnMgr.selected(btnKeyClear))
			{
				text.clear();
				shift = true;
				changed = true;
				m_btnMgr.setSelected(btnKey[FIRST_KEY]);// Clear goes
			}
			for(u32 k = 0; k < KEYS && !changed; ++k)
			{
				if(!m_btnMgr.selected(btnKey[k]))
					continue;
				const char c = keys[k].c;
				changed = true;
				if(c == KEY_SHIFT)
					shift = !shift;
				else if(c == KEY_DEL)
				{
					if(!text.empty())
						text.erase(text.size() - 1);
					shift = text.empty();
				}
				else if(text.size() < maxLength)
				{
					text += shift && c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
					shift = c == ' ';// the next word's first letter
				}
			}
		}
		if(changed)
			_updateKeyboard(text, maxLength);
	}
	_hideKeyboard();
	return accepted;
}

/* ------------------------------------------------------------------ the login screen */

#define TILES	(USERS_MAX + 1)// the users and the Guest, or fewer users and Add Profile

static s16 lblTileBead[TILES];
static s16 btnTile[TILES];// a letter, until there are pictures
static s16 lblTileName[TILES];
static bool glass = false;// the tiles are in the backgrounds, one for each number of them
static struct { int y, w, h, gap, nameY; } tile;

static u32 tileCount(void)
{
	return min((u32)users.size() + 2, (u32)TILES);
}

/* the name on a tile; "" for Add Profile */
static string tileUser(u32 t)
{
	return t < users.size() ? users[t] : t == users.size() ? USERS_GUEST : "";
}

void CMenu::_showUsers(const string &selected)
{
	const u32 count = tileCount();
	const int x0 = (640 - (int)count * tile.w - ((int)count - 1) * tile.gap) / 2;
	_setBg(fmt("USERS/BG_%u", count), "MAIN/BG");
	u32 sel = users.size();// the Guest
	for(u32 t = 0; t < count; ++t)
	{
		const string name = tileUser(t);
		const int mid = x0 + (int)t * (tile.w + tile.gap) + tile.w / 2;
		m_btnMgr.setPosition(lblTileBead[t], mid, tile.y + tile.h / 2);
		m_btnMgr.setPosition(btnTile[t], mid, tile.y + tile.h / 2);
		m_btnMgr.setPosition(lblTileName[t], mid, tile.nameY);
		m_btnMgr.setText(btnTile[t], name.empty() ? wstringEx("+") : wstringEx(upperCase(name.substr(0, 1))));
		m_btnMgr.setText(lblTileName[t], name.empty() ? _t("users1", L"Add Profile") : name == USERS_GUEST ? _t("users2", L"Guest") : wstringEx(name));
		m_btnMgr.show(btnTile[t]);
		m_btnMgr.show(lblTileName[t]);
		if(name == selected)
			sel = t;
	}
	m_btnMgr.deselect();
	m_btnMgr.setSelected(btnTile[sel]);
}

void CMenu::_hideUsers(bool instant)
{
	for(u32 t = 0; t < TILES; ++t)
	{
		m_btnMgr.hide(lblTileBead[t], instant);
		m_btnMgr.hide(btnTile[t], instant);
		m_btnMgr.hide(lblTileName[t], instant);
	}
}

/* asks for a name until it can be used; "" when the user went back */
string CMenu::_addProfile(void)
{
	string text;
	wstringEx title = _t("users3", L"New Profile");
	while(_keyboard(title, text, USER_NAME_MAX))
	{
		const string name = trimmedName(text);
		static const char *reserved[] = { USERS_GUEST, "nands", "Miis", "Real NAND" };// folders beside the users'
		bool taken = false;
		for(u32 r = 0; r < ARRAY_SIZE(reserved); ++r)
			taken |= upperCase(name) == upperCase(reserved[r]);
		for(u32 u = 0; u < users.size() && !taken; ++u)
			taken = upperCase(name) == upperCase(users[u]);
		if(taken)
		{
			title = _t("users4", L"That name is taken");
			continue;
		}
		if(!fsop_MakeFolder((usersDir() + "/" + name).c_str()))
		{
			_error(_t("users5", L"The profile can't be saved on the USB drive."));
			break;
		}
		users.push_back(name);
		string all;
		for(u32 u = 0; u < users.size(); ++u)
			all += (u > 0 ? "|" : "") + users[u];
		m_profiles.setString("PROFILES", "users", all);
		m_profiles.save();
		return name;
	}
	return string();
}

/* Who's there? Left when someone has logged in, or with m_exit; switching: also with B, with the same
   user chosen again, or when the Home menu it was opened from closes */
void CMenu::_users(bool switching)
{
	const string before = m_user;
	string selected = switching ? m_user : m_profiles.getString("PROFILES", "last", USERS_GUEST);
	SetupInput();
	_hideWaitMessage();
	_showUsers(selected);
	while(!m_exit)
	{
		if(glass)
			updateBeads(lblTileBead, btnTile, tileCount());
		_mainLoopCommon();
		if(BTN_HOME_PRESSED)
		{
			_shortcutClick();
			_hideUsers();
			_homeFromMenu();
			if(m_exit || m_homeClose || m_user != before)
				break;
			_showUsers(selected);
		}
		else if(switching && BTN_B_PRESSED)
		{
			_shortcutClick();
			break;
		}
		else if(BTN_LEFT_PRESSED)
			m_btnMgr.stepDir(-1, 0);
		else if(BTN_RIGHT_PRESSED)
			m_btnMgr.stepDir(1, 0);
		else if(BTN_A_PRESSED)
		{
			u32 t = 0;
			while(t < tileCount() && !m_btnMgr.selected(btnTile[t]))
				++t;
			if(t == tileCount())
				continue;
			const string name = tileUser(t);
			_hideUsers();
			if(!name.empty())
			{
				if(!switching || name != m_user)
					_login(name);
				return;
			}
			const string added = _addProfile();
			if(m_exit || m_homeClose || m_user != before)
				break;
			if(!added.empty())
				selected = added;
			_showUsers(selected);
		}
	}
	_hideUsers();
}

/* ------------------------------------------------------------------ the elements */

void CMenu::_initUsersMenu(void)
{
	TexData noTex;
	const SButtonTextureSet none;
	SFont keyFont = _font("KEYBOARD/KEYS", "font", theme.btnFont);
	SFont tileFont = _font("USERS/TILE", "font", theme.titleFont);
	keyFont.lineSpacing = keyFont.fSize;// centred on its line height
	tileFont.lineSpacing = tileFont.fSize;

	/* a tile or a key: on glass only its text, else a button in the theme's style; the bead under it first */
	auto addGlass = [&](const char *domain, const char *beadName, bool onGlass, SFont font, int x, int y, int w, int h, s16 &bead, s16 &btn)
	{
		TexData tex = onGlass ? _img(beadName) : noTex;
		const int bw = tex.data != NULL ? tex.width : w, bh = tex.data != NULL ? tex.height : h;
		const CColor color = m_theme.getColor(domain, "color", theme.btnFontColor);
		bead = m_btnMgr.addLabel(font, L"", x + w / 2 - bw / 2, y + h / 2 - bh / 2, bw, bh, color, 0, tex);
		btn = m_btnMgr.addButton(font, L"", x, y, w, h, color, onGlass ? none : _btnTexSet(domain), theme.clickSound);
		m_btnMgr.setSelTextColor(btn, m_theme.getColor(domain, "color_selected", color));
		m_btnMgr.hide(bead, 0, 0, 1.f, 1.f, true);
		m_btnMgr.hide(btn, 0, 0, 1.f, 1.f, true);
	};

	glass = _img("buttons/users_bead.png").data != NULL;
	tile.w = m_theme.getInt("USERS/TILE", "width", 82);
	tile.h = glass ? m_theme.getInt("USERS/TILE", "height", 108) : 48;
	tile.y = m_theme.getInt("USERS/TILE", "y", 163) + (m_theme.getInt("USERS/TILE", "height", 108) - tile.h) / 2;
	tile.gap = m_theme.getInt("USERS/TILE", "gap", 32);
	tile.nameY = m_theme.getInt("USERS/NAME", "y", 285) + m_theme.getInt("USERS/NAME", "height", 32) / 2;
	for(u32 t = 0; t < TILES; ++t)
	{
		addGlass("USERS/TILE", "buttons/users_bead.png", glass, tileFont, 0, tile.y, tile.w, tile.h, lblTileBead[t], btnTile[t]);
		lblTileName[t] = _addLabel("USERS/NAME", theme.lblFont, L"", 0, 285, 104, 32, theme.lblFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, noTex);
		_setHideAnim(lblTileName[t], "USERS/NAME", 0, 0, 1.f, 1.f);
	}

	lblKeyTitle = _addLabel("KEYBOARD/TITLE", theme.titleFont, L"", 20, 15, 600, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
	lblField = _addLabel("KEYBOARD/FIELD", theme.lblFont, L"", 43, 101, 554, 44, theme.lblFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, noTex);
	const bool glassKeys = _img("buttons/key_bead.png").data != NULL;
	const int kx = m_theme.getInt("KEYBOARD/KEYS", "x", 43), ky = m_theme.getInt("KEYBOARD/KEYS", "y", 154);
	const int kw = m_theme.getInt("KEYBOARD/KEYS", "width", 50), kh = m_theme.getInt("KEYBOARD/KEYS", "height", 42), gap = m_theme.getInt("KEYBOARD/KEYS", "gap", 6);
	for(u32 k = 0; k < KEYS; ++k)
	{
		const Key &key = keys[k];
		const char *bead = key.width == 2 ? "buttons/key_bead.png" : key.width == 3 ? "buttons/key_wide_bead.png" : "buttons/key_space_bead.png";
		addGlass("KEYBOARD/KEYS", bead, glassKeys, keyFont, kx + key.col * (kw + gap) / 2, ky + key.row * (kh + gap), key.width * (kw + gap) / 2 - gap, kh, lblKeyBead[k], btnKey[k]);
	}
	btnKeyBack = _addButton("KEYBOARD/BACK_BTN", theme.btnFont, L"", 30, 410, 180, 48, theme.btnFontColor);
	btnKeyClear = _addButton("KEYBOARD/CLEAR_BTN", theme.btnFont, L"", 230, 410, 180, 48, theme.btnFontColor);
	btnKeyAccept = _addButton("KEYBOARD/ACCEPT_BTN", theme.btnFont, L"", 430, 410, 180, 48, theme.btnFontColor);
	_setHideAnim(lblKeyTitle, "KEYBOARD/TITLE", 0, 0, -2.f, 0.f);
	_setHideAnim(lblField, "KEYBOARD/FIELD", 0, 0, 1.f, 1.f);
	_setHideAnim(btnKeyBack, "KEYBOARD/BACK_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(btnKeyClear, "KEYBOARD/CLEAR_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(btnKeyAccept, "KEYBOARD/ACCEPT_BTN", 0, 0, 1.f, -1.f);
	_textUsers();
}

void CMenu::_textUsers(void)
{
	for(u32 k = 0; k < KEYS; ++k)
	{
		const char c = keys[k].c;
		m_btnMgr.setText(btnKey[k], c == KEY_SHIFT ? _t("key1", L"Shift") : c == KEY_DEL ? _t("key2", L"Delete") : c == ' ' ? _t("key3", L"Space") : wstringEx(string(1, c)));
	}
	m_btnMgr.setText(btnKeyBack, _t("cfg10", L"Back"));
	m_btnMgr.setText(btnKeyClear, _t("key4", L"Clear"));
	m_btnMgr.setText(btnKeyAccept, _t("key5", L"Accept"));
}
