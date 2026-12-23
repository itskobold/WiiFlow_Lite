
#include <algorithm>
#include <map>
#include <set>
#include "menu.hpp"
#include "loader/wdvd.h"

// Source menu
s16 m_sourceLblPage;
s16 m_sourceBtnPageM;
s16 m_sourceBtnPageP;
s16 m_sourceBtnDisc;// Read Disc: boots the disc in the drive, like the disc icon in the games menus
s16 m_sourceBtnConfig;// opens the WiiFlow settings
s16 m_sourceBtnSetup;// "Series" / "Consoles" in the title bar: switches between Select Console and Select Series
s16 m_sourceLblTitle;
s16 m_sourceBtnSource[12];
s16 m_sourceLblUser[4];

/* Select Series: the source menu's second page, a scrolling column of tiles with a scroll bar */
#define SERIES_TILES 3
s16 m_sourceBtnSeries[SERIES_TILES];// the tile
s16 m_sourceLblSeriesName[SERIES_TILES];// on it: the series name, bold
s16 m_sourceLblSeriesGames[SERIES_TILES];// and under that its number of games
s16 m_sourceLblSeriesLogo[SERIES_TILES];// on its left: the series' logo
s16 m_sourceLblSeriesTrack;// the scroll bar's track
s16 m_sourceLblSeriesThumb;// and its thumb, which the pointer drags
TexData m_seriesThumb;
TexData m_seriesThumbS;// held or pointed at
static bool seriesMenu = false;// showing Select Series, not Select Console
static u32 seriesTop = 0;// m_seriesList index of the top tile
static int trackX, trackY, trackW, trackH;// the scroll bar
static int thumbY, thumbH;// the thumb where it was last put
static int thumbGrab = -1;// dragging the thumb: where it was grabbed, from its top; -1 when not
static bool thumbHot = false;// showing the thumb's selected texture

/* Themes with buttons/source_bead.png and series_bead.png have the tiles of both menus in the
   backgrounds, as drops of glass. The buttons are only the logos then, and under the selected one's
   lies a bead of glass: there at once, gone from the one before in a short fade. As far as the bead
   shows, its logo has its own colours instead of the theme's (logos/colour/source and series: the
   same shapes), like the covers in and out of focus. */
static bool glassTiles = false;
s16 m_sourceLblBead[12];
s16 m_sourceLblSeriesBead[SERIES_TILES];
static u32 beadTop = 0;// seriesTop when the beads were last put

/* Series logos: the theme's logos/series/<name>.png, <name> the series name folded to lower case
   ASCII with every run of anything but a-z and 0-9 made one "_" (favorites.png for Favorites):
   LOGO_H tall, at most LOGO_W wide, a multiple of 4, transparent. Themes without glass tiles can have
   them in <data dir>/series_logos instead, on the tile's flat inside colour. Loaded as tiles show
   them, kept until the source menu closes. */
#define LOGO_X		32// from the tile's left
#define LOGO_W		180
#define LOGO_H		60
#define LOGO_TEXT_X	(LOGO_X + LOGO_W + 16)// the name and count are centred right of the logos
struct SeriesLogo
{
	TexData theme;// no data when it has none
	TexData own;// in its own colours
};
static std::map<string, SeriesLogo> seriesLogos;// by series
#define LOGOS_KEPT	24
static int logoX, logoY[SERIES_TILES];// where the logos go

/* a series' name in file and section names: its letters and digits, "_" between words */
string CMenu::_seriesKey(const string &series)
{
	string folded = TitleDB::foldKey(series), name;
	for(size_t c = 0; c < folded.size(); ++c)
	{
		char ch = folded[c];
		if((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
			name += ch;
		else if(!name.empty() && name[name.size() - 1] != '_')
			name += '_';
	}
	while(!name.empty() && name[name.size() - 1] == '_')
		name.erase(name.size() - 1);
	return name;
}

static void loadLogo(TexData &tex, const string &path)
{
	if(fsop_FileExist(path.c_str()) && TexHandle.fromImageFile(tex, path.c_str()) != TE_OK)
	{
		TexHandle.Cleanup(tex);
		tex = TexData();
	}
}

static SeriesLogo &seriesLogo(const string &series, const string &path, const string &ownPath)
{
	std::map<string, SeriesLogo>::iterator l = seriesLogos.find(series);
	if(l != seriesLogos.end())
		return l->second;
	SeriesLogo &logo = seriesLogos[series];
	loadLogo(logo.theme, path);
	if(glassTiles && logo.theme.data != NULL)
		loadLogo(logo.own, ownPath);
	return logo;
}

static void freeSeriesLogos(void)
{
	const TexData none;// nothing left pointing at them
	for(int t = 0; t < SERIES_TILES; ++t)
	{
		TexData bg;
		m_btnMgr.setTexture(m_sourceLblSeriesLogo[t], bg);
		m_btnMgr.setMixTexture(m_sourceLblSeriesLogo[t], none);
	}
	for(std::map<string, SeriesLogo>::iterator l = seriesLogos.begin(); l != seriesLogos.end(); ++l)
	{
		TexHandle.Cleanup(l->second.theme);
		TexHandle.Cleanup(l->second.own);
	}
	seriesLogos.clear();
}


string source;
bool exitSource = false;
static u8 i, j;
int curPage;
int numPages;
vector<u8> nonHiddenSources;
vector<string> magicNums;

char btn_selected[16];
char current_btn[16];
bool sm_tier = false;
int channels_type;

static inline int loopNum(int i, int s)
{
	return (i + s) % s;
}

/* build the list of visible source menu buttons and the page to show: the one with the button
   highlighted last, else the one with the source chosen last */
void CMenu::_buildSourceBtnList(void)
{
	nonHiddenSources.clear();
	for(int b = 0; b <= m_max_source_btn && b < 255; b++)
	{
		if(!m_source.getBool(sfmt("BUTTON_%i", b), "hidden", false))
			nonHiddenSources.push_back(b);
	}

	u8 num = stoi(sm_numbers[sm_numbers.size() - 1]);
	string sel = m_cfg.getString("GENERAL", "source_menu_sel", "");
	if(sel.compare(0, 4, "btn:") == 0)
		num = atoi(sel.c_str() + 4);
	curPage = 1;
	for(u32 b = 0; b < nonHiddenSources.size(); b++)
	{
		if(nonHiddenSources[b] == num)
		{
			curPage = b / 12 + 1;
			break;
		}
	}
	numPages = nonHiddenSources.empty() ? 1 : ((nonHiddenSources.size() - 1) / 12) + 1;
}

/* return back to previous tier or home base tier */
bool CMenu::_srcTierBack(bool home)
{
	if(!sm_tier)
		return false;
	string fn;
	if(home)
	{
		fn = tiers[0];
		tiers.erase(tiers.begin() + 1, tiers.end());
		sm_numbers.erase(sm_numbers.begin() + 1, sm_numbers.end());
	}
	else
	{
		fn = tiers[tiers.size() - 2];
		tiers.pop_back();
		sm_numbers.pop_back();
	}
	
	if(fn == SOURCE_FILENAME)
		sm_tier = false;
	else
		sm_tier = true;
	_srcTierLoad(fn);
	return true;
}

void CMenu::_srcTierLoad(string fn)
{
	m_source.unload();
	m_source.load(fmt("%s/%s", m_sourceDir.c_str(), fn.c_str()));

	
	/* get max source button # */
	m_max_source_btn = 0;
	const char *srcDomain = m_source.firstDomain().c_str();
	while(1)
	{
		if(strlen(srcDomain) < 2)
			break;
		if(strrchr(srcDomain, '_') != NULL)
		{
			int srcBtnNumber = atoi(strrchr(srcDomain, '_') + 1);
			if(srcBtnNumber > m_max_source_btn)
				m_max_source_btn = srcBtnNumber;
		}
		srcDomain = m_source.nextDomain().c_str();
	}
	
	_buildSourceBtnList();
}

void CMenu::_restoreSrcTiers()
{
	m_cfg.setString(SOURCEFLOW_DOMAIN, "numbers", sm_numbers_backup);// restore if no source chosen
	m_cfg.setString(SOURCEFLOW_DOMAIN, "tiers", sm_tiers_backup);
	sm_numbers.clear();
	tiers.clear();
	sm_numbers = m_cfg.getStrings(SOURCEFLOW_DOMAIN, "numbers");
	tiers = m_cfg.getStrings(SOURCEFLOW_DOMAIN, "tiers");
	sm_tier = false;
	if(tiers.size() > 1)
		sm_tier = true;
	_srcTierLoad(tiers[tiers.size() - 1]);
}

// *******************************************************************************************
void CMenu::_hideSource(bool instant)
{
	m_btnMgr.hide(m_sourceLblTitle, instant);
	m_btnMgr.hide(m_sourceLblPage, instant);
	m_btnMgr.hide(m_sourceBtnPageM, instant);
	m_btnMgr.hide(m_sourceBtnPageP, instant);
	m_btnMgr.hide(m_sourceBtnDisc, instant);
	m_btnMgr.hide(m_sourceBtnConfig, instant);
	m_btnMgr.hide(m_sourceBtnSetup, instant);
	for(i = 0; i < SERIES_TILES; ++i)
	{
		m_btnMgr.hide(m_sourceBtnSeries[i], instant);
		m_btnMgr.hide(m_sourceLblSeriesName[i], instant);
		m_btnMgr.hide(m_sourceLblSeriesGames[i], instant);
	}
	for(i = 0; i < SERIES_TILES; ++i)
		m_btnMgr.hide(m_sourceLblSeriesLogo[i], instant);
	for(i = 0; i < 12; ++i)
		m_btnMgr.hide(m_sourceLblBead[i], instant);
	for(i = 0; i < SERIES_TILES; ++i)
		m_btnMgr.hide(m_sourceLblSeriesBead[i], instant);
	m_btnMgr.hide(m_sourceLblSeriesTrack, instant);
	m_btnMgr.hide(m_sourceLblSeriesThumb, instant);
	thumbGrab = -1;

	for(i = 0; i < ARRAY_SIZE(m_sourceLblUser); ++i)
		if(m_sourceLblUser[i] != -1)
			m_btnMgr.hide(m_sourceLblUser[i], instant);

	for(i = 0; i < 12; ++i)
	{
		m_btnMgr.hide(m_sourceBtnSource[i], instant);
		m_btnMgr.freeBtnTexture(m_sourceBtnSource[i]);
	}
}

/* the glass bead under what's selected; before every frame */
void CMenu::_updateSourceBeads(void)
{
	if(!glassTiles)
		return;
	/* the list scrolled: the fading beads go along with their series, so the cursor leaves a trail */
	const int moved = (int)seriesTop - (int)beadTop;
	beadTop = seriesTop;
	if(seriesMenu && moved != 0)
	{
		u8 alpha[SERIES_TILES];
		for(int t = 0; t < SERIES_TILES; ++t)
			alpha[t] = m_btnMgr.getAlpha(m_sourceLblSeriesBead[t]);
		for(int t = 0; t < SERIES_TILES; ++t)
			m_btnMgr.setAlpha(m_sourceLblSeriesBead[t], t + moved >= 0 && t + moved < SERIES_TILES ? alpha[t + moved] : 0);
	}
	m_btnMgr.noClick(true);// only looking
	for(u8 b = 0; b < 12 + SERIES_TILES; ++b)
	{
		const bool series = b >= 12;
		const s16 bead = series ? m_sourceLblSeriesBead[b - 12] : m_sourceLblBead[b];
		if(series == seriesMenu && m_btnMgr.selected(series ? m_sourceBtnSeries[b - 12] : m_sourceBtnSource[b]))
			m_btnMgr.show(bead, true);
		else
			m_btnMgr.hide(bead, series != seriesMenu);
		m_btnMgr.setMix(series ? m_sourceLblSeriesLogo[b - 12] : m_sourceBtnSource[b], m_btnMgr.getAlpha(bead));
	}
	m_btnMgr.noClick();
}

void CMenu::_showSource(void)
{
	if(seriesMenu)
		_setBg("SOURCE/SERIES_BG", "SOURCE/BG");
	else
		_setBg("SOURCE/BG");
	
	for(i = 0; i < ARRAY_SIZE(m_sourceLblUser); ++i)
		if(m_sourceLblUser[i] != -1)
			m_btnMgr.show(m_sourceLblUser[i]);

	/* the title and the title bar button say which menu this is and lead to the other one */
	m_btnMgr.setText(m_sourceLblTitle, seriesMenu ? _t("srcseries2", L"Select Series") : _t("stup1", L"Select Console"));
	m_btnMgr.setText(m_sourceBtnSetup, seriesMenu ? _t("srcconsoles", L"Consoles") : _t("srcseries", L"Series"));
	m_btnMgr.show(m_sourceLblTitle);
	m_btnMgr.show(m_sourceBtnDisc);
	if(!m_locked)
	{
		m_btnMgr.show(m_sourceBtnConfig);
		m_btnMgr.show(m_sourceBtnSetup);
	}
	else
	{
		m_btnMgr.hide(m_sourceBtnConfig);
		m_btnMgr.hide(m_sourceBtnSetup);
	}
}

/* The source menu opens on the button highlighted last, also after a restart:
   [GENERAL] source_menu_sel = btn:<button number>, disc, settings or setup */
void CMenu::_saveSourceSel(void)
{
	s16 sel = m_btnMgr.getSelected();
	if(sel < 0)
		return;
	if(seriesMenu)// [GENERAL] series_menu_sel = the series highlighted last
	{
		for(i = 0; i < SERIES_TILES; ++i)
			if(sel == m_sourceBtnSeries[i] && seriesTop + i < m_seriesList.size())
			{
				if(m_seriesList[seriesTop + i].name != m_cfg.getString("GENERAL", "series_menu_sel", ""))
					m_cfg.setString("GENERAL", "series_menu_sel", m_seriesList[seriesTop + i].name);
				break;
			}
		return;
	}
	string val;
	if(sel == m_sourceBtnDisc)
		val = "disc";
	else if(sel == m_sourceBtnConfig)
		val = "settings";
	else if(sel == m_sourceBtnSetup)
		val = "setup";
	else
	{
		j = (curPage - 1) * 12;
		for(i = 0; i < 12; ++i)
			if(sel == m_sourceBtnSource[i] && (u32)(i + j) < nonHiddenSources.size())
			{
				val = sfmt("btn:%i", nonHiddenSources[i + j]);
				break;
			}
	}
	if(!val.empty() && val != m_cfg.getString("GENERAL", "source_menu_sel", ""))
		m_cfg.setString("GENERAL", "source_menu_sel", val);
}

void CMenu::_selectSourceBtn(void)
{
	if(seriesMenu)
	{
		_selectSeriesTile();
		return;
	}
	string val = m_cfg.getString("GENERAL", "source_menu_sel", "");
	s16 id = -1;
	if(val == "disc")
		id = m_sourceBtnDisc;
	else if(val == "settings" && !m_locked)
		id = m_sourceBtnConfig;
	else if(val == "setup" && !m_locked)
		id = m_sourceBtnSetup;
	else if(val.compare(0, 4, "btn:") == 0)
	{
		int num = atoi(val.c_str() + 4);
		j = (curPage - 1) * 12;
		for(i = 0; i < 12 && (u32)(i + j) < nonHiddenSources.size(); ++i)
			if(nonHiddenSources[i + j] == num)
			{
				id = m_sourceBtnSource[i];
				break;
			}
	}
	if(id == -1)
		id = nonHiddenSources.empty() ? m_sourceBtnDisc : m_sourceBtnSource[0];
	m_btnMgr.deselect();
	m_btnMgr.setSelected(id);
}

/* Read Disc: boot the disc in the drive, as the disc icon in the games menus does */
void CMenu::_launchDisc(void)
{
	_launchDiscTray(BTN_B_HELD);// what's in the drive decides (menu_startup.cpp)
}

/* A source button's image: a whole one of the theme's own (source/<name>), else the theme's blank
   button with the logo (logos/source/<name>) in the middle; themes in the older layout: from the
   source menu's folder. Not _img: the button frees it when the menu closes or turns the page. */
void CMenu::_loadSourceImg(TexData &tex, const char *name, bool selected)
{
	const char *button = selected ? "buttons/source_s.png" : "buttons/source.png";
	if(m_themeFolder)
	{
		if(TexHandle.fromImageFile(tex, sfmt("%s/source/%s", m_themeDataDir.c_str(), name).c_str()) == TE_OK)
			return;
		TexData logo;
		if(TexHandle.fromImageFile(logo, _themePath(sfmt("logos/source/%s", name)).c_str()) == TE_OK)
		{
			if(glassTiles)
			{
				if(selected && TexHandle.fromImageFile(tex, _themePath(sfmt("logos/colour/source/%s", name)).c_str()) == TE_OK)
					TexHandle.Cleanup(logo);
				else
					tex = logo;
				return;
			}
			TexData blank = _img(button);
			if(blank.data == NULL)// no other blank button for the selected one
				blank = _img("buttons/source.png");
			if(TexHandle.CopyTexture(blank, tex))
				TexHandle.Blend(tex, logo, ((int)tex.width - (int)logo.width) / 2, ((int)tex.height - (int)logo.height) / 2);
			TexHandle.Cleanup(logo);
			if(tex.data != NULL)
				return;
		}
	}
	else if(TexHandle.fromImageFile(tex, sfmt("%s/%s/%s", m_sourceDir.c_str(), m_themeName.c_str(), name).c_str()) == TE_OK)
		return;
	if(TexHandle.fromImageFile(tex, sfmt("%s/%s", m_sourceDir.c_str(), name).c_str()) != TE_OK)
		TexHandle.fromImageFile(tex, sfmt("%s/btnfavon.png", m_imgsDir.c_str()).c_str());
}

void CMenu::_updateSourceBtns(void)
{
	if(seriesMenu)
	{
		m_btnMgr.hide(m_sourceLblPage, true);
		m_btnMgr.hide(m_sourceBtnPageM, true);
		m_btnMgr.hide(m_sourceBtnPageP, true);
		for(i = 0; i < 12; ++i)
			m_btnMgr.hide(m_sourceBtnSource[i], true);
		_updateSeriesTiles();
		return;
	}
	for(i = 0; i < SERIES_TILES; ++i)
	{
		m_btnMgr.hide(m_sourceBtnSeries[i], true);
		m_btnMgr.hide(m_sourceLblSeriesName[i], true);
		m_btnMgr.hide(m_sourceLblSeriesGames[i], true);
	}
	for(i = 0; i < SERIES_TILES; ++i)
		m_btnMgr.hide(m_sourceLblSeriesLogo[i], true);
	m_btnMgr.hide(m_sourceLblSeriesTrack, true);
	m_btnMgr.hide(m_sourceLblSeriesThumb, true);

	if(numPages > 1)
	{
		m_btnMgr.setText(m_sourceLblPage, wfmt(L"%i / %i", curPage, numPages));
		m_btnMgr.show(m_sourceLblPage);
		m_btnMgr.show(m_sourceBtnPageM);
		m_btnMgr.show(m_sourceBtnPageP);
	}
	else
	{
		m_btnMgr.hide(m_sourceLblPage);
		m_btnMgr.hide(m_sourceBtnPageM);
		m_btnMgr.hide(m_sourceBtnPageP);
	}

	for(i = 0; i < 12; ++i)
		m_btnMgr.hide(m_sourceBtnSource[i], true);
	
	j = (curPage - 1) * 12;
	for(i = 0; i < 12; ++i)
	{
		if((i + j) < nonHiddenSources.size())
		{
			memset(current_btn, 0, 16);
			strncpy(current_btn, fmt("BUTTON_%i", nonHiddenSources[i + j]), 15);
			string btnSource = m_source.getString(current_btn, "source", "");
			if(btnSource == "")
				continue;
			
			char btn_image[255];
			snprintf(btn_image, sizeof(btn_image), "%s", m_source.getString(current_btn,"image", "").c_str());
			
			char btn_image_s[255];
			snprintf(btn_image_s, sizeof(btn_image_s), "%s", m_source.getString(current_btn,"image_s", "").c_str());
			
			TexData texConsoleImg;
			TexData texConsoleImgs;
			_loadSourceImg(texConsoleImg, btn_image, false);
			_loadSourceImg(texConsoleImgs, btn_image_s, true);
			m_btnMgr.setBtnTexture(m_sourceBtnSource[i], texConsoleImg, texConsoleImgs);
			m_btnMgr.show(m_sourceBtnSource[i]);
		}
	}
}

/* The Select Series tiles: every series in titles.ini that has games in the library, with how
   many. A game counts once per console, as the series' flow lists it: the discs of a multi-disc
   game, "<Title> (Disc N)", are one game, and games the parental lock hides
   are left out. Favorites, every favourite, comes first when there is one, Other (the franchises
   of one game each) last. Making the list loads every console's games, so it is kept
   (m_seriesGames) until the game lists change; favourites, the lock and the filters are read
   anew each time. The coverflow is rebuilt anyway once a console or series is picked. */
void CMenu::_buildSeriesList(void)
{
	string sig = _seriesListSig();
	if(m_seriesGamesSig.empty() || sig != m_seriesGamesSig || m_refreshGameList)
	{
		m_seriesGames.clear();
		_loadList(true);
		_applyTitles();
		m_seriesGames.resize(m_gameList.size());
		for(size_t g = 0; g < m_gameList.size(); ++g)
		{
			SeriesGame &game = m_seriesGames[g];
			game.series = m_franchises[g];
			game.countKey = _countKey(&m_gameList[g]);
			_gameKeys(&m_gameList[g], game.keys);
			_moveOldKeys(&m_gameList[g], game.keys);
		}
		m_seriesGamesSig = _seriesListSig();// loading may have rebuilt a list cache
	}
	std::map<string, std::set<string> > games;// series -> its games
	std::set<string> favorites;
	for(size_t g = 0; g < m_seriesGames.size(); ++g)
	{
		const SeriesGame &game = m_seriesGames[g];
		if(!_gameShown(game.keys))
			continue;
		if(!game.series.empty())
			games[game.series].insert(game.countKey);
		if(_isFavorite(game.keys))
			favorites.insert(game.countKey);
	}
	m_seriesList.clear();
	for(std::map<string, std::set<string> >::iterator s = games.begin(); s != games.end(); ++s)
	{
		SeriesInfo info;
		info.name = s->first;
		info.games = s->second.size();
		m_seriesList.push_back(info);
	}
	if(!favorites.empty())
	{
		SeriesInfo info;
		info.name = SERIES_FAVORITES;
		info.games = favorites.size();
		m_seriesList.push_back(info);
	}
	_sortSeriesList();
}

/* Favorites first and Other last always; between them by number of games (most first), or by
   name when [GENERAL] series_sort_alpha is set (1/2 in Select Series) */
void CMenu::_sortSeriesList(void)
{
	bool alpha = m_cfg.getBool("GENERAL", "series_sort_alpha", false);
	std::sort(m_seriesList.begin(), m_seriesList.end(), [alpha](const SeriesInfo &a, const SeriesInfo &b)
	{
		int ra = a.name == SERIES_FAVORITES ? 0 : (a.name == "Other" ? 2 : 1);
		int rb = b.name == SERIES_FAVORITES ? 0 : (b.name == "Other" ? 2 : 1);
		if(ra != rb)
			return ra < rb;
		if(!alpha && a.games != b.games)
			return a.games > b.games;
		return TitleDB::sortKey(a.name) < TitleDB::sortKey(b.name);
	});
}

void CMenu::_updateSeriesTiles(void)
{
	u32 n = m_seriesList.size();
	if(seriesTop + SERIES_TILES > n)
		seriesTop = n > SERIES_TILES ? n - SERIES_TILES : 0;
	for(i = 0; i < SERIES_TILES; ++i)
	{
		u32 idx = seriesTop + i;
		if(idx < n)
		{
			wstringEx name;
			if(m_seriesList[idx].name == SERIES_FAVORITES)
				name = _t("srcseries6", L"Favorites");
			else
				name.fromUTF8(m_seriesList[idx].name);
			int games = m_seriesList[idx].games;
			m_btnMgr.setText(m_sourceLblSeriesName[i], name);
			m_btnMgr.setText(m_sourceLblSeriesGames[i], wfmt(games == 1 ? _fmt("srcseries4", L"%i total game") : _fmt("srcseries3", L"%i total games"), games));
			m_btnMgr.show(m_sourceBtnSeries[i]);
			m_btnMgr.show(m_sourceLblSeriesName[i]);
			m_btnMgr.show(m_sourceLblSeriesGames[i]);
			string file = _seriesKey(m_seriesList[idx].name) + ".png";
			string path = _themePath("logos/series/" + file);
			if(!glassTiles && !fsop_FileExist(path.c_str()))
				path = m_dataDir + "/series_logos/" + file;
			SeriesLogo &logo = seriesLogo(m_seriesList[idx].name, path, _themePath("logos/colour/series/" + file));
			if(logo.theme.data != NULL)
			{
				m_btnMgr.setTexture(m_sourceLblSeriesLogo[i], logo.theme, logoX, logoY[i], min((int)logo.theme.width, LOGO_W), LOGO_H);
				m_btnMgr.setMixTexture(m_sourceLblSeriesLogo[i], logo.own);
				m_btnMgr.show(m_sourceLblSeriesLogo[i]);
			}
			else
				m_btnMgr.hide(m_sourceLblSeriesLogo[i], true);
		}
		else
		{
			m_btnMgr.hide(m_sourceLblSeriesLogo[i], true);
			m_btnMgr.hide(m_sourceBtnSeries[i], true);
			m_btnMgr.hide(m_sourceLblSeriesName[i], true);
			m_btnMgr.hide(m_sourceLblSeriesGames[i], true);
		}
	}
	/* not all of them in memory at once: those far up or down the list go */
	for(u32 s = 0; s < n && seriesLogos.size() > LOGOS_KEPT; ++s)
	{
		std::map<string, SeriesLogo>::iterator l = seriesLogos.find(m_seriesList[s].name);
		if(l == seriesLogos.end() || (s + LOGOS_KEPT / 3 > seriesTop && s < seriesTop + SERIES_TILES + LOGOS_KEPT / 3))
			continue;
		TexHandle.Cleanup(l->second.theme);
		TexHandle.Cleanup(l->second.own);
		seriesLogos.erase(l);
	}
	if(n == 0)
	{
		m_btnMgr.setText(m_sourceLblSeriesName[0], _t("srcseries5", L"No series found"));
		m_btnMgr.show(m_sourceLblSeriesName[0]);
	}
	/* the scroll bar, when there's more than fits: the thumb's size is the part shown */
	if(n > SERIES_TILES)
	{
		thumbH = max(m_seriesThumb.capY > 0 ? 2 * m_seriesThumb.capY : 48, trackH * SERIES_TILES / (int)n);// at least its two caps
		thumbY = trackY + (trackH - thumbH) * (int)seriesTop / (int)(n - SERIES_TILES);
		m_btnMgr.setTexture(m_sourceLblSeriesThumb, thumbHot ? m_seriesThumbS : m_seriesThumb, trackX, thumbY, trackW, thumbH);
		m_btnMgr.show(m_sourceLblSeriesTrack);
		m_btnMgr.show(m_sourceLblSeriesThumb);
	}
	else
	{
		m_btnMgr.hide(m_sourceLblSeriesTrack, true);
		m_btnMgr.hide(m_sourceLblSeriesThumb, true);
	}
}

/* The scroll bar with the pointer: A on the thumb and drag, or A on the track above or below it
   for a page. Run every frame in Select Series; true while it has the A button. */
bool CMenu::_seriesScrollBar(void)
{
	u32 n = m_seriesList.size();
	if(n <= SERIES_TILES)
		return false;
	int px = 0, py = 0;
	bool pointer = false;
	for(int chan = WPAD_MAX_WIIMOTES - 1; chan >= 0 && !pointer; chan--)
	{
		if(WPadIR_Valid(chan) || m_show_pointer[chan])
		{
			px = m_cursor[chan].x();
			py = m_cursor[chan].y();
			pointer = true;
		}
	}
	bool onBar = pointer && px >= trackX - 10 && px < trackX + trackW + 10 && py >= trackY && py < trackY + trackH;
	bool onThumb = onBar && py >= thumbY && py < thumbY + thumbH;
	bool used = false;

	if(thumbGrab >= 0)
	{
		if(!BTN_A_HELD || !pointer)
			thumbGrab = -1;
		else
		{
			int range = trackH - thumbH;
			int top = min(max(py - thumbGrab - trackY, 0), range);
			u32 newTop = range > 0 ? (u32)((top * (int)(n - SERIES_TILES) + range / 2) / range) : 0;
			if(newTop != seriesTop)
			{
				seriesTop = newTop;
				_updateSeriesTiles();
			}
			used = true;
		}
	}
	else if(onBar && BTN_A_PRESSED)
	{
		if(onThumb)
			thumbGrab = py - thumbY;
		else
		{
			if(py < thumbY)
				seriesTop = seriesTop > SERIES_TILES ? seriesTop - SERIES_TILES : 0;
			else
				seriesTop += SERIES_TILES;// _updateSeriesTiles stops at the last page
			_updateSeriesTiles();
		}
		used = true;
	}

	bool hot = thumbGrab >= 0 || onThumb;
	if(hot != thumbHot)
	{
		thumbHot = hot;
		m_btnMgr.setTexture(m_sourceLblSeriesThumb, thumbHot ? m_seriesThumbS : m_seriesThumb, trackX, thumbY, trackW, thumbH);
	}
	return used;
}

/* highlight the series highlighted last, else the one listed, scrolled into view */
void CMenu::_selectSeriesTile(void)
{
	string want = m_cfg.getString("GENERAL", "series_menu_sel", m_series);
	u32 idx = 0;
	for(u32 s = 0; s < m_seriesList.size(); ++s)
		if(m_seriesList[s].name == want)
		{
			idx = s;
			break;
		}
	if(idx < seriesTop || idx >= seriesTop + SERIES_TILES)
		seriesTop = idx > SERIES_TILES / 2 ? idx - SERIES_TILES / 2 : 0;
	_updateSeriesTiles();// may move seriesTop back for the last page
	m_btnMgr.deselect();
	m_btnMgr.setSelected(m_seriesList.empty() ? m_sourceBtnDisc : m_sourceBtnSeries[idx - seriesTop]);
}

/* Select Console <-> Select Series: the title bar button, + or - (Wii Remote, so a DS4's
   Share/Options, or Classic Controller) and GameCube controller Z, either way */
void CMenu::_switchSourceMenu(bool fromSetupBtn)
{
	seriesMenu = !seriesMenu;
	m_cfg.setBool("GENERAL", "series_menu", seriesMenu);// the source menu opens on it next time
	if(seriesMenu)
		_buildSeriesList();
	_showSource();
	_updateSourceBtns();
	if(fromSetupBtn && !m_locked)
	{
		m_btnMgr.deselect();
		m_btnMgr.setSelected(m_sourceBtnSetup);
	}
	else
		_selectSourceBtn();
}

bool CMenu::_Source()
{
	bool newSource = false;
	exitSource = false;
	channels_type = m_cfg.getInt(CHANNEL_DOMAIN, "channels_type", CHANNELS_REAL);
	sm_numbers_backup = m_cfg.getString(SOURCEFLOW_DOMAIN, "numbers");//backup for possible restore later
	sm_tiers_backup = m_cfg.getString(SOURCEFLOW_DOMAIN, "tiers");
	u8 selected_button = 0;

	SetupInput();
	_buildSourceBtnList();// parental lock may have changed since the list was built
	/* open on the menu last open ([GENERAL] series_menu), at first the one of what's listed */
	seriesMenu = m_cfg.getBool("GENERAL", "series_menu", !m_series.empty());
	if(seriesMenu)
		_buildSeriesList();
	_showSource();
	_updateSourceBtns();
	_selectSourceBtn();
	_hideWaitMessage();// needed for source menu on start

	/* no Back button and no B: the menu is left by picking a source (Home opens the Home menu) */
	while(!m_exit)
	{
		_updateSourceBeads();
		_mainLoopCommon();
		_saveSourceSel();
		if(seriesMenu && _seriesScrollBar())
			;// the pointer is on the scroll bar
		else if(BTN_HOME_PRESSED)// open Home Menu, same as from the games list
		{
			_shortcutClick();
			_hideSource();
			bool exitWiiflow = _Home();
			if(exitWiiflow || m_exit)
			{
				// exiting or reloading - leave the source menu and let the main menu handle it
				_restoreSrcTiers();
				break;
			}
			// channels type may have been changed in settings; don't write the old value back on exit
			channels_type = m_cfg.getInt(CHANNEL_DOMAIN, "channels_type", CHANNELS_REAL);
			if(m_refreshGameList)// reload cache or settings changed
			{
				m_refreshGameList = false;
				m_seriesGamesSig.clear();// and Select Series' counts with them
				newSource = true;// in case no source is selected and they return via B button
			}
			freeSeriesLogos();// there may be another theme now
			_buildSourceBtnList();// parental lock may have changed
			if(seriesMenu)
				_buildSeriesList();
			SetupInput();
			_showSource();
			_updateSourceBtns();
			_selectSourceBtn();
		}
		else if(BTN_A_PRESSED && m_btnMgr.selected(m_sourceBtnDisc))
		{
			_hideSource();
			_launchDisc();
			if(m_exit)
				break;
			SetupInput();
			_showSource();
			_updateSourceBtns();
			_selectSourceBtn();
		}
		else if(BTN_A_PRESSED && m_btnMgr.selected(m_sourceBtnConfig))// open the WiiFlow settings, as from the games list
		{
			_hideSource();
			_configMain();
			if(m_exit)
			{
				// exiting - leave the source menu and let the main menu handle it
				_restoreSrcTiers();
				break;
			}
			// channels type may have been changed in settings; don't write the old value back on exit
			channels_type = m_cfg.getInt(CHANNEL_DOMAIN, "channels_type", CHANNELS_REAL);
			if(m_refreshGameList)// settings changed
			{
				m_refreshGameList = false;
				m_seriesGamesSig.clear();// and Select Series' counts with them
				newSource = true;
			}
			_buildSourceBtnList();// parental lock may have changed
			if(seriesMenu)
				_buildSeriesList();
			SetupInput();
			_showSource();
			_updateSourceBtns();
			_selectSourceBtn();
		}
		else if(BTN_A_PRESSED && m_btnMgr.selected(m_sourceBtnSetup))// "Series" / "Consoles"
			_switchSourceMenu(true);
		/* Select Series' sort, by number of games or by name: Wii Remote 1 or 2, Classic Controller
		   and GameCube controller X or Y (+/- go back to Select Console, below) */
		else if(seriesMenu && (BTN_1_PRESSED || BTN_2_PRESSED))
		{
			_shortcutClick();
			/* the series in focus (the selected tile's, else the top one) stays where it is on screen,
			   the list reordered around it */
			u32 n = m_seriesList.size();
			int tile = -1;
			m_btnMgr.noClick(true);// only looking
			for(i = 0; i < SERIES_TILES; ++i)
				if(m_btnMgr.selected(m_sourceBtnSeries[i]))
					tile = i;
			m_btnMgr.noClick();
			int row = tile >= 0 ? tile : 0;
			string focus = seriesTop + row < n ? m_seriesList[seriesTop + row].name : "";
			m_cfg.setBool("GENERAL", "series_sort_alpha", !m_cfg.getBool("GENERAL", "series_sort_alpha", false));
			_sortSeriesList();
			u32 idx = 0;
			while(idx < n && m_seriesList[idx].name != focus)
				idx++;
			if(idx == n)
				idx = 0;
			seriesTop = idx > (u32)row ? idx - row : 0;
			_updateSeriesTiles();// keeps the last page full, which can move the focus down a row
			beadTop = seriesTop;// another order, not a scroll: no trail
			if(tile >= 0 && (int)(idx - seriesTop) != tile)
			{
				m_btnMgr.deselect();
				m_btnMgr.setSelected(m_sourceBtnSeries[idx - seriesTop]);
			}
		}
		/* Select Console <-> Select Series: Wii Remote / Classic Controller + or -, GameCube Z (and
		   the title bar's Series / Consoles button) */
		else if(WBTN_PLUS_PRESSED || WBTN_MINUS_PRESSED || GBTN_Z_PRESSED)
		{
			_shortcutClick();
			_switchSourceMenu(false);
		}
		else if(seriesMenu)
		{
			/* d-pad: up/down through the tiles, scrolling at the top and bottom, or while pointing
			   (no highlight to move then) a series at a time; left/right a page */
			int tile = -1;
			m_btnMgr.noClick(true);// only looking: selected() clicks the button otherwise, every frame
			for(i = 0; i < SERIES_TILES; ++i)
				if(m_btnMgr.selected(m_sourceBtnSeries[i]))
					tile = i;
			m_btnMgr.noClick();
			u32 n = m_seriesList.size();
			if(BTN_UP_PRESSED)
			{
				if(tile == 0 && seriesTop > 0)
				{
					seriesTop--;
					_updateSeriesTiles();
				}
				else if(m_btnMgr.stepDir(0, -1) < 0 && seriesTop > 0)// pointing
				{
					seriesTop--;
					_updateSeriesTiles();
				}
			}
			else if(BTN_DOWN_PRESSED)
			{
				if(tile == SERIES_TILES - 1 && seriesTop + SERIES_TILES < n)
				{
					seriesTop++;
					_updateSeriesTiles();
				}
				else if(m_btnMgr.stepDir(0, 1) < 0 && seriesTop + SERIES_TILES < n)// pointing
				{
					seriesTop++;
					_updateSeriesTiles();
				}
			}
			else if((BTN_LEFT_PRESSED || BTN_RIGHT_PRESSED) && tile < 0)
				m_btnMgr.stepDir(BTN_LEFT_PRESSED ? -1 : 1, 0);
			else if(BTN_LEFT_PRESSED)// a page up
			{
				seriesTop = seriesTop > SERIES_TILES ? seriesTop - SERIES_TILES : 0;
				_updateSeriesTiles();
			}
			else if(BTN_RIGHT_PRESSED)// a page down
			{
				seriesTop += SERIES_TILES;// _updateSeriesTiles stops at the last page
				_updateSeriesTiles();
			}
			else if(BTN_A_PRESSED && tile >= 0 && seriesTop + tile < n)
			{
				m_btnMgr.click(m_sourceBtnSeries[tile]);// the click sound
				/* list the series: every console's games of it */
				m_series = m_seriesList[seriesTop + tile].name;
				m_current_view = SERIES_VIEW;
				m_cfg.setString("GENERAL", "series", m_series);
				m_cfg.setUInt("GENERAL", "sources", m_current_view);
				newSource = true;
				break;
			}
		}
		/* d-pad: around the grid; left/right past its edge turns the page */
		else if(BTN_UP_PRESSED)
			m_btnMgr.stepDir(0, -1);
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.stepDir(0, 1);
		else if(BTN_LEFT_PRESSED && m_btnMgr.stepDir(-1, 0) != 0)
			;
		else if(BTN_RIGHT_PRESSED && m_btnMgr.stepDir(1, 0) != 0)
			;
		else if((BTN_LEFT_PRESSED && numPages > 1) || (BTN_A_PRESSED && m_btnMgr.selected(m_sourceBtnPageM)))
		{
			curPage--;
			if(curPage < 1)
				curPage = numPages;
			if(!BTN_A_PRESSED)
				m_btnMgr.click(m_sourceBtnPageM);
			_updateSourceBtns();
		}
		else if((BTN_RIGHT_PRESSED && numPages > 1) || (BTN_A_PRESSED && m_btnMgr.selected(m_sourceBtnPageP)))
		{
			curPage++;
			if(curPage > numPages)
				curPage = 1;
			if(!BTN_A_PRESSED)
				m_btnMgr.click(m_sourceBtnPageP);
			_updateSourceBtns();
		}
		else if(BTN_A_PRESSED)
		{
			j = (curPage - 1) * 12;
			for(i = 0; i < 12; ++i)
			{
				if(m_btnMgr.selected(m_sourceBtnSource[i]) && (u32)(i + j) < nonHiddenSources.size())
				{
					memset(btn_selected, 0, 16);
					selected_button = nonHiddenSources[i + j];
					strncpy(btn_selected, fmt("BUTTON_%i", selected_button), 15);
					source = m_source.getString(btn_selected, "source", "");
					break;
				}
			}
			if(i < 12)
			{
				exitSource = true;
				if(source == "dml")
				{
					m_current_view = COVERFLOW_GAMECUBE;
					_setSrcOptions();
				}
				else if(source == "emunand" || source == "realnand" || source == "bothnand")
				{
					if(source == "emunand")
						channels_type = CHANNELS_EMU;
					else if(source == "realnand")
						channels_type = CHANNELS_REAL;
					else if(source == "bothnand")
						channels_type = CHANNELS_BOTH;
					m_current_view = COVERFLOW_CHANNEL;
					_setSrcOptions();
				}
				else if(source == "homebrew")
				{
					m_current_view = COVERFLOW_HOMEBREW;
					_setSrcOptions();
				}
				else if(source == "plugin")
				{
					magicNums.clear();
					magicNums = m_source.getStrings(btn_selected, "magic", ',');
					m_cfg.setBool(PLUGIN_DOMAIN, "other_vc", std::find(magicNums.begin(), magicNums.end(), OTHER_VC_MAGIC) != magicNums.end());
					m_cfg.setBool(PLUGIN_DOMAIN, "software_channels", std::find(magicNums.begin(), magicNums.end(), SOFTWARE_CHANNELS_MAGIC) != magicNums.end());
					if(magicNums.size() > 0)
					{
						for(u8 pos = 0; m_plugin.PluginExist(pos); pos++)
							m_plugin.SetEnablePlugin(pos, 1); // force disable all
						enabledPluginsCount = 0;
						string enabledMagics;
						u8 first = 1;
						for(i = 0; i < magicNums.size(); i++)
						{
							u8 pos = m_plugin.GetPluginPosition(strtoul(magicNums[i].c_str(), NULL, 16));
							if(pos < 255)
							{
								enabledPluginsCount++;
								m_plugin.SetEnablePlugin(pos, 2);
								if(enabledPluginsCount == 1)
									enabledMagics = magicNums[i];
								else
									enabledMagics.append(',' + magicNums[i]);
								strncpy(m_plugin.PluginMagicWord, fmt("%08x", m_plugin.GetPluginMagic(pos)), 8);
								if(strncasecmp(m_plugin.PluginMagicWord, ENAND_PMAGIC, 8) == 0 || strncasecmp(m_plugin.PluginMagicWord, NAND_PMAGIC, 8) == 0)
								{
									if(first)
									{
										first--;
										channels_type = 0;
									}
									if(strncasecmp(m_plugin.PluginMagicWord, ENAND_PMAGIC, 8) == 0)
										channels_type |= CHANNELS_EMU;
									else if(strncasecmp(m_plugin.PluginMagicWord, NAND_PMAGIC, 8) == 0)
										channels_type |= CHANNELS_REAL;
								}
							}
						}
						m_cfg.setString(PLUGIN_DOMAIN, "enabled_plugins", enabledMagics);
						m_current_view = COVERFLOW_PLUGIN;
						_setSrcOptions();
					}
				}
				else if(source =="new_source")
				{
					string fn = m_source.getString(btn_selected, "magic", "");
					if(fsop_FileExist(fmt("%s/%s", m_sourceDir.c_str(), fn.c_str())))
					{
						if(fn == SOURCE_FILENAME)
						{
							sm_tier = false;
							tiers.erase(tiers.begin() + 1, tiers.end());
							sm_numbers.erase(sm_numbers.begin() + 1, sm_numbers.end());
						}
						else
						{
							sm_tier = true;
							tiers.push_back(fn);
							sm_numbers.push_back("0");
						}
						string trs = tiers[0];
						string numbers = sm_numbers[0];
						for(i = 1; i < tiers.size(); i++)
						{
							trs.append(',' + tiers[i]);
							numbers.append(',' + sm_numbers[i]);
						}
						m_cfg.setString(SOURCEFLOW_DOMAIN, "tiers", trs);
						m_cfg.setString(SOURCEFLOW_DOMAIN, "numbers", numbers);
			
						m_source.unload();
						m_source.load(fmt("%s/%s", m_sourceDir.c_str(), fn.c_str()));
						exitSource = false;
						/* get max source button # */
						m_max_source_btn = 0;
						const char *srcDomain = m_source.firstDomain().c_str();
						while(1)
						{
							if(strlen(srcDomain) < 2)
								break;
							if(strrchr(srcDomain, '_') != NULL)
							{
								int srcBtnNumber = atoi(strrchr(srcDomain, '_') + 1);
								if(srcBtnNumber > m_max_source_btn)
									m_max_source_btn = srcBtnNumber;
							}
							srcDomain = m_source.nextDomain().c_str();
						}
						_buildSourceBtnList();
						_updateSourceBtns();
					}
				}
				else if(source == "back_tier")
				{
					exitSource = false;
					_srcTierBack(false);
					_updateSourceBtns();
				}
				else //if(source == "wii") or source is invalid or empty default to wii
				{
					m_current_view = COVERFLOW_WII;
					_setSrcOptions();
				}
			}
		}
		if(exitSource)// a new source has been chosen
		{
			m_series.clear();
			m_cfg.remove("GENERAL", "series");
			// save source number for return
			sm_numbers[sm_numbers.size() - 1] = std::to_string(selected_button);
			string numbers = sm_numbers[0];
			for(i = 1; i < sm_numbers.size(); i++)
				numbers.append(',' + sm_numbers[i]);
			m_cfg.setString(SOURCEFLOW_DOMAIN, "numbers", numbers);
			m_cfg.setUInt("GENERAL", "sources", m_current_view);
			newSource = true;
			break;
		}
	}
	m_cfg.setInt(CHANNEL_DOMAIN, "channels_type", channels_type);
	_hideSource(true);
	freeSeriesLogos();
	return newSource;
}

void CMenu::_setSrcOptions(void)
{
	/* autoboot */
	char autoboot[64];
	autoboot[63] = '\0';
	strncpy(autoboot, m_source.getString(btn_selected, "autoboot", "").c_str(), sizeof(autoboot) - 1);
	if(autoboot[0] != '\0')
	{
		m_source_autoboot = true;
		memset(&m_autoboot_hdr, 0, sizeof(dir_discHdr));
		if(source == "emunand" || source == "realnand")
		{
			m_autoboot_hdr.type = TYPE_CHANNEL;
			memcpy(m_autoboot_hdr.id, autoboot, 4);
		}
		else if(source == "wii")
		{
			m_autoboot_hdr.type = TYPE_WII_GAME;
			memcpy(m_autoboot_hdr.id, autoboot, 6);
		}
		else if(source == "dml")
		{
			m_autoboot_hdr.type = TYPE_GC_GAME;
			memcpy(m_autoboot_hdr.id, autoboot, 6);
		}
		else if(source == "homebrew")
		{
			m_autoboot_hdr.type = TYPE_HOMEBREW;
			mbstowcs(m_autoboot_hdr.title, autoboot, 63);
		}
		else if(source == "plugin")
		{
			m_autoboot_hdr.type = TYPE_PLUGIN;
			mbstowcs(m_autoboot_hdr.title, autoboot, 63);
		}
		else
			m_source_autoboot = false;
	}
}

void CMenu::_initSourceMenu()
{
	m_use_source = false;
	const string prevDir = m_rebuilding ? m_sourceDir : string();
	m_sourceDir = m_sourceBaseDir;
	
	/* themes in a folder of their own share source_menu/source_menu.ini; older ones can have their own */
	if(m_themeFolder || !fsop_FileExist(fmt("%s/%s/%s", m_sourceDir.c_str(), m_themeName.c_str(), SOURCE_FILENAME)))// check for source_menu/theme/source_menu.ini
	{
		if(!fsop_FileExist(fmt("%s/%s", m_sourceDir.c_str(), SOURCE_FILENAME)))// check for source_menu/source_menu.ini
			return;// no source_menu.ini so we dont init nor use source menu, just return.
	}
	else // if source_menu/theme/source_menu.ini found then change m_sourceDir to source_menu/theme/
		m_sourceDir = fmt("%s/%s", m_sourceDir.c_str(), m_themeName.c_str());
	
	/* let wiiflow know source_menu.ini found and we will be using it */
	m_use_source = true;
	
	if(m_sourceDir != prevDir)// else made again for another theme: it stays on its page
	{
		/* Source Menu on start reset tiers before buid menus */
		if(m_rebuilding || m_cfg.getBool("GENERAL", "source_on_start", false))
		{
			m_cfg.remove(SOURCEFLOW_DOMAIN, "tiers");
			m_cfg.remove(SOURCEFLOW_DOMAIN, "numbers");
		}
	
		sm_numbers.clear();
		tiers.clear();
		sm_numbers = m_cfg.getStrings(SOURCEFLOW_DOMAIN, "numbers");
		tiers = m_cfg.getStrings(SOURCEFLOW_DOMAIN, "tiers");
		if(tiers.size() == 0)
		{
			tiers.push_back(SOURCE_FILENAME);
			sm_numbers.push_back("0");
		}
		sm_tier = false;
		if(tiers.size() > 1)
			sm_tier = true;
		
		string trs = tiers[0];
		string numbers = sm_numbers[0];
		for(u8 i = 1; i < tiers.size(); i++)
		{
			trs.append(',' + tiers[i]);
			numbers.append(',' + sm_numbers[i]);
		}
		m_cfg.setString(SOURCEFLOW_DOMAIN, "tiers", trs);
		m_cfg.setString(SOURCEFLOW_DOMAIN, "numbers", numbers);
	
		_srcTierLoad(tiers[tiers.size() - 1]);
	}

	_addUserLabels(m_sourceLblUser, ARRAY_SIZE(m_sourceLblUser), "SOURCE");
	m_sourceLblTitle = _addLabel("SOURCE/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
	m_sourceLblPage = _addLabel("SOURCE/PAGE_BTN", theme.btnFont, L"", 68, 400, 104, 48, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, theme.btnTexC);
	m_sourceBtnPageM = _addPicButton("SOURCE/PAGE_MINUS", theme.btnTexMinus, theme.btnTexMinusS, 20, 400, 48, 48);
	m_sourceBtnPageP = _addPicButton("SOURCE/PAGE_PLUS", theme.btnTexPlus, theme.btnTexPlusS, 172, 400, 48, 48);
	/* bottom row, under the source buttons: Read Disc and Settings, half the grid's width each */
	m_sourceBtnDisc = _addButton("SOURCE/DISC_BTN", theme.btnFont, L"", 100, 400, 220, 48, theme.btnFontColor);
	m_sourceBtnConfig = _addButton("SOURCE/CONFIG_BTN", theme.btnFont, L"", 340, 400, 220, 48, theme.btnFontColor);

	/* small "Series" button in the title bar, right of the title, like Plugins in the Home menu */
	SFont setupFont = theme.txtFont;
	setupFont.lineSpacing = setupFont.fSize;// text is centred on its line height: the text font's taller lines sit it too low
	m_sourceBtnSetup = _addButton("SOURCE/SETUP_BTN", setupFont, L"", 540, 25, 80, 30, theme.btnFontColor);

	/* the beads, under the buttons: added first */
	TexData bead = _img("buttons/source_bead.png");
	TexData seriesBead = _img("buttons/series_bead.png");
	glassTiles = bead.data != NULL && seriesBead.data != NULL;
	auto addBead = [&](const char *name, TexData &tex, int x, int y, int w, int h)// in the middle of the button at x, y
	{
		s16 id = _addLabel(name, theme.btnFont, L"", x + w / 2 - tex.width / 2, y + h / 2 - tex.height / 2, tex.width, tex.height, theme.btnFontColor, 0, tex);
		_setHideAnim(id, name, 0, 0, 1.f, 1.f);
		return id;
	};
	for(i = 0; i < 12; ++i)
	{
		string btn = sfmt("SOURCE/SOURCE_BTN_%i", i);
		m_sourceLblBead[i] = addBead(fmt("SOURCE/BEAD_%i", i), bead, m_theme.getInt(btn, "x", 100 + 120 * (i % 4)), m_theme.getInt(btn, "y", 90 + 100 * (i / 4)),
			m_theme.getInt(btn, "width", 100), m_theme.getInt(btn, "height", 80));
	}

	int row;
	int col;
	for(i = 0; i < 12; ++i)
	{
		TexData noImg;// _updateSourceBtns loads the images
	
		row = i / 4;
		col = i - (row * 4);
		m_sourceBtnSource[i] = _addPicButton(fmt("SOURCE/SOURCE_BTN_%i", i), noImg, noImg, (100 + 120 * col), (90 + 100 * row), 100, 80);
		_setHideAnim(m_sourceBtnSource[i], fmt("SOURCE/SOURCE_BTN_%i", i), 0, 0, -2.f, 0.f);
	}
	/* Select Series tiles: a button with two labels on it. The name is in the button font made
	   bold: FreeType thickens glyphs by the weight rounded to whole pixels (64ths), so 32 = 1 px.
	   Both fonts get a line height of their size, which centres a line in its label. */
	SFont boldFont = theme.btnFont;
	SFont bold;
	string boldName = sfmt("%s (bold)", theme.btnFont.name);
	vector<SFont>::iterator b = theme.fontSet.begin();
	while(b != theme.fontSet.end() && (boldName != b->name || b->fSize != theme.btnFont.fSize))
		++b;
	if(b != theme.fontSet.end())// there from the last theme
		boldFont = *b;
	else if(bold.fromFile(_themePath(theme.btnFont.name).c_str(), theme.btnFont.fSize, theme.btnFont.fSize, 32, 1, boldName.c_str())
		|| bold.fromFile(fmt("%s/font.ttf", m_imgsDir.c_str()), theme.btnFont.fSize, theme.btnFont.fSize, 32, 1, boldName.c_str()))
	{
		theme.fontSet.push_back(bold);// freed with the theme's fonts
		boldFont = bold;
	}
	boldFont.lineSpacing = boldFont.fSize;
	SFont gamesFont = theme.lblFont;
	gamesFont.lineSpacing = gamesFont.fSize;

	/* the tiles and the scroll bar right of them fill the frame of Select Console's background,
	   which ends 10 above Read Disc, with the same space around them inside it */
	int discX = m_theme.getInt("SOURCE/DISC_BTN", "x", 100);
	int discY = m_theme.getInt("SOURCE/DISC_BTN", "y", 400);
	const int top = 105, gap = 10;
	trackW = 36;
	trackX = 640 - discX - trackW;
	trackY = top;
	trackH = discY - 25 - top;
	int tileW = trackX - gap - discX;
	int tileH = (trackH - gap * (SERIES_TILES - 1)) / SERIES_TILES;
	/* a tile is [SOURCE/SERIES_TILE]'s picture (texture, texture_selected), like the console
	   buttons, else a button in the theme's button style */
	TexData noTex;
	TexData tileTex = glassTiles ? noTex : _texture("SOURCE/SERIES_TILE", "texture", noTex);
	TexData tileTexS = glassTiles ? noTex : _texture("SOURCE/SERIES_TILE", "texture_selected", tileTex);
	for(i = 0; i < SERIES_TILES; ++i)
	{
		int y = top + (tileH + gap) * i;
		m_sourceLblSeriesBead[i] = addBead(fmt("SOURCE/SERIES_BEAD_%i", i), seriesBead, discX, y, tileW, tileH);
		if(glassTiles || tileTex.data != NULL)
			m_sourceBtnSeries[i] = _addPicButton(fmt("SOURCE/SERIES_BTN_%i", i), tileTex, tileTexS, discX, y, tileW, tileH);
		else
			m_sourceBtnSeries[i] = _addButton(fmt("SOURCE/SERIES_BTN_%i", i), theme.btnFont, L"", discX, y, tileW, tileH, theme.btnFontColor);
		TexData noLogo;
		logoX = discX + LOGO_X;
		logoY[i] = y + (tileH - LOGO_H) / 2;
		m_sourceLblSeriesLogo[i] = _addLabel(fmt("SOURCE/SERIES_LOGO_%i", i), gamesFont, L"", discX + LOGO_X, y + (tileH - LOGO_H) / 2, LOGO_W, LOGO_H, theme.lblFontColor, 0, noLogo);
		m_sourceLblSeriesName[i] = _addLabel(fmt("SOURCE/SERIES_NAME_%i", i), boldFont, L"", discX + LOGO_TEXT_X, y + tileH / 2 - 27, tileW - LOGO_TEXT_X - 20, 28, theme.btnFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
		m_sourceLblSeriesGames[i] = _addLabel(fmt("SOURCE/SERIES_GAMES_%i", i), gamesFont, L"", discX + LOGO_TEXT_X, y + tileH / 2 + 1, tileW - LOGO_TEXT_X - 20, 24, theme.lblFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
		_setHideAnim(m_sourceLblSeriesLogo[i], fmt("SOURCE/SERIES_LOGO_%i", i), 0, 0, -2.f, 0.f);
		m_btnMgr.setFixedSize(m_sourceBtnSeries[i]);// the labels on it don't grow with it
		_setHideAnim(m_sourceBtnSeries[i], fmt("SOURCE/SERIES_BTN_%i", i), 0, 0, -2.f, 0.f);
		_setHideAnim(m_sourceLblSeriesName[i], fmt("SOURCE/SERIES_NAME_%i", i), 0, 0, -2.f, 0.f);
		_setHideAnim(m_sourceLblSeriesGames[i], fmt("SOURCE/SERIES_GAMES_%i", i), 0, 0, -2.f, 0.f);
	}
	TexData trackTex = _texture("SOURCE/SERIES_SCROLL", "texture", theme.btnTexC);
	m_seriesThumb = _texture("SOURCE/SERIES_THUMB", "texture", theme.btnTexCS);
	m_seriesThumbS = _texture("SOURCE/SERIES_THUMB", "texture_selected", m_seriesThumb);
	m_sourceLblSeriesTrack = _addLabel("SOURCE/SERIES_SCROLL", gamesFont, L"", trackX, trackY, trackW, trackH, theme.lblFontColor, 0, trackTex);
	m_sourceLblSeriesThumb = _addLabel("SOURCE/SERIES_THUMB", gamesFont, L"", trackX, trackY, trackW, 48, theme.lblFontColor, 0, m_seriesThumb);
	_setHideAnim(m_sourceLblSeriesTrack, "SOURCE/SERIES_SCROLL", 0, 0, 0.f, 0.f);
	_setHideAnim(m_sourceLblSeriesThumb, "SOURCE/SERIES_THUMB", 0, 0, 0.f, 0.f);

	_setHideAnim(m_sourceLblTitle, "SOURCE/TITLE", 0, 0, -2.f, 0.f);
	_setHideAnim(m_sourceLblPage, "SOURCE/PAGE_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(m_sourceBtnPageM, "SOURCE/PAGE_MINUS", 0, 0, 1.f, -1.f);
	_setHideAnim(m_sourceBtnPageP, "SOURCE/PAGE_PLUS", 0, 0, 1.f, -1.f);
	_setHideAnim(m_sourceBtnDisc, "SOURCE/DISC_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(m_sourceBtnConfig, "SOURCE/CONFIG_BTN", 0, 0, 1.f, -1.f);
	_setHideAnim(m_sourceBtnSetup, "SOURCE/SETUP_BTN", 0, 0, -2.f, 0.f);

	_textSource();
	_hideSource(true);
}

void CMenu::_textSource(void)
{
	m_btnMgr.setText(m_sourceLblTitle, _t("stup1", L"Select Console"));
	m_btnMgr.setText(m_sourceBtnDisc, _t("srcdisc", L"Read Disc"));
	m_btnMgr.setText(m_sourceBtnConfig, _t("srcsettings", L"Settings"));
	m_btnMgr.setText(m_sourceBtnSetup, _t("srcseries", L"Series"));
}
