/* The users' icons ("profile icons"): loading them, choosing one, and the Profile page in the Home menu.

   On the USB drive, in ICONS_DIR (made by wii_tools/profile_icons):
     sets.txt      a line for each set: <pack>|<title>|<number of icons>
     <pack>.wfi    "WFI2", the number of icons, a PackIcon for each, then their PNGs
     guest.png     the Guest's, who has no other; it's in no pack, nor is Add Profile's (imgs/add_profile.png)
   A user's icon is [PROFILE] icon=<pack>/<name> in their settings.ini. Without it, or without the drive's
   icons, there's the first letter of their name. */
#include "menu.hpp"

#define ICONS_DIR	"WIIFLOW ICONS"
#define ICON_COLS	7
#define ICON_ROWS	3
#define ICONS_SHOWN	(ICON_COLS * ICON_ROWS)
#define PAGE_ICON_W	36
#define PAGE_ICON_H	44

struct PackIcon
{
	char name[40];
	u32 offset;
	u32 size;
	u16 scale;// in 1024ths: with it what's in the picture is no larger than the Guest's block
	s8 dx, dy;// from the picture's middle to the middle of what's in it, in half pixels
} ATTRIBUTE_PACKED;

struct IconSet
{
	string pack;
	wstringEx title;
};

static vector<IconSet> sets;
static vector<PackIcon> pack;// the open set's
static u32 curSet = 0;
static u32 curPage = 0;

static string iconsPath(const string &file)
{
	return sfmt("%s:/" ICONS_DIR "/%s", DeviceName[USB1], file.c_str());
}

static bool readPack(FILE *file, vector<PackIcon> &icons)
{
	u32 head[2];
	icons.clear();
	if(fread(head, sizeof(head), 1, file) != 1 || head[0] != 0x57464932 || head[1] == 0 || head[1] > 4096)// "WFI2"
		return false;
	icons.resize(head[1]);
	if(fread(&icons[0], sizeof(PackIcon), icons.size(), file) == icons.size())
		return true;
	icons.clear();
	return false;
}

/* ------------------------------------------------------------------ the pictures */

/* a pixel of an RGBA8 texture: tiles of 4x4, each 16 alpha-red pairs, then 16 green-blue pairs */
static inline u8 *texel(const TexData &tex, u32 x, u32 y)
{
	return tex.data + ((y / 4) * (tex.width / 4) + x / 4) * 64 + ((y & 3) * 4 + (x & 3)) * 2;
}

static bool newTex(TexData &tex, u32 w, u32 h)
{
	tex = TexData();
	tex.width = w;
	tex.height = h;
	tex.format = GX_TF_RGBA8;
	tex.dataSize = GX_GetTexBufferSize(w, h, GX_TF_RGBA8, GX_FALSE, 0);
	tex.data = (u8*)MEM2_alloc(tex.dataSize);
	return tex.data != NULL;
}

/* w x h, each pixel the average of what it covers in src. dx, dy and scale as in PackIcon: that point
   comes in the middle, and round it there's more or less of src */
static bool scaledIcon(TexData &dst, const TexData &src, int w, int h, int dx, int dy, int scale)
{
	if(!newTex(dst, w, h))
		return false;
	/* what's shown of src, in 16ths of a pixel; it can go past its edges, where there's nothing */
	const int srcW = src.width * 16, srcH = src.height * 16;
	const int spanX = srcW * 1024 / scale, spanY = srcH * 1024 / scale;
	const int left = (srcW - spanX) / 2 + dx * 8, top = (srcH - spanY) / 2 + dy * 8;
	for(int y = 0; y < h; ++y)
	{
		const int y0 = top + y * spanY / h, y1 = top + (y + 1) * spanY / h;
		for(int x = 0; x < w; ++x)
		{
			const int x0 = left + x * spanX / w, x1 = left + (x + 1) * spanX / w;
			const u32 sum = (x1 - x0) * (y1 - y0);
			u32 a = 0, r = 0, g = 0, b = 0;
			for(int sy = max(y0, 0) / 16; sy * 16 < min(y1, srcH); ++sy)
			{
				const u32 ky = min(y1, sy * 16 + 16) - max(y0, sy * 16);
				for(int sx = max(x0, 0) / 16; sx * 16 < min(x1, srcW); ++sx)
				{
					const u32 k = ky * (min(x1, sx * 16 + 16) - max(x0, sx * 16));
					const u8 *p = texel(src, sx, sy);
					const u32 ka = k * p[0];
					a += ka;
					r += ka * p[1];
					g += ka * p[32];
					b += ka * p[33];
				}
			}
			u8 *p = texel(dst, x, y);
			p[0] = sum > 0 ? a / sum : 0;
			p[1] = a > 0 ? r / a : 0;
			p[32] = a > 0 ? g / a : 0;
			p[33] = a > 0 ? b / a : 0;
		}
	}
	DCFlushRange(dst.data, dst.dataSize);
	return true;
}

void CMenu::_freeIcon(ProfileIcon &icon)
{
	TexHandle.Cleanup(icon.tex);
	icon.tex = TexData();
	icon.id.clear();
}

/* An icon at w x h (multiples of 4), always the same way for the same ProfileIcon. false: there's none */
bool CMenu::_loadIcon(ProfileIcon &icon, const string &id, u32 w, u32 h, IconFit fit)
{
	if(!id.empty() && icon.id == id && icon.tex.data != NULL)
		return true;
	_freeIcon(icon);
	const size_t slash = id.find('/');
	TexData src;
	int dx = 0, dy = 0, scale = 1024;
	if(id == ICON_ADD)
		TexHandle.fromImageFile(src, _themePath("add_profile.png").c_str(), GX_TF_RGBA8);
	else if(id == ICON_GUEST)
		TexHandle.fromImageFile(src, iconsPath("guest.png").c_str(), GX_TF_RGBA8);
	else if(slash != string::npos)
	{
		FILE *file = fopen(iconsPath(id.substr(0, slash) + ".wfi").c_str(), "rb");
		if(file == NULL)
			return false;
		vector<PackIcon> other;
		const bool open = curSet < sets.size() && !pack.empty() && sets[curSet].pack == id.substr(0, slash);
		if(!open)
			readPack(file, other);
		const vector<PackIcon> &icons = open ? pack : other;
		const string name = id.substr(slash + 1);
		for(u32 i = 0; i < icons.size(); ++i)
		{
			if(strncmp(icons[i].name, name.c_str(), sizeof(icons[i].name)) != 0)
				continue;
			u8 *png = icons[i].size > 8 && icons[i].size < 0x40000 ? (u8*)MEM2_alloc(icons[i].size) : NULL;
			if(png != NULL && fseek(file, icons[i].offset, SEEK_SET) == 0 && fread(png, icons[i].size, 1, file) == 1 && *(u32*)png == 0x89504E47)
				TexHandle.fromPNG(src, png, GX_TF_RGBA8);
			if(png != NULL)
				MEM2_free(png);
			if(fit != ICON_WHOLE)
			{
				dx = icons[i].dx;
				dy = icons[i].dy;
			}
			if(fit == ICON_FITTED && icons[i].scale >= 256 && icons[i].scale < 1024)
				scale = icons[i].scale;
			break;
		}
		fclose(file);
	}
	if(src.data == NULL || src.format != GX_TF_RGBA8)
	{
		TexHandle.Cleanup(src);
		return false;
	}
	const bool ok = scaledIcon(icon.tex, src, w, h, dx, dy, scale);
	TexHandle.Cleanup(src);
	if(!ok)
	{
		icon.tex = TexData();
		return false;
	}
	icon.id = id;
	return true;
}

/* an icon on its label, its middle at x, y */
void CMenu::_showIcon(s16 label, ProfileIcon &icon, int x, int y)
{
	m_btnMgr.setTexture(label, icon.tex, x - (int)icon.tex.width / 2, y - (int)icon.tex.height / 2, icon.tex.width, icon.tex.height);
	m_btnMgr.show(label);
}

s16 CMenu::_addIconLabel(void)
{
	const s16 id = m_btnMgr.addLabel(theme.lblFont, L"", 0, 0, 4, 4, theme.lblFontColor, 0, TexData());
	m_btnMgr.hide(id, 0, 0, 1.f, 1.f, true);
	return id;
}

string CMenu::_userIcon(const string &user)
{
	if(user == USERS_GUEST)
		return ICON_GUEST;
	if(user == m_user)
		return m_profile.has("PROFILE", "icon") ? m_profile.getString("PROFILE", "icon") : string();
	Config settings;
	settings.load(sfmt("%s:/" USB_PROFILES_DIR "/%s/settings.ini", DeviceName[USB1], user.c_str()).c_str());
	return settings.has("PROFILE", "icon") ? settings.getString("PROFILE", "icon") : string();
}

void CMenu::_setUserIcon(const string &user, const string &icon)
{
	Config other;
	const bool own = user == m_user;
	if(!own)
		other.load(sfmt("%s:/" USB_PROFILES_DIR "/%s/settings.ini", DeviceName[USB1], user.c_str()).c_str());
	Config &settings = own ? m_profile : other;
	settings.setString("PROFILE", "icon", icon);
	settings.save();
}

/* ------------------------------------------------------------------ choosing one */

static ProfileIcon shown[ICONS_SHOWN];
static u32 loadNext = 0;// one icon a frame, so the menu goes on meanwhile
static bool iconGlass = false;
static struct { int x, y, w, h, gapX, gapY, iconW, iconH; } cell;
static s16 lblIconTitle;
static s16 lblSet;
static s16 btnSetM;
static s16 btnSetP;
static s16 lblIconPage;
static s16 btnIconPageM;
static s16 btnIconPageP;
static s16 btnIconBack;
static s16 lblIconBead[ICONS_SHOWN];
static s16 btnIcon[ICONS_SHOWN];
static s16 lblIcon[ICONS_SHOWN];

static bool openSet(u32 s)
{
	pack.clear();
	curSet = s;
	FILE *file = fopen(iconsPath(sets[s].pack + ".wfi").c_str(), "rb");
	if(file == NULL)
		return false;
	const bool ok = readPack(file, pack);
	fclose(file);
	return ok;
}

static bool loadSets(void)
{
	if(!sets.empty())
		return true;
	u32 size = 0;
	char *text = (char*)fsop_ReadFile(iconsPath("sets.txt").c_str(), &size);
	if(text == NULL)
		return false;
	const vector<string> lines = stringToVector(string(text, size), '\n');
	free(text);
	for(u32 l = 0; l < lines.size(); ++l)
	{
		const vector<string> parts = stringToVector(lines[l], '|');
		if(parts.size() < 2 || parts[0].empty())
			continue;
		IconSet set;
		set.pack = parts[0];
		set.title.fromUTF8(parts[1].c_str());
		sets.push_back(set);
	}
	return !sets.empty();
}

static u32 pageCount(void)
{
	return max((u32)1, ((u32)pack.size() + ICONS_SHOWN - 1) / ICONS_SHOWN);
}

static u32 onPage(void)
{
	return min((u32)ICONS_SHOWN, (u32)pack.size() - min((u32)pack.size(), curPage * ICONS_SHOWN));
}

/* which icon is selected; -1: none, something else is */
static int selectedIcon(void)
{
	int sel = -1;
	m_btnMgr.noClick(true);// only looking
	for(u32 i = 0; i < ICONS_SHOWN && sel < 0; ++i)
		if(m_btnMgr.selected(btnIcon[i]))
			sel = i;
	m_btnMgr.noClick();
	return sel;
}

/* the page's icons go at once: their memory is for the next ones */
void CMenu::_dropPageIcons(void)
{
	TexData none;
	for(u32 i = 0; i < ICONS_SHOWN; ++i)
	{
		m_btnMgr.hide(lblIcon[i], true);
		m_btnMgr.setTexture(lblIcon[i], none);
		_freeIcon(shown[i]);
	}
}

/* select: the icon to select on it, -1 for none */
void CMenu::_showIconPage(int select)
{
	_dropPageIcons();
	loadNext = 0;
	const u32 count = onPage();
	for(u32 i = 0; i < ICONS_SHOWN; ++i)
	{
		if(i < count)
			m_btnMgr.show(btnIcon[i]);
		else
			m_btnMgr.hide(btnIcon[i], true);
	}
	m_btnMgr.setText(lblSet, sets[curSet].title);
	m_btnMgr.setText(lblIconPage, wfmt(L"%i / %i", curPage + 1, pageCount()));
	if(select >= 0 && count > 0)
	{
		m_btnMgr.deselect();
		m_btnMgr.setSelected(btnIcon[min((u32)select, count - 1)]);
	}
}

void CMenu::_showIconPicker(int select)
{
	_setBg("ICONS/BG", "CONFIG/BG");
	m_btnMgr.show(lblIconTitle);
	m_btnMgr.show(lblSet);
	m_btnMgr.show(btnSetM);
	m_btnMgr.show(btnSetP);
	m_btnMgr.show(lblIconPage);
	m_btnMgr.show(btnIconPageM);
	m_btnMgr.show(btnIconPageP);
	m_btnMgr.show(btnIconBack);
	_showIconPage(select);
}

void CMenu::_hideIconPicker(bool instant)
{
	_dropPageIcons();
	m_btnMgr.hide(lblIconTitle, instant);
	m_btnMgr.hide(lblSet, instant);
	m_btnMgr.hide(btnSetM, instant);
	m_btnMgr.hide(btnSetP, instant);
	m_btnMgr.hide(lblIconPage, instant);
	m_btnMgr.hide(btnIconPageM, instant);
	m_btnMgr.hide(btnIconPageP, instant);
	m_btnMgr.hide(btnIconBack, instant);
	for(u32 i = 0; i < ICONS_SHOWN; ++i)
	{
		m_btnMgr.hide(lblIconBead[i], instant);
		m_btnMgr.hide(btnIcon[i], instant);
	}
}

/* Changes icon; true when one was chosen, or there are none to choose from. - and + go through the sets */
bool CMenu::_pickIcon(string &icon)
{
	if(!loadSets())
		return true;
	/* start where the current one is */
	const string user = m_user;
	const size_t slash = icon.find('/');
	u32 set = 0;
	int select = 0;
	if(slash != string::npos)
		while(set < sets.size() && sets[set].pack != icon.substr(0, slash))
			++set;
	openSet(set < sets.size() ? set : 0);
	curPage = 0;
	if(slash != string::npos)
		for(u32 i = 0; i < pack.size(); ++i)
			if(icon.compare(slash + 1, string::npos, pack[i].name) == 0)
			{
				curPage = i / ICONS_SHOWN;
				select = i % ICONS_SHOWN;
			}
	bool chosen = false;
	SetupInput();
	_showIconPicker(select);
	while(!m_exit && !chosen)
	{
		const int sel = selectedIcon();
		if(iconGlass)
			_updateBeads(lblIconBead, btnIcon, ICONS_SHOWN);
		_mainLoopCommon();
		if(loadNext < onPage())
		{
			const u32 i = loadNext++;
			if(_loadIcon(shown[i], sets[curSet].pack + "/" + pack[curPage * ICONS_SHOWN + i].name, cell.iconW, cell.iconH))
				_showIcon(lblIcon[i], shown[i], cell.x + (i % ICON_COLS) * (cell.w + cell.gapX) + cell.w / 2, cell.y + (i / ICON_COLS) * (cell.h + cell.gapY) + cell.h / 2);
		}
		int toSet = 0, toPage = 0;
		int next = -1;// selected after that
		if(BTN_HOME_PRESSED)
		{
			_shortcutClick();
			_hideIconPicker();
			const u32 inSet = curSet, onThisPage = curPage;
			_homeFromMenu();
			if(m_exit || m_homeClose || m_user != user)
				break;
			openSet(inSet);// the Profile page in there may have opened another
			curPage = onThisPage;
			_showIconPicker(max(sel, 0));
		}
		else if(BTN_B_PRESSED)
		{
			_shortcutClick();
			break;
		}
		else if(BTN_MINUS_PRESSED || BTN_PLUS_PRESSED)
		{
			toSet = BTN_PLUS_PRESSED ? 1 : -1;
			next = 0;
			_shortcutClick();
		}
		else if(BTN_UP_PRESSED)
			m_btnMgr.stepDir(0, -1);
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.stepDir(0, 1);
		else if(BTN_LEFT_PRESSED)
		{
			if(m_btnMgr.stepDir(-1, 0) == 0 && sel >= 0)// from the edge to the next page
			{
				toPage = -1;
				next = sel - sel % ICON_COLS + ICON_COLS - 1;
			}
		}
		else if(BTN_RIGHT_PRESSED)
		{
			if(m_btnMgr.stepDir(1, 0) == 0 && sel >= 0)
			{
				toPage = 1;
				next = sel - sel % ICON_COLS;
			}
		}
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(btnIconBack))
				break;
			if(m_btnMgr.selected(btnSetM))
				toSet = -1;
			else if(m_btnMgr.selected(btnSetP))
				toSet = 1;
			else if(m_btnMgr.selected(btnIconPageM))
				toPage = -1;
			else if(m_btnMgr.selected(btnIconPageP))
				toPage = 1;
			else
				for(u32 i = 0; i < onPage() && !chosen; ++i)
					if(m_btnMgr.selected(btnIcon[i]))
					{
						icon = sets[curSet].pack + "/" + pack[curPage * ICONS_SHOWN + i].name;
						chosen = true;
					}
		}
		if(toSet != 0)
		{
			openSet((curSet + sets.size() + toSet) % sets.size());
			curPage = 0;
			_showIconPage(next);
		}
		else if(toPage != 0)
		{
			curPage = (curPage + pageCount() + toPage) % pageCount();
			_showIconPage(next);
		}
	}
	_hideIconPicker();
	pack.clear();
	return chosen;
}

/* ------------------------------------------------------------------ the Profile page (_profilePage) */

static ProfileIcon pageIcon;
static s16 lblProfileTitle;
static s16 lblProfileIcon;// the row's text
static s16 lblProfilePic;
static s16 btnProfileIcon;
static s16 btnProfileBack;
static s16 lblProfileName;
static s16 btnProfileName;
static s16 lblProfileDelete;
static s16 btnProfileDelete;

void CMenu::_showProfilePage(const string &name)
{
	_setBg("CONFIG/BG");
	m_btnMgr.setText(lblProfileTitle, wstringEx(name));
	m_btnMgr.show(lblProfileTitle);
	m_btnMgr.show(lblProfileIcon);
	m_btnMgr.show(btnProfileIcon);
	m_btnMgr.show(btnProfileBack);
	m_btnMgr.show(lblProfileName);
	m_btnMgr.show(btnProfileName);
	m_btnMgr.show(lblProfileDelete);
	m_btnMgr.show(btnProfileDelete);
	if(_loadIcon(pageIcon, _userIcon(name), PAGE_ICON_W, PAGE_ICON_H))
		_showIcon(lblProfilePic, pageIcon, m_theme.getInt("CONFIG/LINE2_BTN", "x", 420) - 40, m_theme.getInt("CONFIG/LINE2_BTN", "y", 190) + 24);
	else
		m_btnMgr.hide(lblProfilePic, true);// its picture is gone
	m_btnMgr.deselect();
	m_btnMgr.setSelected(btnProfileName);
}

void CMenu::_hideProfilePage(bool instant)
{
	m_btnMgr.hide(lblProfileTitle, instant);
	m_btnMgr.hide(lblProfileIcon, instant);
	m_btnMgr.hide(lblProfilePic, instant);
	m_btnMgr.hide(btnProfileIcon, instant);
	m_btnMgr.hide(btnProfileBack, instant);
	m_btnMgr.hide(lblProfileName, instant);
	m_btnMgr.hide(btnProfileName, instant);
	m_btnMgr.hide(lblProfileDelete, instant);
	m_btnMgr.hide(btnProfileDelete, instant);
}

/* what was clicked */
int CMenu::_profileChoice(void)
{
	return m_btnMgr.selected(btnProfileBack) ? PROFILE_BACK : m_btnMgr.selected(btnProfileName) ? PROFILE_RENAME
		: m_btnMgr.selected(btnProfileIcon) ? PROFILE_ICON : m_btnMgr.selected(btnProfileDelete) ? PROFILE_DELETE : PROFILE_NONE;
}

/* ------------------------------------------------------------------ the elements */

void CMenu::_initIconMenus(void)
{
	/* the last theme's elements are gone */
	for(u32 i = 0; i < ICONS_SHOWN; ++i)
		_freeIcon(shown[i]);
	_freeIcon(pageIcon);

	const u16 centre = FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE;
	lblIconTitle = _addLabel("ICONS/TITLE", theme.titleFont, L"", 20, 15, 600, 60, theme.titleFontColor, centre);
	lblSet = _addLabel("ICONS/SET", theme.btnFont, L"", 94, 96, 452, 40, theme.btnFontColor, centre, theme.btnTexC);
	btnSetM = _addPicButton("ICONS/SET_MINUS", theme.btnTexMinus, theme.btnTexMinusS, 54, 96, 40, 40);
	btnSetP = _addPicButton("ICONS/SET_PLUS", theme.btnTexPlus, theme.btnTexPlusS, 546, 96, 40, 40);
	_setSpinner(btnSetM, lblSet, btnSetP, "ICONS/SET");
	iconGlass = _img("buttons/icons_bead.png").data != NULL;
	cell.x = m_theme.getInt("ICONS/TILE", "x", 54);
	cell.y = m_theme.getInt("ICONS/TILE", "y", 142);
	cell.w = m_theme.getInt("ICONS/TILE", "width", 64);
	cell.h = m_theme.getInt("ICONS/TILE", "height", 76);
	cell.gapX = m_theme.getInt("ICONS/TILE", "gap_x", 14);
	cell.gapY = m_theme.getInt("ICONS/TILE", "gap_y", 7);
	cell.iconW = m_theme.getInt("ICONS/TILE", "icon_width", 48) & ~3;
	cell.iconH = m_theme.getInt("ICONS/TILE", "icon_height", 60) & ~3;
	for(int i = 0; i < ICONS_SHOWN; ++i)
	{
		_addGlass("ICONS/TILE", "buttons/icons_bead.png", iconGlass, theme.btnFont, cell.x + (i % ICON_COLS) * (cell.w + cell.gapX), cell.y + (i / ICON_COLS) * (cell.h + cell.gapY), cell.w, cell.h, lblIconBead[i], btnIcon[i]);
		lblIcon[i] = _addIconLabel();
	}
	btnIconBack = _addButton("ICONS/BACK_BTN", theme.btnFont, L"", 30, 410, 180, 48, theme.btnFontColor);
	lblIconPage = _addLabel("ICONS/PAGE_BTN", theme.btnFont, L"", 466, 410, 88, 48, theme.btnFontColor, centre, theme.btnTexC);
	btnIconPageM = _addPicButton("ICONS/PAGE_MINUS", theme.btnTexMinus, theme.btnTexMinusS, 410, 410, 56, 48);
	btnIconPageP = _addPicButton("ICONS/PAGE_PLUS", theme.btnTexPlus, theme.btnTexPlusS, 554, 410, 56, 48);
	_setSpinner(btnIconPageM, lblIconPage, btnIconPageP, "ICONS/PAGE_BTN");
	_setHideAnim(lblIconTitle, "ICONS/TITLE", 0, 0, -2.f, 0.f);
	_setHideAnim(lblSet, "ICONS/SET", 0, 0, 1.f, 1.f);
	_setHideAnim(btnSetM, "ICONS/SET_MINUS", 0, 0, 1.f, 1.f);
	_setHideAnim(btnSetP, "ICONS/SET_PLUS", 0, 0, 1.f, 1.f);
	_setHideAnim(btnIconBack, "ICONS/BACK_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(lblIconPage, "ICONS/PAGE_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(btnIconPageM, "ICONS/PAGE_MINUS", 0, 0, 1.f, -1.f);
	_setHideAnim(btnIconPageP, "ICONS/PAGE_PLUS", 0, 0, 1.f, -1.f);

	lblProfileTitle = _addLabel("CONFIG/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, centre);
	lblProfileName = _addLabel("CONFIG/LINE1", theme.lblFont, L"", 20, 125, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	btnProfileName = _addButton("CONFIG/LINE1_BTN", theme.btnFont, L"", 420, 130, 200, 48, theme.btnFontColor);
	lblProfileIcon = _addLabel("CONFIG/LINE2", theme.lblFont, L"", 20, 185, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	btnProfileIcon = _addButton("CONFIG/LINE2_BTN", theme.btnFont, L"", 420, 190, 200, 48, theme.btnFontColor);
	lblProfileDelete = _addLabel("CONFIG/LINE3", theme.lblFont, L"", 20, 245, 385, 56, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	btnProfileDelete = _addButton("CONFIG/LINE3_BTN", theme.btnFont, L"", 420, 250, 200, 48, theme.btnFontColor);
	btnProfileBack = _addButton("CONFIG/BACK_BTN", theme.btnFont, L"", 420, 400, 200, 48, theme.btnFontColor);
	lblProfilePic = _addIconLabel();
	_setHideAnim(lblProfileTitle, "CONFIG/TITLE", 0, 0, -2.f, 0.f);
	_setHideAnim(lblProfileName, "CONFIG/LINE1", 50, 0, -2.f, 0.f);
	_setHideAnim(btnProfileName, "CONFIG/LINE1_BTN", -50, 0, 1.f, 0.f);
	_setHideAnim(lblProfileIcon, "CONFIG/LINE2", 50, 0, -2.f, 0.f);
	_setHideAnim(btnProfileIcon, "CONFIG/LINE2_BTN", -50, 0, 1.f, 0.f);
	_setHideAnim(lblProfileDelete, "CONFIG/LINE3", 50, 0, -2.f, 0.f);
	_setHideAnim(btnProfileDelete, "CONFIG/LINE3_BTN", -50, 0, 1.f, 0.f);
	_setHideAnim(btnProfileBack, "CONFIG/BACK_BTN", 0, 0, 1.f, -1.f);
	_hideProfilePage(true);
	_textIconMenus();
}

void CMenu::_textIconMenus(void)
{
	m_btnMgr.setText(lblIconTitle, _t("users6", L"Choose an Icon"));
	m_btnMgr.setText(btnIconBack, _t("cfg10", L"Back"));
	m_btnMgr.setText(lblProfileIcon, _t("users7", L"Profile icon"));
	m_btnMgr.setText(btnProfileIcon, _t("users8", L"Change"));
	m_btnMgr.setText(lblProfileName, _t("users10", L"Name"));
	m_btnMgr.setText(btnProfileName, _t("users9", L"Rename"));
	m_btnMgr.setText(lblProfileDelete, _t("users12", L"Delete profile"));
	m_btnMgr.setText(btnProfileDelete, _t("users11", L"Delete"));
	m_btnMgr.setText(btnProfileBack, _t("cfg10", L"Back"));
}
