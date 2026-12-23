// Coverflow

#ifndef __COVERFLOW_HPP
#define __COVERFLOW_HPP

#include <ogcsys.h>
#include <gccore.h>
#include <string>

#include "wiiuse/wpad.h"
#include "video.hpp"
#include "FreeTypeGX.h"
#include "text.hpp"
#include "config/config.hpp"
#include "loader/disc.h"
#include "loader/utils.h"
#include "music/gui_sound.h"

//using namespace std;
using std::min;
using std::max;

enum Sorting
{
	SORT_ALPHA,
	SORT_YEAR,
	SORT_PLAYCOUNT,
	SORT_LASTPLAYED,
	SORT_GAMEID,
	SORT_WIFIPLAYERS,
	SORT_PLAYERS,
	SORT_MAX,
	SORT_BTN_NUMBERS,
};

class CCoverFlow
{
public:
	CCoverFlow(void);
	~CCoverFlow(void);
	// 
	bool init(const u8 *font, const u32 font_size, bool vid_50hz);
	// Cover list management
	void clear(void);
	void shutdown(void);
	void reserve(u32 capacity);
	/* sortKey: what alphabetical sorting compares (TitleDB::sortKey of the title when empty) */
	/* boxRotation: degrees the box is turned once its full cover is loaded (landscape cases) */
	void addItem(dir_discHdr *hdr, int playcount = 0, unsigned int lastPlayed = 0, const std::string &sortKey = std::string(), int boxRotation = 0);
	bool empty(void) const { return m_items.empty(); }
	u32 size(void) const { return m_items.size(); }
	// 
	bool start(const std::string &m_imgsDir);
	void stopCoverLoader(bool empty = false);
	void startCoverLoader(void);
	bool coverLoaderOn(void) const { return m_loadingCovers; }
	u32 _currentPos(void) const;
	void _setCurPos(u32 index);
	/* variant: 0 for a game itself, else the settings[0] magic of an entry that shares its ID
	   (a Riivolution mod or a game app) with variantIdx its settings[1] */
	bool _setCurPosToCurItem(const char *id, const char *filename, u32 sourceNumber, bool instant = false,
		u32 variant = 0, u32 variantIdx = 0);
	// 
	void simulateOtherScreenFormat(bool s);
	// Commands
	void tick(void);
	void setSelected(int i);
	void pageUp(void);
	void pageDown(void);
	void nextLetter(wchar_t *c);
	void prevLetter(wchar_t *c);
	void nextYear(wchar_t *c);
	void prevYear(wchar_t *c);
	void nextPlayers(bool wifi, wchar_t *c);
	void prevPlayers(bool wifi, wchar_t *c);
	void nextID(wchar_t *c);
	void prevID(wchar_t *c);
	void left(void);
	void right(void);
	bool atEnd(int dir) const;
	void up(void);
	void down(void);
	bool select(void);
	bool jumpToPointed(void);
	void flip(bool force = false, bool f = true);
	void cancel(void);
	bool selected(void) const { return m_selected; }
	void makeEffectTexture(const TexData * &bg);
	void drawText(bool withRectangle = false);
	void draw(void);
	void drawEffect(void);// before draw: the shadows and blurred reflections, over the background
	void drawMirror(void);// after draw: the covers' reflections, when not blurred
	void hideCover(void);
	void showCover(void);
	void mouse(int chan, int x, int y);
	bool mouseOver(int x, int y);
	// Accessors for settings
	void setCompression(bool enable) { m_compressTextures = enable; }
	bool getBoxMode(void) const { return m_box;}
	void setBufferSize(u32 numCovers);
	void setTextures(const std::string &loadingPic, const std::string &loadingPicFlat, const std::string &noCoverPic, const std::string &noCoverPicFlat);
	/* the theme's cover stand-ins changed: loads them again */
	void changeTextures(const string &loadingPic, const string &loadingPicFlat, const string &noCoverPic, const string &noCoverPicFlat, const string &imgsDir);
	void setFont(const SFont &font, const CColor &color);
	void setTitleArea(int x, int y, int width, int height);// width 0 = titles placed in 3D by the layout
	void setRange(u32 rows, u32 columns);
	void setBoxMode(bool box);
	void setSmallBoxMode(bool smallBox);
	void setHQcover(bool HQ);
	void setTextureQuality(float lodBias, int aniso, bool edgeLOD);
	void setCameraPos(bool selected, const Vector3D &pos, const Vector3D &aim);
	void setCameraOsc(bool selected, const Vector3D &speed, const Vector3D &amp);
	void setCoverScale(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center, const Vector3D &rowCenter);
	void setCoverPos(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center, const Vector3D &rowCenter);
	void setCoverAngleOsc(bool selected, const Vector3D &speed, const Vector3D &amp);
	void setCoverPosOsc(bool selected, const Vector3D &speed, const Vector3D &amp);
	void setSpacers(bool selected, const Vector3D &left, const Vector3D &right);
	void setDeltaAngles(bool selected, const Vector3D &left, const Vector3D &right);
	void setAngles(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center, const Vector3D &rowCenter);
	void setTitleAngles(bool selected, float left, float right, float center);
	void setTitlePos(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center);
	void setTitleWidth(bool selected, float side, float center);
	void setTitleStyle(bool selected, u16 side, u16 center);
	void setColors(bool selected, const CColor &begColor, const CColor &endColor, const CColor &offColor);
	void setShadowColors(bool selected, const CColor &centerColor, const CColor &begColor, const CColor &endColor, const CColor &offColor);
	void setShadowPos(float scale, float x, float y);
	void setMirrorAlpha(float cover, float title);
	void setMirrorBlur(bool blur);
	/* the covers that aren't in focus in the theme's colours: from dark to light through mid by
	   their brightness, what's yellow or green in complement, what's red in pop. The colours count
	   from the next setTint(bool); off = all in their own */
	void setTint(const CColor &dark, const CColor &mid, const CColor &light, const CColor &complement, const CColor &pop);
	void setTint(bool enable);
	void setRowSpacers(bool selected, const Vector3D &top, const Vector3D &bottom);
	void setRowDeltaAngles(bool selected, const Vector3D &top, const Vector3D &bottom);
	void setRowAngles(bool selected, const Vector3D &top, const Vector3D &bottom);
	void setCoverFlipping(const Vector3D &pos, const Vector3D &angle, const Vector3D &scale);
	void setCoverFlipPos(const Vector3D &pos);
	void setBlur(u32 blurResolution, u32 blurRadius, float blurFactor);
	void setSorting(Sorting sorting);
	// 
	void setSounds(GuiSound *flipSound, GuiSound *hoverSound, GuiSound *selectSound, GuiSound *cancelSound);
	void setSoundVolume(u8 vol);
	void stopSound(void);
	// 
	void applySettings(void);
	void setCachePath(const char *path);
	bool fullCoverCached(const char *wfcPath);
	bool cacheCoverBuffer(const char *wfcPath, const u8 *png, bool full);
	bool cacheCoverFile(const char *wfcPath, const char *coverPath, bool full);
	// 
	const char *getId(void) const;
	const char *getNextId(void) const;
	const dir_discHdr * getHdr(void) const;
	const dir_discHdr * getNextHdr(void) const;
	const dir_discHdr * getSpecificHdr(u32) const;
	wstringEx getTitle(void) const;
	u64 getChanTitle(void) const;
	const char *getFilenameId(const dir_discHdr *curHdr);
	bool getRenderTex(void);
	void setRenderTex(bool);
	void RenderTex(void);
	//
	static u32 InternalCoverColor(const char *ID, u32 DefCaseColor);
	static bool checkCoverColor(const char *ID, const char *checkID[], u32 len);
private:
	enum DrawMode { CFDR_NORMAL, CFDR_STENCIL, CFDR_SHADOW };
	struct SLayout
	{
		Vector3D camera;
		Vector3D cameraAim;
		Vector3D leftScale;
		Vector3D rightScale;
		Vector3D centerScale;
		Vector3D rowCenterScale;
		Vector3D leftPos;
		Vector3D rightPos;
		Vector3D centerPos;
		Vector3D rowCenterPos;
		Vector3D leftAngle;
		Vector3D rightAngle;
		Vector3D centerAngle;
		Vector3D rowCenterAngle;
		Vector3D leftSpacer;
		Vector3D rightSpacer;
		Vector3D leftDeltaAngle;
		Vector3D rightDeltaAngle;
		float txtLeftAngle;
		float txtRightAngle;
		float txtCenterAngle;
		Vector3D txtLeftPos;
		Vector3D txtRightPos;
		Vector3D txtCenterPos;
		float txtSideWidth;
		float txtCenterWidth;
		u16 txtSideStyle;
		u16 txtCenterStyle;
		Vector3D cameraOscSpeed;
		Vector3D cameraOscAmp;
		Vector3D coverOscASpeed;
		Vector3D coverOscAAmp;
		Vector3D coverOscPSpeed;
		Vector3D coverOscPAmp;
		CColor begColor;
		CColor endColor;
		CColor mouseOffColor;
		CColor shadowColorCenter;
		CColor shadowColorEnd;
		CColor shadowColorBeg;
		CColor shadowColorOff;
		Vector3D topSpacer;
		Vector3D bottomSpacer;
		Vector3D topAngle;
		Vector3D bottomAngle;
		Vector3D topDeltaAngle;
		Vector3D bottomDeltaAngle;
	};
	enum TexState { STATE_Loading, STATE_Ready, STATE_NoCover };
	struct CItem//should be SItem because it's a struct
	{
		CItem(dir_discHdr *itemHdr, int playcount, unsigned int lastPlayed, u32 sortIdx);
		dir_discHdr *hdr;
		u32 sortIdx;// index in the sort key list
		s16 boxRotation;
		int playcount;
		unsigned int lastPlayed;
		TexData texture;
		TexData tint;// its copy in the theme's colours; no data: there's none
		volatile bool boxTexture;
		volatile enum TexState state;
		u8 fade;// 0 while the texture loads: not drawn; then fades in to 0xFF
	} ATTRIBUTE_PACKED;
	struct CCover// should be SCover because it's a struct
	{
		u32 index;// index is the number of the item in CItem list
		int line;// its place in the line of games: below 0 or past the last there's no cover
		Vector3D scale;
		Vector3D targetScale;
		Vector3D angle;
		Vector3D targetAngle;
		Vector3D pos;
		Vector3D targetPos;
		CColor color;
		CColor targetColor;
		float txtAngle;
		float txtTargetAngle;
		Vector3D txtPos;
		Vector3D txtTargetPos;
		u8 txtColor;// actually is title alpha (color.a)
		u8 txtTargetColor;// title alpha (255 = full show, 0 = no show)
		CText title;
		CColor shadowColor;
		CColor targetShadowColor;
		float focus;// 1 = its own colours, 0 = the theme's
		float targetFocus;
		// 
		CCover(void);
	};
	enum CLRet { CL_OK, CL_ERROR, CL_NOMEM, CL_READFAIL };// CL_READFAIL: the card failed to read, try again later
private:
	bool _loadDefCovers(const string &imgsDir);
	Mtx44 m_projMtx;
	Mtx m_viewMtx;
	Vector3D m_cameraPos;
	Vector3D m_cameraAim;
	Vector3D m_targetCameraPos;
	Vector3D m_targetCameraAim;
	std::vector<CItem> m_items;
	CCover *m_covers;
	int m_delay;
	int m_minDelay;
	int m_jump;
	/* the quick scroll from one end of the flow to the other (see _startSweep): no more than
	   SWEEP_GAMES pass by, SWEEP_KEEP at each end and in a long flow some of those between */
	enum { SWEEP_GAMES = 15, SWEEP_KEEP = 5, SWEEP_BETWEEN = SWEEP_GAMES - 2 * SWEEP_KEEP };
	volatile u32 m_between[SWEEP_BETWEEN];// for the next one: loaded when an end is near
	int m_sweepBetween[SWEEP_BETWEEN];// in this one, in the order they pass
	volatile bool m_sweep;
	volatile int m_sweepTo;// the item it ends at
	int m_sweepFrom;
	int m_sweepDir;// 1 to the right, -1 to the left
	int m_sweepColumns;// how many columns pass
	int m_sweepDone;// how many have
	int m_sweepTime;// in frames
	int m_sweepLength;
	int m_sweepSound;// frames until the next flip sound
	float m_sweepBlend;// how close the covers are kept to their places, up to 1
	mutex_t m_mutex;
	volatile bool m_loadingCovers;
	volatile bool m_coverThrdBusy;
	volatile bool m_moved;
	//
	volatile bool m_renderTex;
	TexData *m_renderingTex;
	//
	bool m_selected;
	int m_tickCount;
	TexData m_flatLoadingTexture;
	TexData m_flatNoCoverTexture;
	TexData m_boxLoadingTexture;
	TexData m_boxNoCoverTexture;
	TexData m_dvdSkin;
	TexData m_dvdSkin_Red;
	TexData m_dvdSkin_Black;
	TexData m_dvdSkin_Yellow;
	TexData m_dvdSkin_GreenOne;
	TexData m_dvdSkin_GreenTwo;
	TexData m_dvdSkin_Clear;
	// Settings
	std::string m_pngLoadCover;
	std::string m_pngLoadCoverFlat;
	std::string m_pngNoCover;
	std::string m_pngNoCoverFlat;
	u32 m_numBufCovers;
	SFont m_font;
	bool m_ownFont;// the first one, from init: the others belong to the menu's theme
	CColor m_fontColor;
	/* the screen box (640x480 coordinates) the title is drawn in, fixed: one line, made smaller
	   to fit when it's too long; width 0 = off */
	float m_titleAreaX, m_titleAreaY, m_titleAreaW, m_titleAreaH;
	bool m_box;
	bool m_smallBox;
	bool m_useHQcover;
	bool m_dvdskin_loaded;
	bool m_defcovers_loaded;
	u32 m_range;
	u32 m_rows;
	u32 m_columns;
	SLayout m_loNormal;
	SLayout m_loSelected;
	int m_mouse[WPAD_MAX_WIIMOTES];
	bool m_hideCover;
	bool m_compressTextures;
	bool m_compressCache;
	std::string m_cachePath;
	bool m_deletePicsAfterCaching;
	bool m_mirrorBlur;
	float m_mirrorAlpha;
	bool m_tintOn;
	bool m_tintChanged;// the colours, since the copies were made
	bool m_tintSharedOld;// the shared textures were loaded since theirs were
	volatile u32 m_tintCount;// goes up when the colours change
	CColor m_tintColor[5];// dark, mid, light, complement, pop
	u16 *m_tintMap;// every RGB565 colour in the theme's colours
	enum { TINT_SHARED = 11 };
	TexData m_tintShared[TINT_SHARED];// of the skins, and the loading and missing covers
	enum CoverTint { TINT_NONE, TINT_FULL, TINT_MIX };
	bool m_tevMix;// the TEV is set up to mix two textures
	float m_txtMirrorAlpha;
	float m_shadowScale;
	float m_shadowX;
	float m_shadowY;
	TexData m_effectTex;
	u32 m_blurRadius;
	float m_blurFactor;
	Vector3D m_flipCoverPos;
	Vector3D m_flipCoverAngle;
	Vector3D m_flipCoverScale;
	u8 sndCopyNum;
	GuiSound *m_flipSound;
	GuiSound *m_hoverSound;
	GuiSound *m_selectSound;
	GuiSound *m_cancelSound;
	u8 m_soundVolume;
	float m_lodBias;
	u8 m_aniso;
	bool m_edgeLOD;
	Sorting m_sorting;
	//thread stack
	static u8 coverThreadStack[32768];
	static const u32 coverThreadStackSize;
private:
	void _draw(DrawMode dm = CFDR_NORMAL, bool mirror = false, bool blend = true);
	void _effectBg(const TexData * &tex);
	void _effectBlur(bool vertical);
	bool _effectVisible(void);
	void _drawMirrorZ(void);
	void _drawTitle(int i, bool mirror, bool rectangle);
	void _drawTitles2D(void);
	void _titleFrame(CCover &cvr, float width, u16 style, bool ignoreNewlines, bool instant);
	void _drawCover(int i, bool mirror, CCoverFlow::DrawMode dm);
	bool _coverInFront(const CCover &a, const CCover &b, const Vector3D &eye) const;
	void _drawRow(bool mirror, CCoverFlow::DrawMode dm, const Vector3D &eye);
	void _coverTev(bool mix);
	CoverTint _setCoverColor(int i, const CColor &color);
	void _setCoverTexture(const TexData *tex, int item, CoverTint tint, bool mirror);
	const TexData *_sharedTexture(int k) const;
	void _tintRGB(u8 *rgb) const;
	TexData _tintedCopy(const TexData &src);
	void _tintSharedTextures(void);
	void _drawCoverFlat(int i, bool mirror, CCoverFlow::DrawMode dm);
	void _drawCoverBox(int i, bool mirror, CCoverFlow::DrawMode dm);
	void _updateTarget(int i, bool instant = false);
	void _updateAllTargets(bool instant = false);
	void _loadCover(int i, int item, bool title = true);
	void _loadCoverTexture(int i);
	void _coverTick(int i);
	void _unselect(void);
	Vector3D _cameraMoves(void) { return _cameraMoves(m_selected ? m_loSelected : m_loNormal); }
	Vector3D _cameraMoves(const SLayout &lo);
	Vector3D _coverMovesA(void);
	Vector3D _coverMovesP(void);
	const TexData *_coverTexture(int i);
	u8 _fadeAlpha(u8 a, int i) const { return (u8)(((u32)a * m_items[m_covers[i].index].fade) / 0xFF); }// cover slot i's fade-in
	void _left(int repeatDelay, u32 step);
	void _right(int repeatDelay, u32 step);
	void _jump(void);
	void _step(int dir, u32 step);
	void _page(int dir);
	void _startSweep(int to);
	void _sweepTick(void);
	int _sweepItem(int q) const;
	void _sweepCovers(void);
	void _pickBetween(void);
	bool _isBetween(u32 item) const;
	bool _inLine(int i) const { return m_covers[i].line >= 0 && m_covers[i].line < (int)m_items.size(); }
	void _completeJump(void);
	void _setJump(int j);
	void _loadAllCovers(int i);
	static bool _calcTexLQLOD(TexData &tex);
	void _dropHQLOD(int i);
	CLRet _loadCoverTex(u32 i, bool box, bool hq, bool blankBoxCover);
	bool _invisibleCover(u32 x, u32 y);
	void _instantTarget(int i);
	void _transposeCover(CCover* &dst, u32 rows, u32 columns, int pos);

	void _stopSound(GuiSound * &snd);
	void _playSound(GuiSound * &snd);

	static bool _sortByPlayCount(CItem item1, CItem item2);
	static bool _sortByLastPlayed(CItem item1, CItem item2);
	static bool _sortByGameID(CItem item1, CItem item2);
	static bool _sortByAlpha(CItem item1, CItem item2);
	static bool _sortByPlayers(CItem item1, CItem item2);
	static bool _sortByWifiPlayers(CItem item1, CItem item2);
	static bool _sortByBtnNumbers(CItem item1, CItem item2);
	static bool _sortByYear(CItem item1, CItem item2);

private:
	static void * _coverLoader(void *obj);
	static float _step(float cur, float tgt, float spd);
private:
	CCoverFlow(const CCoverFlow &);
	CCoverFlow &operator=(const CCoverFlow &);
};

extern CCoverFlow CoverFlow;

#endif // !defined(__COVERFLOW_HPP)
