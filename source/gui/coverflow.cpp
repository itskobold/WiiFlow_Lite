
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <algorithm>
#include <new>
#include <zlib.h>
#include <errno.h>
#include <cwctype>
#include <sys/stat.h>
#include "coverflow.hpp"
#include "list/TitleDB.hpp"

/* The sort keys of the items, by CItem::sortIdx. Static because the sort functions are. */
static std::vector<std::string> s_sortKeys;
#include "pngu.h"
#include "boxmesh.hpp"
#include "lockMutex.hpp"
#include "fonts.h"
#include "types.h"
#include "gui/fmt.h"
#include "gecko/gecko.hpp"
#include "menu/menu.hpp"
#include "plugin/plugin.hpp"
#include "memory/mem2.hpp"
#include "fileOps/fileOps.h"
#include "wstringEx/wstringEx.hpp"

static const int black_len = 16;
static const char* black[black_len] = {"RZZJEL","RZNJ01","SEKJ99","SX3J01","SX3P01","R5WJA4","RUYJ99","S3HJ08","SJBJ01","CKBE88","CCPE01","SMMP01","MDUE01","SL2J01","APR","AFR"};

static const int red_len = 2;
static const char* red[red_len] = {"SMN","HBW"};

static const int yellow_len = 2;
static const char* yellow[yellow_len] = {"SIIE8P","SIIP8P"};

static const int greenOne_len = 1;
static const char* greenOne[greenOne_len] = {"SF8J01"};

static const int greenTwo_len = 1;
static const char* greenTwo[greenTwo_len] = {"PDUE01"};

#include <ogc/lwp_watchdog.h>// gettick

static lwp_t coverLoaderThread = LWP_THREAD_NULL;

static inline int loopNum(int i, int s)
{
	return i < 0 ? (s - (-i % s)) % s : i % s;
}

CCoverFlow CoverFlow;

u8 CCoverFlow::coverThreadStack[32768] ATTRIBUTE_ALIGN(32);
const u32 CCoverFlow::coverThreadStackSize = 32768;

CCoverFlow::CCover::CCover(void)
{
	index = 0;
	line = -1;
	txtAngle = 0.f;
	txtTargetAngle = 0.f;
	txtColor = 0;
	txtTargetColor = 0;
	color = 0x00FFFFFF;
	targetColor = 0xFFFFFFFF;
	shadowColor = 0x00000000;
	targetShadowColor = 0x00000000;
	focus = 0.f;
	targetFocus = 0.f;
	scale = Vector3D(1.f, 1.f, 1.f);
	targetScale = Vector3D(1.f, 1.f, 1.f);
}

CCoverFlow::CItem::CItem(dir_discHdr *itemHdr, int playcount, unsigned int lastPlayed, u32 sortIdx) :
	hdr(itemHdr),
	sortIdx(sortIdx),
	boxRotation(0),
	playcount(playcount),
	lastPlayed(lastPlayed),
	boxTexture(false),
	state(STATE_Loading),
	fade(0)
{

}

static inline wchar_t upperCaseWChar(wchar_t c)
{
	return c >= L'a' && c <= L'z' ? c & 0x00DF : c;
}

float m_normal_speed;
float m_selected_speed;

CCoverFlow::CCoverFlow(void)
{
	m_loNormal.camera = Vector3D(0.f, 1.5f, 5.f);
	m_loNormal.cameraAim = Vector3D(0.f, 0.f, -1.f);
	m_loNormal.leftScale = Vector3D(1.f, 1.f, 1.f);
	m_loNormal.rightScale = Vector3D(1.f, 1.f, 1.f);
	m_loNormal.centerScale = Vector3D(1.f, 1.f, 1.f);
	m_loNormal.rowCenterScale = Vector3D(1.f, 1.f, 1.f);
	m_loNormal.leftPos = Vector3D(-1.6f, 0.f, 0.f);
	m_loNormal.rightPos = Vector3D(1.6f, 0.f, 0.f);
	m_loNormal.centerPos = Vector3D(0.f, 0.f, 1.f);
	m_loNormal.rowCenterPos = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.leftAngle = Vector3D(0.f, 70.f, 0.f);
	m_loNormal.rightAngle = Vector3D(0.f, -70.f, 0.f);
	m_loNormal.centerAngle = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.rowCenterAngle = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.leftSpacer = Vector3D(-0.35f, 0.f, 0.f);
	m_loNormal.rightSpacer = Vector3D(0.35f, 0.f, 0.f);
	m_loNormal.leftDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.rightDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.txtLeftAngle = -55.f;
	m_loNormal.txtRightAngle = 55.f;
	m_loNormal.txtCenterAngle = 0.f;
	m_loNormal.txtLeftPos = Vector3D(-4.f, 0.f, 1.3f);
	m_loNormal.txtRightPos = Vector3D(4.f, 0.f, 1.3f);
	m_loNormal.txtCenterPos = Vector3D(0.f, 0.f, 2.6f);
	m_loNormal.txtSideWidth = 500.f;
	m_loNormal.txtCenterWidth = 500.f;
	m_loNormal.txtSideStyle = FTGX_ALIGN_BOTTOM | FTGX_JUSTIFY_CENTER;
	m_loNormal.txtCenterStyle = FTGX_ALIGN_BOTTOM | FTGX_JUSTIFY_CENTER;
	m_loNormal.endColor = CColor(0x3FFFFFFF);
	m_loNormal.begColor = CColor(0xCFFFFFFF);
	m_loNormal.mouseOffColor = CColor(0xFF00FF00);
	m_loNormal.shadowColorCenter = CColor(0x00000000);
	m_loNormal.shadowColorEnd = CColor(0x00000000);
	m_loNormal.shadowColorBeg = CColor(0x00000000);
	m_loNormal.shadowColorOff = CColor(0x00000000);
	m_loNormal.topSpacer = Vector3D(0.f, 2.f, 0.f);
	m_loNormal.bottomSpacer = Vector3D(0.f, -2.f, 0.f);
	m_loNormal.topDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.bottomDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.topAngle = Vector3D(0.f, 0.f, 0.f);
	m_loNormal.bottomAngle = Vector3D(0.f, 0.f, 0.f);
	// 
	m_loSelected.camera = Vector3D(0.f, 1.5f, 5.f);
	m_loSelected.cameraAim = Vector3D(0.f, 0.f, -1.f);
	m_loSelected.leftScale = Vector3D(1.f, 1.f, 1.f);
	m_loSelected.rightScale = Vector3D(1.f, 1.f, 1.f);
	m_loSelected.centerScale = Vector3D(1.f, 1.f, 1.f);
	m_loSelected.rowCenterScale = Vector3D(1.f, 1.f, 1.f);
	m_loSelected.leftPos = Vector3D(-4.6f, 2.f, 0.f);
	m_loSelected.rightPos = Vector3D(4.6f, 2.f, 0.f);
	m_loSelected.centerPos = Vector3D(-0.6f, 0.f, 2.6f);
	m_loSelected.rowCenterPos = Vector3D(0.f, 0.f, 0.f);
	m_loSelected.leftAngle = Vector3D(-45.f, 90.f, 0.f);
	m_loSelected.rightAngle = Vector3D(-45.f, -90.f, 0.f);
	m_loSelected.centerAngle = Vector3D(0.f, 380.f, 0.f);
	m_loSelected.rowCenterAngle = Vector3D(0.f, 0.f, 0.f);
	m_loSelected.leftSpacer = Vector3D(-0.35f, 0.f, 0.f);
	m_loSelected.rightSpacer = Vector3D(0.35f, 0.f, 0.f);
	m_loSelected.leftDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loSelected.rightDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loSelected.txtLeftAngle = -55.f;
	m_loSelected.txtRightAngle = 55.f;
	m_loSelected.txtCenterAngle = 0.f;
	m_loSelected.txtLeftPos = Vector3D(-4.35f, 0.f, 1.3f);
	m_loSelected.txtRightPos = Vector3D(4.35f, 0.f, 1.3f);
	m_loSelected.txtCenterPos = Vector3D(2.3f, 1.8f, 1.f);
	m_loSelected.txtSideWidth = 500.f;
	m_loSelected.txtCenterWidth =  310.f;
	m_loSelected.txtSideStyle = FTGX_ALIGN_BOTTOM | FTGX_JUSTIFY_CENTER;
	m_loSelected.txtCenterStyle = FTGX_ALIGN_TOP | FTGX_JUSTIFY_RIGHT;
	m_loSelected.endColor = CColor(0x3FFFFFFF);
	m_loSelected.begColor = CColor(0xCFFFFFFF);
	m_loSelected.mouseOffColor = CColor(0xFF00FF00);
	m_loSelected.shadowColorCenter = CColor(0x00000000);
	m_loSelected.shadowColorEnd = CColor(0x00000000);
	m_loSelected.shadowColorBeg = CColor(0x00000000);
	m_loSelected.shadowColorOff = CColor(0x00000000);
	m_loSelected.topSpacer = Vector3D(0.f, 2.f, 0.f);
	m_loSelected.bottomSpacer = Vector3D(0.f, -2.f, 0.f);
	m_loSelected.topDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loSelected.bottomDeltaAngle = Vector3D(0.f, 0.f, 0.f);
	m_loSelected.topAngle = Vector3D(0.f, 0.f, 0.f);
	m_loSelected.bottomAngle = Vector3D(0.f, 0.f, 0.f);
	// 
	m_mirrorAlpha = 0.2f;
	m_txtMirrorAlpha = 0.2f;
	m_tintOn = false;
	m_tintChanged = false;
	m_tintSharedOld = false;
	m_tintCount = 0;
	m_tintMap = NULL;
	m_tevMix = false;
	m_delay = 0;
	/* frames per cover while scrolling: half the speed it was (5), so the covers' textures can
	   come off the SD card in time */
	m_minDelay = 10;
	m_jump = 0;
	m_sweep = false;
	m_mutex = 0;
	m_dvdskin_loaded = false;
	m_defcovers_loaded = false;
	m_ownFont = false;
	m_loadingCovers = false;
	m_coverThrdBusy = false;
	m_renderTex = false;
	m_renderingTex = NULL;
	m_moved = false;
	m_selected = false;
	m_hideCover = false;
	m_tickCount = 0;
	m_blurRadius = 3;
	m_blurFactor = 1.f;
	// 
	m_mirrorBlur = false;
	m_effectTex.width = 96;
	m_effectTex.height = 72;
	m_effectTex.format = GX_TF_RGBA8;
	m_shadowScale = 1.f;
	m_shadowX = 0.f;
	m_shadowY = 0.f;
	m_flipCoverPos = Vector3D(0.f, 0.f, 0.f);
	m_flipCoverAngle = Vector3D(0.f, 180.f, 0.f);
	m_flipCoverScale = Vector3D(1.f, 1.f, 1.f);
	// Settings
	m_lodBias = -0.3f;
	m_aniso = GX_ANISO_1;
	m_edgeLOD = false;
	m_numBufCovers = 20;
	m_compressTextures = true;
	m_compressCache = false;
	m_deletePicsAfterCaching = false;
	m_box = true;
	m_smallBox = false;
	m_useHQcover = false;
	m_rows = 1;
	m_columns = 11;
	m_range = m_rows * m_columns;
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		m_mouse[chan] = -1;
	sndCopyNum = 0;
	m_soundVolume = 0xFF;
	m_sorting = SORT_ALPHA;
	m_normal_speed = 0.1f;
	m_selected_speed = 0.07f;
	// 
	m_flipSound = NULL;
	m_hoverSound = NULL;
	m_selectSound = NULL;
	m_cancelSound = NULL;
	//
	m_covers = NULL;
	LWP_MutexInit(&m_mutex, 0);
}

bool CCoverFlow::init(const u8 *font, const u32 font_size, bool vid_50hz)
{
	// Load font
	m_font.fromBuffer(font, font_size, TITLEFONT);
	m_ownFont = true;
	m_fontColor = CColor(0xFFFFFFFF);
	m_titleAreaX = m_titleAreaY = m_titleAreaW = m_titleAreaH = 0.f;

	if(vid_50hz)
	{
		gprintf("WiiFlow is in 50hz mode\n");
		m_normal_speed = 0.12f;
		m_selected_speed = 0.084f;
		m_minDelay = 8;
	}

	if (CONF_GetAspectRatio() == CONF_ASPECT_16_9)
		guPerspective(m_projMtx, 45, 16.f / 9.f, .1f, 300.f);
	else
		guPerspective(m_projMtx, RadToDeg(2.f * atan(tan(DegToRad(45 / 2)) / (4.f / 3.f) * (16.f / 9.f))), 4.f / 3.f, .1f, 300.f);
	return true;
}

void CCoverFlow::simulateOtherScreenFormat(bool s)
{
	if ((CONF_GetAspectRatio() == CONF_ASPECT_16_9) != s)
		guPerspective(m_projMtx, 45, 16.f / 9.f, .1f, 300.f);
	else
		guPerspective(m_projMtx, RadToDeg(2.f * atan(tan(DegToRad(45 / 2)) / (4.f / 3.f) * (16.f / 9.f))), 4.f / 3.f, .1f, 300.f);
}

CCoverFlow::~CCoverFlow(void)
{
	shutdown();
	LWP_MutexDestroy(m_mutex);
}

void CCoverFlow::setCachePath(const char *path)
{
	m_cachePath = path;
}

void CCoverFlow::setTextureQuality(float lodBias, int aniso, bool edgeLOD)
{
	m_lodBias = min(max(-3.f, lodBias), 1.f);
	switch (aniso)
	{
		case 1:
			m_aniso = GX_ANISO_2;
			break;
		case 2:
			m_aniso = GX_ANISO_4;
			break;
		default:
			m_aniso = GX_ANISO_1;
	}
	m_edgeLOD = edgeLOD;
}

void CCoverFlow::setBoxMode(bool box)
{
	m_box = box;
}

void CCoverFlow::setSmallBoxMode(bool smallBox)
{
	m_smallBox = smallBox;
}

void CCoverFlow::setHQcover(bool HQ)
{
	m_useHQcover = HQ;
}

void CCoverFlow::setBufferSize(u32 numCovers)
{
	if(m_covers != NULL) return;
	m_numBufCovers = min(max(4ul, numCovers / 2ul), 40ul);//8 to 80 
}

void CCoverFlow::setTextures(const string &loadingPic, const string &loadingPicFlat, const string &noCoverPic, const string &noCoverPicFlat)
{
	if (m_covers != NULL) return;
	m_pngLoadCover = loadingPic;
	m_pngLoadCoverFlat = loadingPicFlat;
	m_pngNoCover = noCoverPic;
	m_pngNoCoverFlat = noCoverPicFlat;
}

void CCoverFlow::setTitleArea(int x, int y, int width, int height)
{
	LockMutex lock(m_mutex);
	bool on = width > 0 && height > 0;
	m_titleAreaX = (float)x;
	m_titleAreaY = (float)y;
	m_titleAreaW = on ? (float)width : 0.f;
	m_titleAreaH = on ? (float)height : 0.f;
	if (m_covers != NULL)
		_updateAllTargets(true);// the titles' layout
}

/* lays out a cover's title: in the title area, always one centred line */
void CCoverFlow::_titleFrame(CCover &cvr, float width, u16 style, bool ignoreNewlines, bool instant)
{
	if (m_titleAreaW > 0.f)
		cvr.title.setFrame(100000.f, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, true, true);
	else
		cvr.title.setFrame(width, style, ignoreNewlines, instant);
}

void CCoverFlow::setFont(const SFont &font, const CColor &color)
{
	if(m_ownFont)
		m_font.ClearData();
	m_ownFont = false;
	m_font = font;
	m_fontColor = color;
	if (m_covers != NULL)
	{
		for (u32 i = 0; i < m_range; ++i)
			_loadCover(i, m_covers[i].line);
		_updateAllTargets();
	}
}

void CCoverFlow::_transposeCover(CCover* &dst, u32 rows, u32 columns, int pos)
{
	int i = pos - (int)(rows * columns / 2);
	int j = rows >= 3 ? abs(i) - ((abs(i) + (int)rows / 2) / (int)rows) * 2 : abs(i);
	if (m_rows >= 3)
		j += ((j + ((int)m_rows - 2) / 2) / ((int)m_rows - 2)) * 2;
	int k = m_range / 2 + (i < 0 ? -j : j);
	if ((u32)k < m_range)
		dst[pos] = m_covers[k];
}

void CCoverFlow::setRange(u32 rows, u32 columns)
{
	rows = rows < 3ul ? 1ul : min(rows | 1ul, 9ul) + 2ul;
	columns = min(max(3ul, columns | 1ul), 21ul) + 2ul;
	u32 range = rows * columns;
	if (rows == m_rows && columns == m_columns && range == m_range)
		return;
	if (m_covers != NULL)
	{
		stopCoverLoader();
		MEM2_free(m_covers);
		CCover *tmpCovers = (CCover*)MEM2_alloc(sizeof(CCover) * range);
		for(size_t i = 0; i < range; ++i)
		{
			// does not allocate memory -- calls: operator new (sizeof(CCover), tmpCovers+i)
			// only constructs an object at tmpCovers+i
			// delete is not needed
			// this is the same as CCover tmpCovers[range] except the objects memory address is specified and won't go out of scope
			tmpCovers[i] = *(new (tmpCovers+i) CCover);
		}
		if (rows >= 3)
			for (u32 x = 0; x < columns; ++x)
				for (u32 y = 1; y < rows - 1; ++y)
					_transposeCover(tmpCovers, rows, columns, x * rows + y);
		else
			for (u32 x = 0; x < range; ++x)
				_transposeCover(tmpCovers, rows, columns, x);
		m_rows = rows;
		m_columns = columns;
		m_range = range;
		m_covers = tmpCovers;
		_loadAllCovers(m_covers[m_range / 2].index);
		_updateAllTargets();
		startCoverLoader();
	}
	else
	{
		m_rows = rows;
		m_columns = columns;
		m_range = range;
	}
}

void CCoverFlow::setCameraPos(bool selected, const Vector3D &pos, const Vector3D &aim)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.camera = pos;
	lo.cameraAim = aim;
}

void CCoverFlow::setCameraOsc(bool selected, const Vector3D &speed, const Vector3D &amp)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.cameraOscSpeed = speed;
	lo.cameraOscAmp = amp;
}

void CCoverFlow::setCoverScale(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center, const Vector3D &rowCenter)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.leftScale = left;
	lo.rightScale = right;
	lo.centerScale = center;
	lo.rowCenterScale = rowCenter;
}

void CCoverFlow::setCoverPos(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center, const Vector3D &rowCenter)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.leftPos = left;
	lo.rightPos = right;
	lo.centerPos = center;
	lo.rowCenterPos = rowCenter;
}

void CCoverFlow::setCoverAngleOsc(bool selected, const Vector3D &speed, const Vector3D &amp)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.coverOscASpeed = speed;
	lo.coverOscAAmp = amp;
}

void CCoverFlow::setCoverPosOsc(bool selected, const Vector3D &speed, const Vector3D &amp)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.coverOscPSpeed = speed;
	lo.coverOscPAmp = amp;
}

void CCoverFlow::setSpacers(bool selected, const Vector3D &left, const Vector3D &right)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.leftSpacer = left;
	lo.rightSpacer = right;
}

void CCoverFlow::setDeltaAngles(bool selected, const Vector3D &left, const Vector3D &right)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.leftDeltaAngle = left;
	lo.rightDeltaAngle = right;
}

void CCoverFlow::setAngles(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center, const Vector3D &rowCenter)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.leftAngle = left;
	lo.rightAngle = right;
	lo.centerAngle = center;
	lo.rowCenterAngle = rowCenter;
}

void CCoverFlow::setTitleAngles(bool selected, float left, float right, float center)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.txtLeftAngle = left;
	lo.txtRightAngle = right;
	lo.txtCenterAngle = center;
}

void CCoverFlow::setTitlePos(bool selected, const Vector3D &left, const Vector3D &right, const Vector3D &center)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.txtLeftPos = left;
	lo.txtRightPos= right;
	lo.txtCenterPos= center;
}

void CCoverFlow::setTitleWidth(bool selected, float side, float center)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.txtSideWidth = side;
	lo.txtCenterWidth= center;
}

void CCoverFlow::setTitleStyle(bool selected, u16 side, u16 center)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;
	lo.txtSideStyle = side;
	lo.txtCenterStyle = center;
}

void CCoverFlow::setColors(bool selected, const CColor &begColor, const CColor &endColor, const CColor &offColor)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;

	lo.begColor = begColor;
	lo.endColor = endColor;
	lo.mouseOffColor = offColor;
}

void CCoverFlow::setMirrorAlpha(float cover, float title)
{
	m_mirrorAlpha = cover;
	m_txtMirrorAlpha = title;
}

void CCoverFlow::setMirrorBlur(bool blur)
{
	m_mirrorBlur = blur;
}

void CCoverFlow::setTint(const CColor &dark, const CColor &mid, const CColor &light, const CColor &complement, const CColor &pop)
{
	const CColor c[5] = { dark, mid, light, complement, pop };
	LockMutex lock(m_mutex);
	for (u8 k = 0; k < 5; ++k)
	{
		if (c[k].r != m_tintColor[k].r || c[k].g != m_tintColor[k].g || c[k].b != m_tintColor[k].b)
			m_tintChanged = true;
		m_tintColor[k] = c[k];
	}
}

/* The covers are recoloured once, when they load (_tintedCopy), and not while they're drawn: the
   graphics chip would need eight passes over every pixel for it. */
void CCoverFlow::setTint(bool enable)
{
	LockMutex lock(m_mutex);
	if (enable == m_tintOn && !(enable && m_tintChanged))
		return;
	if (enable && m_tintMap == NULL)
	{
		m_tintMap = (u16*)MEM2_alloc(0x10000 * sizeof(u16));
		if (m_tintMap == NULL)
			return;
		m_tintChanged = true;
	}
	m_tintOn = enable;
	m_tintCount = m_tintCount + 1;
	if (enable && m_tintChanged)
	{
		for (u32 v = 0; v < 0x10000; ++v)
		{
			u8 c[3] = { (u8)((v >> 11) * 255 / 31), (u8)((v >> 5 & 0x3F) * 255 / 63), (u8)((v & 0x1F) * 255 / 31) };
			_tintRGB(c);
			m_tintMap[v] = (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3;
		}
		m_tintChanged = false;
	}
	for (u32 i = 0; i < m_items.size(); ++i)
	{
		TexHandle.Cleanup(m_items[i].tint);
		m_items[i].tint = _tintedCopy(m_items[i].texture);
	}
	_tintSharedTextures();
}

static inline u8 mixByte(u32 a, u32 b, u32 t)
{
	return (a * (255 - t) + b * t) / 255;
}

/* a colour in the theme's: its brightness picks one between dark, mid and light; the greener than
   blue it is the more it becomes complement, the redder than green the more pop */
void CCoverFlow::_tintRGB(u8 *rgb) const
{
	const int r = rgb[0], g = rgb[1], b = rgb[2];
	const int y = (r * 84 + g * 140 + b * 32) >> 8;
	const CColor *c = m_tintColor;
	const u32 light = max(2 * y - 255, 0);
	const u32 mid = min(2 * y, 255);
	const u32 complement = min(max(2 * (g - b), 0), 255);
	const u32 pop = min(max(2 * (r - g), 0), 255);
	rgb[0] = mixByte(mixByte(mixByte(mixByte(c[0].r, c[1].r, mid), c[2].r, light), c[3].r, complement), c[4].r, pop);
	rgb[1] = mixByte(mixByte(mixByte(mixByte(c[0].g, c[1].g, mid), c[2].g, light), c[3].g, complement), c[4].g, pop);
	rgb[2] = mixByte(mixByte(mixByte(mixByte(c[0].b, c[1].b, mid), c[2].b, light), c[3].b, complement), c[4].b, pop);
}

/* A copy of a cover's texture in the theme's colours, at the size the covers around the one in
   focus are kept in. No data when the colours are off, or there's no memory: it's then drawn in its
   own. The cover loader's thread uses this too. */
TexData CCoverFlow::_tintedCopy(const TexData &src)
{
	TexData tex;
	if (!m_tintOn || src.data == NULL || (src.format != GX_TF_CMPR && src.format != GX_TF_RGB565 && src.format != GX_TF_RGBA8))
		return tex;
	tex.format = src.format;
	tex.width = src.width;
	tex.height = src.height;
	tex.maxLOD = src.maxLOD;
	_calcTexLQLOD(tex);
	const u32 srcLen = fixGX_GetTexBufferSize(src.width, src.height, src.format, src.maxLOD > 0 ? GX_TRUE : GX_FALSE, src.maxLOD);
	const u32 len = fixGX_GetTexBufferSize(tex.width, tex.height, tex.format, tex.maxLOD > 0 ? GX_TRUE : GX_FALSE, tex.maxLOD);
	tex.data = (u8*)MEM2_alloc(len);
	if (tex.data == NULL)
		return tex;
	tex.dataSize = len;
	const u8 *s = src.data + (srcLen - len);
	if (tex.format == GX_TF_CMPR)
	{
		/* blocks of 4x4 pixels: two colours, and for each pixel which one of them, or of the
		   colours between. The order of the two says if there are two between (first above
		   second), or one and transparent, so it has to stay what it was. */
		const u16 *in = (const u16*)s;
		u16 *out = (u16*)tex.data;
		for (u32 n = len / 8; n > 0; --n, in += 4, out += 4)
		{
			u16 a = m_tintMap[in[0]], b = m_tintMap[in[1]];
			u32 pixels = *(const u32*)(in + 2);
			if (in[0] > in[1])
			{
				if (a == b)
					pixels = 0;
				else if (a < b)
				{
					std::swap(a, b);
					pixels ^= 0x55555555;
				}
			}
			else if (a > b)
			{
				std::swap(a, b);
				pixels ^= ~(pixels >> 1) & 0x55555555;// the one between and transparent stay
			}
			out[0] = a;
			out[1] = b;
			*(u32*)(out + 2) = pixels;
		}
	}
	else if (tex.format == GX_TF_RGB565)
	{
		for (u32 k = 0; k < len / 2; ++k)
			((u16*)tex.data)[k] = m_tintMap[((const u16*)s)[k]];
	}
	else
	{
		/* 4x4 pixel tiles of 64 bytes: 16 alpha-red pairs, then 16 green-blue pairs */
		for (u32 t = 0; t + 64 <= len; t += 64)
			for (u32 k = t; k < t + 32; k += 2)
			{
				u8 rgb[3] = { s[k + 1], s[k + 32], s[k + 33] };
				_tintRGB(rgb);
				tex.data[k] = s[k];
				tex.data[k + 1] = rgb[0];
				tex.data[k + 32] = rgb[1];
				tex.data[k + 33] = rgb[2];
			}
	}
	DCFlushRange(tex.data, len);
	return tex;
}

const TexData *CCoverFlow::_sharedTexture(int k) const
{
	const TexData *t[TINT_SHARED] = { &m_dvdSkin, &m_dvdSkin_Red, &m_dvdSkin_Black, &m_dvdSkin_Yellow, &m_dvdSkin_GreenOne, &m_dvdSkin_GreenTwo,
		&m_dvdSkin_Clear, &m_boxLoadingTexture, &m_boxNoCoverTexture, &m_flatLoadingTexture, &m_flatNoCoverTexture };
	return t[k];
}

void CCoverFlow::_tintSharedTextures(void)
{
	m_tintSharedOld = false;
	for (int k = 0; k < TINT_SHARED; ++k)
	{
		TexHandle.Cleanup(m_tintShared[k]);
		m_tintShared[k] = _tintedCopy(*_sharedTexture(k));
	}
}

void CCoverFlow::setShadowColors(bool selected, const CColor &centerColor, const CColor &begColor, const CColor &endColor, const CColor &offColor)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;

	lo.shadowColorCenter = centerColor;
	lo.shadowColorBeg = begColor;
	lo.shadowColorEnd = endColor;
	lo.shadowColorOff = offColor;
}

void CCoverFlow::setShadowPos(float scale, float x, float y)
{
	m_shadowScale = scale;
	m_shadowX = x;
	m_shadowY = y;
}

void CCoverFlow::setRowSpacers(bool selected, const Vector3D &top, const Vector3D &bottom)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;

	lo.topSpacer = top;
	lo.bottomSpacer = bottom;
}

void CCoverFlow::setRowDeltaAngles(bool selected, const Vector3D &top, const Vector3D &bottom)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;

	lo.topDeltaAngle = top;
	lo.bottomDeltaAngle = bottom;
}

void CCoverFlow::setRowAngles(bool selected, const Vector3D &top, const Vector3D &bottom)
{
	SLayout &lo = selected ? m_loSelected : m_loNormal;

	lo.topAngle = top;
	lo.bottomAngle = bottom;
}

void CCoverFlow::setCoverFlipping(const Vector3D &pos, const Vector3D &angle, const Vector3D &scale)
{
	m_flipCoverPos = pos;
	m_flipCoverAngle = angle;
	m_flipCoverScale = scale;
}

void CCoverFlow::setCoverFlipPos(const Vector3D &pos)
{
	if(m_covers == NULL || !m_selected) return;
	LockMutex lock(m_mutex);
	m_covers[m_range / 2].targetPos = m_loSelected.centerPos + pos;
}

void CCoverFlow::setBlur(u32 blurResolution, u32 blurRadius, float blurFactor)
{
	static const struct { u32 x; u32 y; } blurRes[] = {
		{ 64, 48 }, { 96, 72 }, { 128, 96 }, { 192, 144 }
	};
	u32 i = min(max(0u, blurResolution), sizeof blurRes / sizeof blurRes[0] - 1u);
	m_effectTex.width = blurRes[i].x;
	m_effectTex.height = blurRes[i].y;
	if(m_effectTex.data != NULL)
	{
		free(m_effectTex.data);
		m_effectTex.data = NULL;
	}
	m_blurRadius = min(max(1u, blurRadius), 3u);
	m_blurFactor = min(max(1.f, blurFactor), 2.f);
}

void CCoverFlow::setSorting(Sorting sorting)
{
	m_sorting = sorting;
}

void CCoverFlow::setSounds(GuiSound *flipSound, GuiSound *hoverSound, GuiSound *selectSound, GuiSound *cancelSound)
{
	//for(u8 i = 0; i < 4; i++)
	m_flipSound = flipSound;
	m_hoverSound = hoverSound;
	m_selectSound = selectSound;
	m_cancelSound = cancelSound;
}

void CCoverFlow::setSoundVolume(u8 vol)
{
	m_soundVolume = vol;
}

void CCoverFlow::_stopSound(GuiSound * &snd)
{
	if(snd == NULL) return;
	snd->Stop();
}

void CCoverFlow::_playSound(GuiSound * &snd)
{
	if(snd == NULL) return;
	snd->Play(m_soundVolume);
}

void CCoverFlow::stopSound(void)
{
	//for(u8 i = 0; i < 4; i++)
	_stopSound(m_flipSound);
	_stopSound(m_hoverSound);
	_stopSound(m_selectSound);
	_stopSound(m_cancelSound);
}

void CCoverFlow::applySettings(void)
{
	if (m_covers == NULL) return;

	LockMutex lock(m_mutex);
	_updateAllTargets(true);
}

void CCoverFlow::stopCoverLoader(bool empty)
{
	m_loadingCovers = false;
	m_moved = true;
	if(coverLoaderThread != LWP_THREAD_NULL)
	{
		if(LWP_ThreadIsSuspended(coverLoaderThread))
			LWP_ResumeThread(coverLoaderThread);
		while(m_coverThrdBusy)
		{
			if(empty)// it may wait for this thread to draw a cover for it: that one is thrown away
				m_renderTex = false;
			usleep(50);
		}

		LWP_JoinThread(coverLoaderThread, NULL);
		coverLoaderThread = LWP_THREAD_NULL;
		if(empty)
		{
			for(u32 i = 0; i < m_items.size(); ++i)
			{
				TexHandle.Cleanup(m_items[i].texture);
				TexHandle.Cleanup(m_items[i].tint);
				m_items[i].state = STATE_Loading;
			}
		}
		//gprintf("Coverflow stopped!\n");
	}
}

void CCoverFlow::startCoverLoader(void)
{
	if(m_covers == NULL || coverLoaderThread != LWP_THREAD_NULL || m_loadingCovers)
		return;

	m_loadingCovers = true;
	m_moved = true;

	LWP_CreateThread(&coverLoaderThread, _coverLoader, this, coverThreadStack, coverThreadStackSize, 40);
	//gprintf("Coverflow started!\n");
}

void CCoverFlow::clear(void)
{
	stopCoverLoader(true);
	if(m_covers != NULL)
		MEM2_free(m_covers);
	m_covers = NULL;
	m_sweep = false;
	m_jump = 0;
	m_items.clear();
	s_sortKeys.clear();
	//vector<CItem>().swap(m_items);
}

void CCoverFlow::shutdown(void)
{
	gprintf("Cleanup Coverflow\n");
	TexHandle.Cleanup(m_dvdSkin);
	TexHandle.Cleanup(m_dvdSkin_Red);
	TexHandle.Cleanup(m_dvdSkin_Black);
	TexHandle.Cleanup(m_dvdSkin_Yellow);
	TexHandle.Cleanup(m_dvdSkin_GreenOne);
	TexHandle.Cleanup(m_dvdSkin_GreenTwo);
	TexHandle.Cleanup(m_dvdSkin_Clear);
	for(int k = 0; k < TINT_SHARED; ++k)
		TexHandle.Cleanup(m_tintShared[k]);
	clear();
	if(m_tintMap != NULL)
		MEM2_free(m_tintMap);
	m_tintMap = NULL;
	m_tintOn = false;

	/* the sounds belong to the menu's sound set */
	m_flipSound = NULL;
	m_hoverSound = NULL;
	m_selectSound = NULL;
	m_cancelSound = NULL;
	LWP_MutexDestroy(m_mutex);
}

void CCoverFlow::reserve(u32 capacity)
{
	m_items.reserve(capacity);
}

void CCoverFlow::addItem(dir_discHdr *hdr, int playcount, unsigned int lastPlayed, const std::string &sortKey, int boxRotation)
{
	if (m_covers != NULL) return;
	s_sortKeys.push_back(sortKey.empty() ? TitleDB::sortKey(hdr->title) : sortKey);
	m_items.push_back(CCoverFlow::CItem(hdr, playcount, lastPlayed, s_sortKeys.size() - 1));
	m_items.back().boxRotation = boxRotation;
}

// Draws a plane in the Z-Buffer only.
void CCoverFlow::_drawMirrorZ(void)
{
	GX_LoadPosMtxImm(m_viewMtx, GX_PNMTX0);
	// GX setup
	GX_SetNumChans(0);
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetNumTexGens(0);
	GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_DISABLE, GX_COLORNULL);
	GX_SetAlphaUpdate(GX_FALSE);
	GX_SetColorUpdate(GX_FALSE);
	GX_SetZMode(GX_ENABLE, GX_LEQUAL, GX_TRUE);
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	GX_Position3f32(-10000.f, 0.f, -10000.f);
	GX_Position3f32(10000.f, 0.f, -10000.f);
	GX_Position3f32(10000.f, 0.f, 10000.f);
	GX_Position3f32(-10000.f, 0.f, 10000.f);
	GX_End();
	GX_SetAlphaUpdate(GX_TRUE);
	GX_SetColorUpdate(GX_TRUE);
}

void CCoverFlow::_effectBg(const TexData * &tex)
{
	Mtx modelViewMtx;
	GXTexObj texObj;
	if(tex == NULL || tex->data == NULL)
		return;
	GX_ClearVtxDesc();
	GX_SetNumTevStages(1);
	GX_SetNumChans(0);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetNumTexGens(1);
	GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
	GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO);
	GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
	GX_SetBlendMode(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetAlphaUpdate(GX_TRUE);
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetZMode(GX_DISABLE, GX_ALWAYS, GX_FALSE);
	guMtxIdentity(modelViewMtx);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	GX_InitTexObj(&texObj, tex->data, tex->width, tex->height, tex->format, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_LoadTexObj(&texObj, GX_TEXMAP0);
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	GX_Position3f32(0.f, 0.f, 0.f);
	GX_TexCoord2f32(0.f, 0.f);
	GX_Position3f32(640.f, 0.f, 0.f);
	GX_TexCoord2f32(1.f, 0.f);
	GX_Position3f32(640.f, 480.f, 0.f);
	GX_TexCoord2f32(1.f, 1.f);
	GX_Position3f32(0.f, 480.f, 0.f);
	GX_TexCoord2f32(0.f, 1.f);
	GX_End();
}

void CCoverFlow::_effectBlur(bool vertical)
{
	int kSize = m_blurRadius * 2 + 1;
	GXTexObj texObj;
	Mtx mh1;
	Mtx mh2;
	Mtx mh3;
	Mtx mh4;
	Mtx mh5;
	Mtx mh6;
	Mtx modelViewMtx;
	float pixDist = m_blurFactor;
	float w = (float)m_effectTex.width;
	float h = (float)m_effectTex.height;
	float x = 0.f;
	float y = 0.f;
	CColor kGauss7(0xFF * 20 / 64, 0xFF * 15 / 64, 0xFF * 6 / 64, 0xFF * 1 / 64);
	CColor kGauss5(0xFF * 6 / 16, 0xFF * 4 / 16, 0xFF * 1 / 16, 0);
	CColor kGauss3(0xFF * 2 / 4, 0xFF * 1 / 4, 0, 0);
	CColor kBox(0xFF / kSize, 0xFF / kSize, 0xFF / kSize, 0xFF / kSize);
	Mtx44 projMtx;

	GX_SetScissor(0, 0, m_effectTex.width, m_effectTex.height);
	GX_SetPixelFmt(GX_PF_RGBA6_Z24, GX_ZC_LINEAR);
	GX_InvVtxCache();
	GX_InvalidateTexAll();
	GX_InitTexObj(&texObj, m_effectTex.data, m_effectTex.width, m_effectTex.height, m_effectTex.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_LoadTexObj(&texObj, GX_TEXMAP0);
	GX_SetNumTevStages(kSize);
	GX_SetNumTexGens(kSize);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
	guMtxIdentity(mh1);
	guMtxIdentity(mh2);
	guMtxIdentity(mh3);
	guMtxIdentity(mh4);
	guMtxIdentity(mh5);
	guMtxIdentity(mh6);
	if (vertical)
	{
		guMtxRowCol(mh1, 0, 3) = pixDist * -1.f / w;
		guMtxRowCol(mh2, 0, 3) = pixDist * 1.f / w;
		guMtxRowCol(mh3, 0, 3) = pixDist * -2.f / w;
		guMtxRowCol(mh4, 0, 3) = pixDist * 2.f / w;
		guMtxRowCol(mh5, 0, 3) = pixDist * -3.f / w;
		guMtxRowCol(mh6, 0, 3) = pixDist * 3.f / w;
	}
	else
	{
		guMtxRowCol(mh1, 1, 3) = pixDist * -1.f / h;
		guMtxRowCol(mh2, 1, 3) = pixDist * 1.f / h;
		guMtxRowCol(mh3, 1, 3) = pixDist * -2.f / h;
		guMtxRowCol(mh4, 1, 3) = pixDist * 2.f / h;
		guMtxRowCol(mh5, 1, 3) = pixDist * -3.f / h;
		guMtxRowCol(mh6, 1, 3) = pixDist * 3.f / h;
	}
	GX_LoadTexMtxImm(mh1, GX_TEXMTX1, GX_MTX2x4);
	GX_LoadTexMtxImm(mh2, GX_TEXMTX2, GX_MTX2x4);
	GX_LoadTexMtxImm(mh3, GX_TEXMTX3, GX_MTX2x4);
	GX_LoadTexMtxImm(mh4, GX_TEXMTX4, GX_MTX2x4);
	GX_LoadTexMtxImm(mh3, GX_TEXMTX5, GX_MTX2x4);
	GX_LoadTexMtxImm(mh4, GX_TEXMTX6, GX_MTX2x4);
	GX_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX1);
	GX_SetTexCoordGen(GX_TEXCOORD2, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX2);
	GX_SetTexCoordGen(GX_TEXCOORD3, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX3);
	GX_SetTexCoordGen(GX_TEXCOORD4, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX4);
	GX_SetTexCoordGen(GX_TEXCOORD5, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX5);
	GX_SetTexCoordGen(GX_TEXCOORD6, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX6);
	switch (m_blurRadius)
	{
		case 1:
			GX_SetTevKColor(GX_KCOLOR0, kGauss3);
			break;
		case 2:
			GX_SetTevKColor(GX_KCOLOR0, kGauss5);
			break;
		case 3:
			GX_SetTevKColor(GX_KCOLOR0, kGauss7);
			break;
		default:
			GX_SetTevKColor(GX_KCOLOR0, kBox);
	}
	GX_SetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K0_R);
	GX_SetTevKColorSel(GX_TEVSTAGE1, GX_TEV_KCSEL_K0_G);
	GX_SetTevKColorSel(GX_TEVSTAGE2, GX_TEV_KCSEL_K0_G);
	GX_SetTevKColorSel(GX_TEVSTAGE3, GX_TEV_KCSEL_K0_B);
	GX_SetTevKColorSel(GX_TEVSTAGE4, GX_TEV_KCSEL_K0_B);
	GX_SetTevKColorSel(GX_TEVSTAGE5, GX_TEV_KCSEL_K0_A);
	GX_SetTevKColorSel(GX_TEVSTAGE6, GX_TEV_KCSEL_K0_A);
	GX_SetTevKAlphaSel(GX_TEVSTAGE0, GX_TEV_KASEL_K0_R);
	GX_SetTevKAlphaSel(GX_TEVSTAGE1, GX_TEV_KASEL_K0_G);
	GX_SetTevKAlphaSel(GX_TEVSTAGE2, GX_TEV_KASEL_K0_G);
	GX_SetTevKAlphaSel(GX_TEVSTAGE3, GX_TEV_KASEL_K0_B);
	GX_SetTevKAlphaSel(GX_TEVSTAGE4, GX_TEV_KASEL_K0_B);
	GX_SetTevKAlphaSel(GX_TEVSTAGE5, GX_TEV_KASEL_K0_A);
	GX_SetTevKAlphaSel(GX_TEVSTAGE6, GX_TEV_KASEL_K0_A);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
	GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_KONST, GX_CC_ZERO);
	GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
	GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	for (int i = 1; i < kSize; ++i)
	{
		GX_SetTevOrder(GX_TEVSTAGE0 + i, GX_TEXCOORD0 + i, GX_TEXMAP0, GX_COLORNULL);
		GX_SetTevColorIn(GX_TEVSTAGE0 + i, GX_CC_ZERO, GX_CC_TEXC, GX_CC_KONST, GX_CC_CPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE0 + i, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_APREV);
		GX_SetTevColorOp(GX_TEVSTAGE0 + i, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaOp(GX_TEVSTAGE0 + i, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	}
	GX_SetBlendMode(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetZMode(GX_DISABLE, GX_ALWAYS, GX_FALSE);
	GX_SetViewport(0, 0, 640.f, 480.f, 0.f, 1.f);
	guOrtho(projMtx, 0, 480.f + 0, 0, 640.f + 0, 0.f, 1000.0f);
	GX_LoadProjectionMtx(projMtx, GX_ORTHOGRAPHIC);
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetAlphaUpdate(GX_TRUE);
	GX_SetCullMode(GX_CULL_NONE);
	guMtxIdentity(modelViewMtx);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
	GX_Position3f32(x, y, 0.f);
	GX_TexCoord2f32(0.f, 0.f);
	GX_Position3f32(x + w, y, 0.f);
	GX_TexCoord2f32(1.f, 0.f);
	GX_Position3f32(x + w, y + h, 0.f);
	GX_TexCoord2f32(1.f, 1.f);
	GX_Position3f32(x, y + h, 0.f);
	GX_TexCoord2f32(0.f, 1.f);
	GX_End();
	m_vid.renderToTexture(m_effectTex, true);
}

bool CCoverFlow::_effectVisible(void)
{
	SLayout &lo = m_selected ? m_loSelected : m_loNormal;
	return (m_mirrorAlpha > 0.01f && m_mirrorBlur)
		|| lo.shadowColorCenter.a > 0 || lo.shadowColorBeg.a > 0
		|| lo.shadowColorEnd.a > 0 || lo.shadowColorOff.a > 0;
}

void CCoverFlow::makeEffectTexture(const TexData * &bg)
{
	if (!_effectVisible()) return;
	int aa = 8;

	GX_SetDither(GX_DISABLE);
	m_vid.setAA(aa, true, m_effectTex.width, m_effectTex.height);
	for (int i = 0; i < aa; ++i)
	{
		m_vid.prepareAAPass(i);
		m_vid.setup2DProjection(false, true);
		_effectBg(bg);
		if (m_mirrorBlur)
			_draw(CCoverFlow::CFDR_NORMAL, true, false);
		m_vid.shiftViewPort(m_shadowX, m_shadowY);
		_draw(CCoverFlow::CFDR_SHADOW, false, true);
		m_vid.renderAAPass(i);
	}
	GX_SetPixelFmt(GX_PF_RGBA6_Z24, GX_ZC_LINEAR);
	GX_InvVtxCache();
	GX_InvalidateTexAll();
	m_vid.setup2DProjection(false, true);
	GX_SetViewport(0.f, 0.f, (float)m_effectTex.width, (float)m_effectTex.height, 0.f, 1.f);
	GX_SetScissor(0, 0, m_effectTex.width, m_effectTex.height);
	m_vid.drawAAScene();
	m_vid.renderToTexture(m_effectTex, true);
	_effectBlur(false);
	_effectBlur(true);
	GX_SetDither(GX_ENABLE);
}

void CCoverFlow::drawEffect(void)
{
	if (m_covers == NULL) return;

	if (_effectVisible())
	{
		Mtx modelViewMtx;
		GXTexObj texObj;
		float w = 640.f;
		float h = 480.f;
		float x = 0.f;
		float y = 0.f;

		GX_SetNumTevStages(1);
		GX_SetNumChans(0);
		GX_ClearVtxDesc();
		GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
		GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
		GX_SetNumTexGens(1);
		GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
		GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_TEXA);
		GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
		GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
		GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
		GX_SetAlphaUpdate(GX_FALSE);
		GX_SetCullMode(GX_CULL_NONE);
		GX_SetZMode(GX_ENABLE, GX_LEQUAL, GX_FALSE);
		guMtxIdentity(modelViewMtx);
		GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
		GX_InitTexObj(&texObj, m_effectTex.data, m_effectTex.width, m_effectTex.height, m_effectTex.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		GX_LoadTexObj(&texObj, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(x, y, -999.f);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(x + w, y, -999.f);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(x + w, y + h, -999.f);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(x, y + h, -999.f);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
	}
}

void CCoverFlow::drawMirror(void)
{
	if (m_covers != NULL && !m_mirrorBlur)
		_draw(CCoverFlow::CFDR_NORMAL, true, true);
}

void CCoverFlow::draw(void)
{
	_draw();
}

void CCoverFlow::drawText(bool withRectangle)
{
	LockMutex lock(m_mutex);
	Vector3D up(0.f, 1.f, 0.f);
	Vector3D dir(m_loNormal.cameraAim);	// titles use the normal camera so they stay put when a game is selected
	Vector3D pos(m_loNormal.camera);

	if (m_covers == NULL) return;
	if (m_fontColor.a == 0) return;
	if (m_titleAreaW > 0.f)
	{
		_drawTitles2D();
		return;
	}

	pos += _cameraMoves(m_loNormal);
	// Camera
	GX_LoadProjectionMtx(m_projMtx, GX_PERSPECTIVE);
	guLookAt(m_viewMtx, &pos, &up, &dir);
	// Text
	GX_SetNumChans(1);
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetZMode(GX_DISABLE, GX_LEQUAL, GX_FALSE);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	for (u32 i = 0; i < m_range; ++i)
	{
		_drawTitle(loopNum((i & 1) != 0 ? m_range / 2 - (i + 1) / 2 : m_range / 2 + i / 2, m_range), true, withRectangle);
		_drawTitle(loopNum((i & 1) != 0 ? m_range / 2 - (i + 1) / 2 : m_range / 2 + i / 2, m_range), false, withRectangle);
	}
}

/* The title in the theme's title area ([_COVERFLOW] title_area_*: the header bar): drawn flat on
   the screen, so it never moves with the camera or the selected layout, in one line. Its size is
   the size the layout's 3D title had (the normal layout's centre title position, seen by its
   camera), made smaller to fit the area when the title is too long. Called in 2D projection. */
void CCoverFlow::_drawTitles2D(void)
{
	if (m_hideCover || m_font.font == NULL) return;

	/* screen pixels (640x480) per font pixel, from the 3D layout: 0.005 units per font pixel */
	Mtx view;
	Vector3D up(0.f, 1.f, 0.f);
	Vector3D camPos(m_loNormal.camera);
	Vector3D camAim(m_loNormal.cameraAim);
	guLookAt(view, &camPos, &up, &camAim);
	guVector txt = m_loNormal.txtCenterPos, eye;
	guVecMultiply(view, &txt, &eye);
	float sx = 0.6f, sy = 0.6f;
	if (eye.z < -0.01f)
	{
		sx = 0.005f * m_projMtx[0][0] / -eye.z * 320.f;
		sy = 0.005f * m_projMtx[1][1] / -eye.z * 240.f;
	}

	GX_SetNumChans(1);
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetZMode(GX_DISABLE, GX_LEQUAL, GX_FALSE);
	GX_ClearVtxDesc();
	GX_SetNumTevStages(1);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetNumTexGens(1);
	GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);

	float lineH = (float)std::max(m_font.lineSpacing, m_font.fSize);
	for (u32 i = 0; i < m_range; ++i)
	{
		if (m_covers[i].txtColor == 0)
			continue;
		CColor color(m_fontColor);
		color.a = (u8)(((u32)m_fontColor.a * m_covers[i].txtColor) / 0xFF);
		float w = m_covers[i].title.getWidth();
		float s = 1.f;
		if (w * sx > m_titleAreaW)
			s = m_titleAreaW / (w * sx);
		if (lineH * sy * s > m_titleAreaH)
			s = m_titleAreaH / (lineH * sy);
		Mtx modelViewMtx;
		guMtxIdentity(modelViewMtx);
		guMtxTransApply(modelViewMtx, modelViewMtx, m_titleAreaX + m_titleAreaW * 0.5f, m_titleAreaY + m_titleAreaH * 0.5f, 0.f);
		GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
		m_font.font->reset();
		m_font.font->setXScale(sx * s);
		m_font.font->setYScale(sy * s);
		m_covers[i].title.setColor(color);
		m_covers[i].title.draw();
	}
	m_font.font->reset();
}

void CCoverFlow::hideCover(void)
{
	m_hideCover = true;
}

void CCoverFlow::showCover(void)
{
	m_hideCover = false;
}

inline int innerToOuter(int i, int range)
{
	return loopNum((i & 1) != 0 ? range / 2 - (i + 1) / 2 : range / 2 + i / 2, range);
}

/* A cover's box: its middle, and its three directions with half its size along each */
struct CoverBounds
{
	Vector3D mid;
	Vector3D dir[3];
	float half[3];
	CoverBounds(const Vector3D &pos, const Vector3D &angle, const Vector3D &scale)
	{
		const float x = DegToRad(angle.x), y = DegToRad(angle.y), z = DegToRad(angle.z);
		const float sx = sinf(x), cx = cosf(x), sy = sinf(y), cy = cosf(y), sz = sinf(z), cz = cosf(z);
		dir[0] = Vector3D(cy * cz + sy * sx * sz, cx * sz, -sy * cz + cy * sx * sz);
		dir[1] = Vector3D(-cy * sz + sy * sx * cz, cx * cz, sy * sz + cy * sx * cz);
		dir[2] = Vector3D(sy * cx, -sx, cy * cx);
		half[0] = g_boxHalfWidth * fabsf(scale.x);
		half[1] = (g_boxTopY - g_boxBottomY) * 0.5f * fabsf(scale.y);
		half[2] = 0.08f * fabsf(scale.z);
		mid = pos + dir[2] * -half[2];
	}
	float extent(const Vector3D &axis) const
	{
		return fabsf(dir[0].dot(axis)) * half[0] + fabsf(dir[1].dot(axis)) * half[1] + fabsf(dir[2].dot(axis)) * half[2];
	}
};

/* b is in front of a, seen from eye: the plane that parts them best has b and the eye on one side.
   (Which one is nearer says nothing: an outer cover can be further away and still be in front.) */
bool CCoverFlow::_coverInFront(const CCover &a, const CCover &b, const Vector3D &eye) const
{
	const CoverBounds ba(a.pos, a.angle, a.scale);
	const CoverBounds bb(b.pos, b.angle, b.scale);
	float best = -1e6f;
	bool front = false;
	for(int k = 0; k < 6; ++k)
	{
		const Vector3D &axis = k < 3 ? ba.dir[k] : bb.dir[k - 3];
		const float pa = ba.mid.dot(axis), pb = bb.mid.dot(axis);
		const float ea = ba.extent(axis), eb = bb.extent(axis);
		const float gap = fabsf(pb - pa) - ea - eb;
		if(gap <= best)
			continue;
		best = gap;
		const float plane = pb > pa ? (pa + ea + pb - eb) * 0.5f : (pa - ea + pb + eb) * 0.5f;
		front = (eye.dot(axis) > plane) == (pb > pa);
	}
	return front;
}

/* The covers of a single row, each after the neighbours it's in front of. So they can be see-through,
   and pass each other on their way without cutting into each other. */
void CCoverFlow::_drawRow(bool mirror, CCoverFlow::DrawMode dm, const Vector3D &eye)
{
	static vector<u8> rightFront;// column x + 1 is in front of column x
	static vector<u8> drawn;
	const int n = m_columns;
	rightFront.assign(n, 0);
	drawn.assign(n, 0);
	for(int x = 0; x + 1 < n; ++x)
		rightFront[x] = _coverInFront(m_covers[x], m_covers[x + 1], eye);
	for(int count = 0; count < n; ++count)
	{
		int next = -1;
		for(int x = 0; x < n; ++x)
		{
			if(drawn[x] || (x > 0 && !drawn[x - 1] && rightFront[x - 1]) || (x + 1 < n && !drawn[x + 1] && !rightFront[x]))
				continue;// drawn, or one behind it isn't yet
			if(next < 0 || abs(x - n / 2) > abs(next - n / 2))
				next = x;// the outermost first, the centre cover last
		}
		if(next < 0)
			break;
		drawn[next] = 1;
		_drawCover(next, mirror, dm);
	}
}

void CCoverFlow::_draw(DrawMode dm, bool mirror, bool blend)
{
	LockMutex lock(m_mutex);
	Vector3D up(0.f, 1.f, 0.f);
	Vector3D dir(m_cameraAim);
	Vector3D pos(m_cameraPos);

	if (mirror && m_mirrorAlpha <= 0.f) return;
	if (m_covers == NULL) return;

	pos += _cameraMoves();
	// GX setup
	GX_ClearVtxDesc();
	GX_SetNumTevStages(1);
	if (dm == CCoverFlow::CFDR_NORMAL)
	{
		GX_SetNumChans(0);
		GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
		GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
		GX_SetNumTexGens(1);
		GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
		_coverTev(false);
	}
	else
	{
		GX_SetNumChans(1);
		GX_SetNumTexGens(0);
		GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
		GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_KONST);
		GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_KONST);
		GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLORNULL);
	}
	GX_SetTevKColor(GX_KCOLOR0, CColor(0xFF, 0xFF, 0xFF, 0xFF));
	if (dm != CCoverFlow::CFDR_NORMAL)
	{
		GX_SetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K0);
		GX_SetTevKAlphaSel(GX_TEVSTAGE0, GX_TEV_KASEL_K0_A);
	}
	if (blend)
		GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	else
		GX_SetBlendMode(GX_BM_NONE, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetAlphaUpdate(GX_TRUE);
	// Camera
	GX_LoadProjectionMtx(m_projMtx, GX_PERSPECTIVE);
	guLookAt(m_viewMtx, &pos, &up, &dir);
	// Covers
	GX_SetCullMode(m_box ? (mirror ? GX_CULL_BACK : GX_CULL_FRONT) : GX_CULL_NONE);
	if (dm == CCoverFlow::CFDR_SHADOW)
	{
		// Shadow
		GX_SetZMode(GX_DISABLE, GX_LEQUAL, GX_FALSE);
		for (int x = (int)m_columns - 3; x >= 0; --x)
		{
			int xx = innerToOuter(x, m_columns);
			if (m_rows >= 3)
				for (int y = (int)m_rows - 3; y >= 0; --y)
					_drawCover(xx * m_rows + innerToOuter(y, m_rows), mirror, dm);
			else
				_drawCover(xx, mirror, dm);
		}
	}
	else if (m_rows < 3)
	{
		/* in the right order, so only the reflections (behind the covers drawn before) need the depth */
		GX_SetZMode(GX_ENABLE, mirror ? GX_LEQUAL : GX_ALWAYS, GX_TRUE);
		_drawRow(mirror, dm, pos - Vector3D(0.f, g_coverYCenter, 0.f));
		_coverTev(false);// one stage, nothing swapped: what the rest expects
	}
	else
	{
		// Normal
		GX_SetZMode(GX_ENABLE, GX_LEQUAL, GX_TRUE);
		for (int x = 0; x < (int)m_columns - 2; ++x)
		{
			int xx = innerToOuter(x, m_columns);
			if (m_rows >= 3)
				for (int y = 0; y < (int)m_rows - 2; ++y)
					_drawCover(xx * m_rows + innerToOuter(y, m_rows), mirror, dm);
			else
				_drawCover(xx, mirror, dm);
		}
		// Vanishing covers
		GX_SetZMode(GX_ENABLE, GX_LEQUAL, GX_FALSE);
		for (u32 y = 0; y < m_rows; ++y)
		{
			_drawCover(y, mirror, dm);
			_drawCover((m_columns - 1) * m_rows + y, mirror, dm);
		}
		if (m_rows >= 3)
			for (u32 x = 1; x < m_columns - 1; ++x)
			{
				_drawCover(x * m_rows, mirror, dm);
				_drawCover(x * m_rows + m_rows - 1, mirror, dm);
			}
		_coverTev(false);// one stage, nothing swapped: what the rest expects
	}
}

Vector3D CCoverFlow::_cameraMoves(const SLayout &lo)
{
	float tick = (float)m_tickCount * 0.005f;
	return Vector3D(cos(tick * lo.cameraOscSpeed.x) * lo.cameraOscAmp.x,
		cos(tick * lo.cameraOscSpeed.y) * lo.cameraOscAmp.y,
		cos(tick * lo.cameraOscSpeed.z) * lo.cameraOscAmp.z);
}

Vector3D CCoverFlow::_coverMovesA(void)//angle
{
	SLayout &lo = m_selected ? m_loSelected : m_loNormal;
	float tick = (float)m_tickCount * 0.005f;
	return Vector3D(cos(tick * lo.coverOscASpeed.x) * lo.coverOscAAmp.x,
		sin(tick * lo.coverOscASpeed.y) * lo.coverOscAAmp.y,
		cos(tick * lo.coverOscASpeed.z) * lo.coverOscAAmp.z);
}

Vector3D CCoverFlow::_coverMovesP(void)//position
{
	SLayout &lo = m_selected ? m_loSelected : m_loNormal;
	float tick = (float)m_tickCount * 0.005f;
	return Vector3D(cos(tick * lo.coverOscPSpeed.x) * lo.coverOscPAmp.x,
		sin(tick * lo.coverOscPSpeed.y) * lo.coverOscPAmp.y,
		cos(tick * lo.coverOscPSpeed.z) * lo.coverOscPAmp.z);
}

void CCoverFlow::_drawTitle(int i, bool mirror, bool rectangle)
{
	Mtx modelMtx;
	Mtx modelViewMtx;
	Vector3D rotAxis(0.f, 1.f, 0.f);
	CColor color(m_fontColor);

	if (m_hideCover) return;
	if (m_covers[i].txtColor == 0) return;

	color.a = mirror ? (u8)((float)m_covers[i].txtColor * m_txtMirrorAlpha) : m_covers[i].txtColor;
	
	// rectangle is never used. in menu.cpp _mainLoopCommon() adjusting is never set true
	// but if it would be. rectangle is the same as using a frame for the text as when the gui draws a label.
	// when using a frame the text style is used. otherwise it is not used.
	if (rectangle && !mirror)
	{
		// GX setup
		GX_SetNumTevStages(1);
		GX_SetNumChans(1);
		GX_ClearVtxDesc();
		GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
		GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
		GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
		GX_SetNumTexGens(0);
		GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_RASC);
		GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_RASA);
		GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORDNULL, GX_TEXMAP_NULL, GX_COLOR0A0);
		GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
		// 
		Mtx rotMtx;
		guMtxIdentity(modelMtx);
		guMtxScaleApply(modelMtx, modelMtx, 0.005f, 0.005f, 0.005f);
		guMtxRotDeg(rotMtx, 'Y', m_covers[i].txtAngle);
		guMtxConcat(rotMtx, modelMtx, modelMtx);
		guMtxTransApply(modelMtx, modelMtx, m_covers[i].txtPos.x, mirror ? -m_covers[i].txtPos.y : m_covers[i].txtPos.y, m_covers[i].txtPos.z);
		guMtxConcat(m_viewMtx, modelMtx, modelViewMtx);
		GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
		const SLayout &lo = m_loNormal;	// titles keep the normal layout when a game is selected
		u16 s = (u32)i == m_range / 2 ? lo.txtCenterStyle : lo.txtSideStyle;
		float x;
		float y;
		float w = (u32)i == m_range / 2 ? lo.txtCenterWidth : lo.txtSideWidth;
		float h = m_font.lineSpacing;
		if ((s & FTGX_JUSTIFY_CENTER) != 0)
			x = -w * 0.5f;
		else if ((s & FTGX_JUSTIFY_RIGHT) != 0)
			x = -w;
		else
			x = 0.f;
		if ((s & FTGX_ALIGN_MIDDLE) != 0)
			y = -h * 0.5f;
		else if ((s & FTGX_ALIGN_TOP) != 0)
			y = -h;
		else
			y = 0.f;
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(x, y, 0.f);
		GX_Color4u8(color.r, color.g, color.b, color.a / 2);
		GX_Position3f32(x + w, y, 0.f);
		GX_Color4u8(color.r, color.g, color.b, color.a / 2);
		GX_Position3f32(x + w, y + h, 0.f);
		GX_Color4u8(color.r, color.g, color.b, color.a / 2);
		GX_Position3f32(x, y + h, 0.f);
		GX_Color4u8(color.r, color.g, color.b, color.a / 2);
		GX_End();
	}
	m_covers[i].title.setColor(color);
	m_font.font->reset();
	m_font.font->setXScale(0.005f);
	m_font.font->setYScale(mirror ? 0.005f : -0.005f);
	GX_ClearVtxDesc();
	GX_SetNumTevStages(1);
	GX_SetNumChans(1);
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetNumTexGens(1);
	GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	// 
	guMtxIdentity(modelMtx);
	guMtxRotAxisDeg(modelMtx, &rotAxis, m_covers[i].txtAngle);
	guMtxTransApply(modelMtx, modelMtx, m_covers[i].txtPos.x, mirror ? -m_covers[i].txtPos.y : m_covers[i].txtPos.y, m_covers[i].txtPos.z);
	guMtxConcat(m_viewMtx, modelMtx, modelViewMtx);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	m_covers[i].title.draw();
}

void CCoverFlow::_drawCover(int i, bool mirror, CCoverFlow::DrawMode dm)
{
	Mtx modelMtx;
	Mtx rotMtx;
	Mtx modelViewMtx;
	Vector3D osc;
	Vector3D oscP;

	if (m_hideCover || !_inLine(i))
		return;
	if (m_items[m_covers[i].index].fade == 0)// still loading
		return;
	if (m_covers[i].color.a == 0 || (dm == CCoverFlow::CFDR_SHADOW && m_covers[i].shadowColor.a == 0))
		return;
	if (dm == CCoverFlow::CFDR_STENCIL && (i > 0xFF || _invisibleCover(i / m_rows, i % m_rows)))
		return;
	if ((u32)i == m_range / 2 && !m_sweep)// a sweep has them in the covers' places
	{
		osc = _coverMovesA();
		oscP = _coverMovesP();
	}
	// 
	guMtxIdentity(modelMtx);
	/* A full box cover that isn't the Wii case's 1024x680 shape (a GBA or PlayStation scan, say)
	   gets a box of its own proportions: the height follows the art's height/width, the box
	   centred on the same level as the others (so every box, front or back, shares one centre line). */
	if (m_box)
	{
		const CItem &item = m_items[m_covers[i].index];
		if (item.boxTexture && item.texture.data != NULL)
		{
			/* the texture is resized to a power of 2 (often square): use the image's own size,
			   kept in the cover cache; unknown (an older cache file) = the standard shape */
			float hScale = 1.f;
			const float boxMidY = (g_boxTopY + g_boxBottomY) * 0.5f;
			if (item.texture.srcWidth > 0 && item.texture.srcHeight > 0)
				hScale = ((float)item.texture.srcHeight / (float)item.texture.srcWidth) / g_boxTexAspect;
			if (hScale > 0.3f && hScale < 1.5f && item.boxRotation != 0)
			{
				/* a landscape case: the box of the art's proportions, turned on its side and
				   scaled to 1.2x a standard box's width, centred on the standard box's centre */
				const float boxH = (g_boxTopY - g_boxBottomY) * hScale;
				const float k = 1.2f * (2.f * g_boxHalfWidth) / boxH;
				Mtx turnMtx;
				guMtxTransApply(modelMtx, modelMtx, 0.f, -boxMidY, 0.f);
				guMtxScaleApply(modelMtx, modelMtx, 1.f, hScale, 1.f);
				guMtxRotDeg(turnMtx, 'Z', (float)item.boxRotation);
				guMtxConcat(turnMtx, modelMtx, modelMtx);
				guMtxScaleApply(modelMtx, modelMtx, k, k, k);
				guMtxTransApply(modelMtx, modelMtx, 0.f, boxMidY, 0.f);
			}
			else if (hScale > 0.3f && hScale < 1.5f && (hScale < 0.99f || hScale > 1.01f))
			{
				guMtxTransApply(modelMtx, modelMtx, 0.f, -boxMidY, 0.f);
				guMtxScaleApply(modelMtx, modelMtx, 1.f, hScale, 1.f);
				guMtxTransApply(modelMtx, modelMtx, 0.f, boxMidY, 0.f);
			}
		}
	}
	guMtxScaleApply(modelMtx, modelMtx, m_covers[i].scale.x, m_covers[i].scale.y, m_covers[i].scale.z);
	if (dm == CCoverFlow::CFDR_SHADOW)
		guMtxScaleApply(modelMtx, modelMtx, 1.f + (m_shadowScale - 1.f) * g_boxSize.y / g_boxSize.x, m_shadowScale, m_shadowScale);
	guMtxRotDeg(rotMtx, 'Z', m_covers[i].angle.z + osc.z);
	guMtxConcat(rotMtx, modelMtx, modelMtx);
	guMtxRotDeg(rotMtx, 'X', m_covers[i].angle.x + osc.x);
	guMtxConcat(rotMtx, modelMtx, modelMtx);
	guMtxRotDeg(rotMtx, 'Y', m_covers[i].angle.y + osc.y);
	guMtxConcat(rotMtx, modelMtx, modelMtx);
	guMtxTransApply(modelMtx, modelMtx, m_covers[i].pos.x + oscP.x, m_covers[i].pos.y + oscP.y + g_coverYCenter, m_covers[i].pos.z + oscP.z);
	if (mirror)
		guMtxScaleApply(modelMtx, modelMtx, 1.f, -1.f, 1.f);
	guMtxConcat(m_viewMtx, modelMtx, modelViewMtx);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	// Cover
	if (m_box)
		_drawCoverBox(i, mirror, dm);
	else
		_drawCoverFlat(i, mirror, dm);
}

const TexData *CCoverFlow::_coverTexture(int i)
{
	if(m_items[i].texture.data == NULL)
	{
		if(m_box)
			return (m_items[i].state == STATE_Loading) ? &m_boxLoadingTexture : &m_boxNoCoverTexture;
		else
			return (m_items[i].state == STATE_Loading) ? &m_flatLoadingTexture : &m_flatNoCoverTexture;
	}
	return &m_items[i].texture;
}

/* The covers' TEV set-up: the texture times the cover's colour, or, for a cover between the
   theme's colours and its own, the sum of the two textures, each times its share of that colour. */
void CCoverFlow::_coverTev(bool mix)
{
	m_tevMix = mix;
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLORNULL);
	GX_SetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K0);
	GX_SetTevKAlphaSel(GX_TEVSTAGE0, GX_TEV_KASEL_K0_A);
	GX_SetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_KONST, GX_CC_TEXC, GX_CC_ZERO);
	GX_SetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_KONST, GX_CA_TEXA, GX_CA_ZERO);
	GX_SetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	if (mix)
	{
		GX_SetTevDirect(GX_TEVSTAGE1);
		GX_SetTevSwapMode(GX_TEVSTAGE1, GX_TEV_SWAP0, GX_TEV_SWAP0);
		GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD0, GX_TEXMAP1, GX_COLORNULL);
		GX_SetTevKColorSel(GX_TEVSTAGE1, GX_TEV_KCSEL_K1);
		GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_KONST, GX_CC_TEXC, GX_CC_CPREV);
		GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
		GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
		GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	}
	GX_SetNumTevStages(mix ? 2 : 1);
}

/* sets the TEV up for cover slot i in that colour; returns which textures it's drawn with */
CCoverFlow::CoverTint CCoverFlow::_setCoverColor(int i, const CColor &color)
{
	const u32 focus = m_tintOn ? (u32)(m_covers[i].focus * 255.f + 0.5f) : 0xFF;
	const CoverTint tint = focus == 0xFF ? TINT_NONE : (focus == 0 ? TINT_FULL : TINT_MIX);

	if ((tint == TINT_MIX) != m_tevMix)
		_coverTev(tint == TINT_MIX);
	if (tint == TINT_MIX)
	{
		const CColor own(color.r * focus / 0xFF, color.g * focus / 0xFF, color.b * focus / 0xFF, color.a);
		GX_SetTevKColor(GX_KCOLOR0, own);
		GX_SetTevKColor(GX_KCOLOR1, CColor(color.r - own.r, color.g - own.g, color.b - own.b, 0xFF));
	}
	else
		GX_SetTevKColor(GX_KCOLOR0, color);
	return tint;
}

/* loads what an item is drawn with next: the texture, its copy in the theme's colours, or both */
void CCoverFlow::_setCoverTexture(const TexData *tex, int item, CoverTint tint, bool mirror)
{
	const TexData *copy = tex;
	if (tint != TINT_NONE)
	{
		if (tex == &m_items[item].texture)
			copy = &m_items[item].tint;
		else
			for (int k = 0; k < TINT_SHARED; ++k)
				if (tex == _sharedTexture(k))
					copy = &m_tintShared[k];
		if (copy->data == NULL)
			copy = tex;
	}
	for (int k = 0; k < (tint == TINT_MIX ? 2 : 1); ++k)
	{
		const TexData *t = k == 1 || tint == TINT_FULL ? copy : tex;
		GXTexObj texObj;
		GX_InitTexObj(&texObj, t->data, t->width, t->height, t->format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		if (t->maxLOD > 0)
		{
			/* the copy that's fading in or out gets a plain, quick look */
			GX_InitTexObjLOD(&texObj, k == 1 ? GX_LIN_MIP_NEAR : GX_LIN_MIP_LIN, GX_LINEAR, 0.f, (float)t->maxLOD, mirror ? 1.f : m_lodBias, GX_FALSE,
				m_edgeLOD ? GX_TRUE : GX_FALSE, k == 1 ? GX_ANISO_1 : m_aniso);
		}
		GX_LoadTexObj(&texObj, k == 1 ? GX_TEXMAP1 : GX_TEXMAP0);
	}
}

void CCoverFlow::_drawCoverFlat(int i, bool mirror, CCoverFlow::DrawMode dm)
{
	const TexData *tex = _coverTexture(m_covers[i].index);
	bool boxTex = m_items[m_covers[i].index].boxTexture && !!m_items[m_covers[i].index].texture.data;
	CoverTint tint = TINT_NONE;

	switch (dm)
	{
		case CCoverFlow::CFDR_NORMAL:
		{
			CColor color(m_covers[i].color);
			if (mirror)
				color.a = (u8)((float)color.a * m_mirrorAlpha);
			color.a = _fadeAlpha(color.a, i);
			tint = _setCoverColor(i, color);
			break;
		}
		case CCoverFlow::CFDR_STENCIL:
			GX_SetTevKColor(GX_KCOLOR0, CColor(i + 1, 0xFF, 0xFF, 0xFF));
			break;
		case CCoverFlow::CFDR_SHADOW:
		{
			CColor color(m_covers[i].shadowColor);
			if (mirror)
				color.a = (u8)((float)color.a * m_mirrorAlpha);
			color.a = _fadeAlpha(color.a, i);
			GX_SetTevKColor(GX_KCOLOR0, color);
			break;
		}
	}
	if(dm == CCoverFlow::CFDR_NORMAL)
	{
		_setCoverTexture(tex, m_covers[i].index, tint, mirror);
	}
	GX_Begin(GX_QUADS, GX_VTXFMT0, g_flatCoverMeshSize);
	for (u32 j = 0; j < g_flatCoverMeshSize; ++j)
	{
		GX_Position3f32(g_flatCoverMesh[j].pos.x, g_flatCoverMesh[j].pos.y, g_flatCoverMesh[j].pos.z);
		if (dm == CCoverFlow::CFDR_NORMAL)
		{
			if (boxTex)
				GX_TexCoord2f32(g_flatCoverBoxTex[j].x, g_flatCoverBoxTex[j].y);
			else
				GX_TexCoord2f32(g_flatCoverMesh[j].texCoord.x, g_flatCoverMesh[j].texCoord.y);
		}
	}
	GX_End();
}

bool CCoverFlow::checkCoverColor(const char *gameID, const char *checkID[], u32 len)
{
	for(u32 num = 0; num < len; ++num)
	{
		if (strncmp(gameID, checkID[num], strlen(checkID[num])) == 0)
			return true;
	}
	return false;
}

u32 CCoverFlow::InternalCoverColor(const char *ID, u32 DefCaseColor)
{
	if(checkCoverColor(ID, red, red_len))
		return 0xFF0000;
	else if(checkCoverColor(ID, black, black_len))
		return 0x000000;
	else if(checkCoverColor(ID, yellow, yellow_len))
		return 0xFCFF00;
	else if(checkCoverColor(ID, greenOne, greenOne_len))
		return 0x01A300;
	else if(checkCoverColor(ID, greenTwo, greenTwo_len))
		return 0x00E360;
	return DefCaseColor;
}

void CCoverFlow::_drawCoverBox(int i, bool mirror, CCoverFlow::DrawMode dm)
{
	CColor color;
	const TexData *tex = _coverTexture(m_covers[i].index);
	bool flatTex = !m_items[m_covers[i].index].boxTexture && !!m_items[m_covers[i].index].texture.data;
	CoverTint tint = TINT_NONE;

	switch (dm)
	{
		case CCoverFlow::CFDR_NORMAL:
			color = m_covers[i].color;
			if (mirror)
				color.a = (u8)((float)color.a * m_mirrorAlpha);
			color.a = _fadeAlpha(color.a, i);
			tint = _setCoverColor(i, color);
			break;
		case CCoverFlow::CFDR_STENCIL:
			GX_SetTevKColor(GX_KCOLOR0, CColor(i + 1, 0xFF, 0xFF, 0xFF));
			break;
		case CCoverFlow::CFDR_SHADOW:
			color = m_covers[i].shadowColor;
			if (mirror)
				color.a = (u8)((float)color.a * m_mirrorAlpha);
			color.a = _fadeAlpha(color.a, i);
			GX_SetTevKColor(GX_KCOLOR0, color);
			break;
	}
	/* this draws the colored spine of the box */
	if(dm == CCoverFlow::CFDR_NORMAL)
	{
		// set dvd spine color texture, depending on game
		const TexData *skin;
		switch(m_items[m_covers[i].index].hdr->casecolor)
		{
			case 0x000000:
			case 0x181919:
				skin = &m_dvdSkin_Black;
				break;
			case 0xFF0000:
				skin = &m_dvdSkin_Red;
				break;
			case 0xFCFF00:
				skin = &m_dvdSkin_Yellow;
				break;
			case 0x01A300:
				skin = &m_dvdSkin_GreenOne;
				break;
			case 0x00E360:
				skin = &m_dvdSkin_GreenTwo;
				break;
			case 0x111111:
				skin = &m_dvdSkin_Clear;
				break;
			default:
				skin = &m_dvdSkin;
				break;
		}
		_setCoverTexture(skin, m_covers[i].index, tint, mirror);
	}
	GX_Begin(GX_QUADS, GX_VTXFMT0, g_boxMeshQSize);// Quads
	for (u32 j = 0; j < g_boxMeshQSize; ++j)
	{
		GX_Position3f32(g_boxMeshQ[j].pos.x, g_boxMeshQ[j].pos.y, g_boxMeshQ[j].pos.z);
		if (dm == CCoverFlow::CFDR_NORMAL)
			GX_TexCoord2f32(g_boxMeshQ[j].texCoord.x, g_boxMeshQ[j].texCoord.y);
	}
	GX_End();
	GX_Begin(GX_TRIANGLES, GX_VTXFMT0, g_boxMeshTSize);// triangles
	for (u32 j = 0; j < g_boxMeshTSize; ++j)
	{
		GX_Position3f32(g_boxMeshT[j].pos.x, g_boxMeshT[j].pos.y, g_boxMeshT[j].pos.z);
		if (dm == CCoverFlow::CFDR_NORMAL)
			GX_TexCoord2f32(g_boxMeshT[j].texCoord.x, g_boxMeshT[j].texCoord.y);
	}
	GX_End();
	/* draw back of cover and title spine texture */
	if (dm == CCoverFlow::CFDR_NORMAL)
	{
		const TexData *myTex = tex;
		/* if we have front cover texture only then draw back and spine textures using the default box no cover texture */
		if(flatTex)
			myTex = &m_boxNoCoverTexture;
		_setCoverTexture(myTex, m_covers[i].index, tint, mirror);
	}
	GX_Begin(GX_QUADS, GX_VTXFMT0, g_boxBackCoverMeshSize);
	for (u32 j = 0; j < g_boxBackCoverMeshSize; ++j)
	{
		GX_Position3f32(g_boxBackCoverMesh[j].pos.x, g_boxBackCoverMesh[j].pos.y, g_boxBackCoverMesh[j].pos.z);
		if (dm == CCoverFlow::CFDR_NORMAL)
			GX_TexCoord2f32(g_boxBackCoverMesh[j].texCoord.x, g_boxBackCoverMesh[j].texCoord.y);
	}
	GX_End();
	/* draw front of cover texture */
	/* if front cover only we need to change texObj from box no cover texture to the front cover texture */
	if (dm == CCoverFlow::CFDR_NORMAL && flatTex)
	{
		_setCoverTexture(tex, m_covers[i].index, tint, mirror);
	}
	GX_Begin(GX_QUADS, GX_VTXFMT0, g_boxCoverMeshSize);
	for (u32 j = 0; j < g_boxCoverMeshSize; ++j)
	{
		GX_Position3f32(g_boxCoverMesh[j].pos.x, g_boxCoverMesh[j].pos.y, g_boxCoverMesh[j].pos.z);
		if (dm == CCoverFlow::CFDR_NORMAL)
		{
			if (flatTex)
				GX_TexCoord2f32(g_boxCoverFlatTex[j].x, g_boxCoverFlatTex[j].y);
			else
				GX_TexCoord2f32(g_boxCoverMesh[j].texCoord.x, g_boxCoverMesh[j].texCoord.y);
		}
	}
	GX_End();
}

/* item: its place in the line, which may be past an end (then the cover isn't there) */
void CCoverFlow::_loadCover(int i, int item, bool title)
{
	m_covers[i].line = item;
	m_covers[i].index = loopNum(item, m_items.size());
	if (title)
		m_covers[i].title.setText(m_font, m_items[m_covers[i].index].hdr->title);
}

const char *CCoverFlow::getId(void) const
{
	if (m_covers == NULL || m_items.empty()) return "";
	return m_items[loopNum(m_covers[m_range / 2].index + m_jump, m_items.size())].hdr->id;
}

const char *CCoverFlow::getNextId(void) const
{
	if (m_covers == NULL || m_items.empty()) return "";
	return m_items[loopNum(m_covers[m_range / 2].index + m_jump + 1, m_items.size())].hdr->id;
}

const dir_discHdr * CCoverFlow::getHdr(void) const
{
	if (m_covers == NULL || m_items.empty()) return NULL;
	return m_items[loopNum(m_covers[m_range / 2].index + m_jump, m_items.size())].hdr;
}

const dir_discHdr * CCoverFlow::getNextHdr(void) const
{
	if (m_covers == NULL || m_items.empty()) return NULL;
	return m_items[loopNum(m_covers[m_range / 2].index + m_jump + 1, m_items.size())].hdr;
}

const dir_discHdr * CCoverFlow::getSpecificHdr(u32 place) const
{
	if (m_covers == NULL || m_items.empty() || place >= m_items.size()) return NULL;
	return m_items[place].hdr;
}

wstringEx CCoverFlow::getTitle(void) const
{
	if (m_covers == NULL) return L"";

	return m_items[m_covers[m_range / 2].index].hdr->title;
}

u64 CCoverFlow::getChanTitle(void) const
{
	if (m_covers == NULL || m_items.empty()) return 0;

	return TITLE_ID(m_items[loopNum(m_covers[m_range / 2].index + m_jump, m_items.size())].hdr->settings[0],
					m_items[loopNum(m_covers[m_range / 2].index + m_jump, m_items.size())].hdr->settings[1]);
}

bool CCoverFlow::getRenderTex(void)
{
	return m_renderTex;
}

void CCoverFlow::setRenderTex(bool val)
{
	m_renderTex = val;
}

/* this is used for smallbox homebrew icon png's that have alpha transparency */
/* cover textures can't have transparency. this creates a new texture by filling the transparent parts */
void CCoverFlow::RenderTex(void)
{
	if(m_renderingTex != NULL && m_renderingTex->data != NULL)
	{
		DrawTexture(m_renderingTex);
		m_vid.renderToTexture(*m_renderingTex, true);
	}
	setRenderTex(false);
}

bool CCoverFlow::select(void)
{
	if (m_covers == NULL || m_sweep || m_jump != 0) return false;
	if (m_selected) return true;

	LockMutex lock(m_mutex);
	int curPos = (int)m_range / 2;
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		if ((u32)m_mouse[chan] < m_range && m_mouse[chan] != curPos)
		{
			int j;
			if (m_rows >= 3)
				j = ((m_mouse[chan] / m_rows - 1) * (m_rows - 2) + m_mouse[chan] % m_rows - 1)
					- ((curPos / m_rows - 1) * (m_rows - 2) + curPos % m_rows - 1);
			else
				j = m_mouse[chan] - (int)(m_range / 2);
			_setJump(j);
		}
	m_cameraPos += _cameraMoves();
	m_covers[m_range / 2].angle += _coverMovesA();
	m_covers[m_range / 2].pos += _coverMovesP();
	m_selected = true;
	m_covers[m_range / 2].angle -= _coverMovesA();
	m_covers[m_range / 2].pos -= _coverMovesP();
	m_cameraPos -= _cameraMoves();
	_updateAllTargets();
	_playSound(m_selectSound);
	return true;
}

/* A pointer on a cover other than the centre one: scroll to that cover (A then opens it).
   false if no pointer is on one. */
bool CCoverFlow::jumpToPointed(void)
{
	if (m_covers == NULL || m_sweep || m_jump != 0 || m_selected) return false;

	LockMutex lock(m_mutex);
	int curPos = (int)m_range / 2;
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		if ((u32)m_mouse[chan] < m_range && m_mouse[chan] != curPos)
		{
			int j;
			if (m_rows >= 3)
				j = ((m_mouse[chan] / m_rows - 1) * (m_rows - 2) + m_mouse[chan] % m_rows - 1)
					- ((curPos / m_rows - 1) * (m_rows - 2) + curPos % m_rows - 1);
			else
				j = m_mouse[chan] - curPos;
			if (j == 0)
				continue;
			_setJump(j);
			return true;
		}
	return false;
}

void CCoverFlow::cancel(void)
{
	if (m_covers == NULL) return;

	LockMutex lock(m_mutex);
	_unselect();
	_updateAllTargets();
	_playSound(m_cancelSound);
}

u32 CCoverFlow::_currentPos(void) const
{
	if (m_covers == NULL) return 0;

	return m_covers[m_range / 2].index;
}

void CCoverFlow::_setCurPos(u32 index)
{
	m_sweep = false;
	m_jump = 0;
	_loadAllCovers(index);
	_updateAllTargets(true);
}

bool CCoverFlow::_setCurPosToCurItem(const char *id, const char *filename, u32 sourceNumber, bool instant,
	u32 variant, u32 variantIdx)
{
	LockMutex lock(m_mutex);
	u32 i, curPos = _currentPos();

	if(m_items.empty() || (instant && m_covers == NULL))
		return false;
	/* by ID: a Riivolution mod or game app has its game's ID, so the first pass also matches
	   which entry it was (the game itself: neither); the second takes any entry with the ID */
	for(int pass = (strlen(filename) == 0 && strlen(id) > 0) ? 0 : 1; pass < 2; ++pass)
	{
		for(i = 0; i < m_items.size(); ++i)
		{
			const dir_discHdr *hdr = m_items[i].hdr;
			if(strlen(filename) > 0)
			{
				//homebrew folder or rom title.ext
				const char *name = strrchr(hdr->path, '/');
				if(name != NULL && strcasecmp(name + 1, filename) == 0)
					break;
				else if(strcmp(hdr->path, filename) == 0)// scummvm
					break;
			}
			else if(strlen(id) > 0)
			{
				if(strcasecmp(hdr->id, id) != 0)
					continue;
				if(pass == 1)
					break;
				bool shared = hdr->type == TYPE_WII_GAME && (hdr->settings[0] == RIIV_MOD_MAGIC || hdr->settings[0] == GAME_APP_MAGIC);
				if(variant == 0 ? !shared : (shared && hdr->settings[0] == variant && hdr->settings[1] == variantIdx))
					break;
			}
			else
			{
				if(hdr->settings[0] == sourceNumber)
					break;
			}
		}
		if(i < m_items.size())
			break;
	}
	if(i >= m_items.size())
		return false;
	m_jump = 0;
	m_sweep = false;
	if (instant)
	{
		_loadAllCovers(i);
		_updateAllTargets(true);
	}
	else
	{
		_setJump((int)i - (int)curPos);
	}
	return true;
}

void CCoverFlow::_updateAllTargets(bool instant)
{
	m_targetCameraPos = m_selected ? m_loSelected.camera : m_loNormal.camera;
	m_targetCameraAim = m_selected ? m_loSelected.cameraAim : m_loNormal.cameraAim;
	for (u32 i = 0; i < m_range; ++i)
		_updateTarget(i, instant);
}

void CCoverFlow::_updateTarget(int i, bool instant)
{
	SLayout &lo = m_selected ? m_loSelected : m_loNormal;
	int hcenter = m_columns / 2;
	int vcenter = m_rows / 2;
	int x = i / m_rows;
	int y = i % m_rows;
	CCover &cvr = m_covers[i];

	cvr.targetFocus = x == hcenter && y == vcenter ? 1.f : 0.f;
	// Left covers
	if (x < hcenter)
	{
		Vector3D deltaAngle(lo.leftDeltaAngle * (float)(hcenter - 1 - x));
		cvr.targetAngle = lo.leftAngle + deltaAngle;
		cvr.targetPos = lo.leftPos + lo.leftSpacer.rotateY(deltaAngle.y * 0.5f) * (float)(hcenter - 1 - x);
		cvr.targetScale = lo.leftScale;
		if (_invisibleCover(x, y))
		{
			cvr.targetColor = CColor(lo.endColor.r, lo.endColor.g, lo.endColor.b, 0);
			cvr.targetShadowColor = CColor(lo.shadowColorEnd.r, lo.shadowColorEnd.g, lo.shadowColorEnd.b, 0);
		}
		else
		{
			u8 a = (x - 1) * 0xFF / max(1, hcenter - 2);
			cvr.targetColor = CColor::interpolate(lo.endColor, lo.begColor, a);
			cvr.targetShadowColor = CColor::interpolate(lo.shadowColorEnd, lo.shadowColorBeg, a);
		}
		cvr.txtTargetAngle = m_loNormal.txtLeftAngle;
		cvr.txtTargetPos = m_loNormal.txtLeftPos;
		cvr.txtTargetColor = 0;
		cvr.txtColor = 0;//instant fade out if was displayed
		_titleFrame(cvr, m_loNormal.txtSideWidth, m_loNormal.txtSideStyle, false, instant);
	}
	// Right covers
	else if (x > hcenter)
	{
		Vector3D deltaAngle(lo.rightDeltaAngle * (float)(x - hcenter - 1));
		cvr.targetAngle = lo.rightAngle + deltaAngle;
		cvr.targetPos = lo.rightPos + lo.rightSpacer.rotateY(deltaAngle.y * 0.5f) * (float)(x - hcenter - 1);
		cvr.targetScale = lo.rightScale;
		if (_invisibleCover(x, y))
		{
			cvr.targetColor = CColor(lo.endColor.r, lo.endColor.g, lo.endColor.b, 0);
			cvr.targetShadowColor = CColor(lo.shadowColorEnd.r, lo.shadowColorEnd.g, lo.shadowColorEnd.b, 0);
		}
		else
		{
			u8 a = (m_columns - x - 2) * 0xFF / max(1, hcenter - 2);
			cvr.targetColor = CColor::interpolate(lo.endColor, lo.begColor, a);
			cvr.targetShadowColor = CColor::interpolate(lo.shadowColorEnd, lo.shadowColorBeg, a);
		}
		cvr.txtTargetAngle = m_loNormal.txtRightAngle;
		cvr.txtTargetPos = m_loNormal.txtRightPos;
		cvr.txtTargetColor = 0;
		cvr.txtColor = 0;//instant fade out if was displayed
		_titleFrame(cvr, m_loNormal.txtSideWidth, m_loNormal.txtSideStyle, false, instant);
	}
	// New center cover
	else if (y == vcenter)
	{
		cvr.targetColor = 0xFFFFFFFF;
		cvr.targetShadowColor = lo.shadowColorCenter;
		cvr.targetAngle = lo.centerAngle;
		cvr.targetPos = lo.centerPos;
		cvr.targetScale = lo.centerScale;
		cvr.txtTargetColor = 0xFF;
		cvr.txtTargetAngle = m_loNormal.txtCenterAngle;
		cvr.txtTargetPos = m_loNormal.txtCenterPos;
		_titleFrame(cvr, m_loNormal.txtCenterWidth, m_loNormal.txtCenterStyle, false, true);
	}
	else // Center of a row
	{
		cvr.targetColor = lo.begColor;
		cvr.targetShadowColor = lo.shadowColorBeg;
		cvr.targetAngle = lo.rowCenterAngle;
		cvr.targetPos = lo.rowCenterPos;
		cvr.targetScale = lo.rowCenterScale;
		cvr.txtTargetColor = 0;
		cvr.txtColor = 0;//instant fade out if was displayed
		if (y < vcenter)
		{
			cvr.txtTargetAngle = m_loNormal.txtLeftAngle;
			cvr.txtTargetPos = m_loNormal.txtLeftPos;
		}
		else // (y > vcenter)
		{
			cvr.txtTargetAngle = m_loNormal.txtRightAngle;
			cvr.txtTargetPos = m_loNormal.txtRightPos;
		}
		_titleFrame(cvr, m_loNormal.txtSideWidth, m_loNormal.txtSideStyle, false, instant);
	}
	// Top row
	if (y < vcenter)
	{
		Vector3D deltaAngle(lo.topDeltaAngle * (float)(vcenter - y - 1));
		cvr.targetAngle += lo.topAngle + deltaAngle;
		cvr.targetPos += lo.topSpacer.rotateX(deltaAngle.x * 0.5f) * (float)(vcenter - y);
		if (_invisibleCover(x, y))
		{
			cvr.targetColor = CColor(lo.endColor.r, lo.endColor.g, lo.endColor.b, 0);
			cvr.targetShadowColor = CColor(lo.shadowColorEnd.r, lo.shadowColorEnd.g, lo.shadowColorEnd.b, 0);
		}
		else
		{
			u8 a = (y - 1) * 0xFF / max(1, vcenter - 2);
			CColor c1(CColor::interpolate(lo.endColor, lo.begColor, a));
			cvr.targetColor = CColor::interpolate(c1, cvr.targetColor, 0x7F);
			CColor c2(CColor::interpolate(lo.shadowColorEnd, lo.shadowColorBeg, a));
			cvr.targetShadowColor = CColor::interpolate(c2, cvr.targetShadowColor, 0x7F);
		}
	}
	// Bottom row
	else if (y > vcenter)
	{
		Vector3D deltaAngle(lo.bottomDeltaAngle * (float)(y - vcenter - 1));
		cvr.targetAngle += lo.bottomAngle + deltaAngle;
		cvr.targetPos += lo.bottomSpacer.rotateX(deltaAngle.x * 0.5f) * (float)(y - vcenter);
		if (_invisibleCover(x, y))
		{
			cvr.targetColor = CColor(lo.endColor.r, lo.endColor.g, lo.endColor.b, 0);
			cvr.targetShadowColor = CColor(lo.shadowColorEnd.r, lo.shadowColorEnd.g, lo.shadowColorEnd.b, 0);
		}
		else
		{
			u8 a = (m_rows - y - 2) * 0xFF / max(1, vcenter - 2);
			CColor c1(CColor::interpolate(lo.endColor, lo.begColor, a));
			cvr.targetColor = CColor::interpolate(c1, cvr.targetColor, 0x7F);
			CColor c2(CColor::interpolate(lo.shadowColorEnd, lo.shadowColorBeg, a));
			cvr.targetShadowColor = CColor::interpolate(c2, cvr.targetShadowColor, 0x7F);
		}
	}
	else if (vcenter > 0 && !_invisibleCover(x, y) && x != hcenter)
	{
		cvr.targetColor = CColor::interpolate(lo.begColor, cvr.targetColor, 0x7F);
		cvr.targetShadowColor = CColor::interpolate(lo.shadowColorBeg, cvr.targetShadowColor, 0x7F);
	}
	// Mouse pointing: the pointed cover is lit. The title stays the centre cover's and the
	// other covers aren't dimmed (the layouts' color_off): only A moves to the pointed cover.
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		if (!m_selected && (u32)m_mouse[chan] < m_range && i == m_mouse[chan] && !_invisibleCover(x, y))
		{
			cvr.targetColor = 0xFFFFFFFF;
			cvr.targetShadowColor = lo.shadowColorCenter;
			cvr.targetFocus = 1.f;
		}
	// 
	if (instant)
		_instantTarget(i);
}

void CCoverFlow::_instantTarget(int i)
{
	CCover &cvr = m_covers[i];

	cvr.angle = cvr.targetAngle;
	cvr.pos = cvr.targetPos;
	cvr.scale = cvr.targetScale;
	cvr.color = cvr.targetColor;
	cvr.shadowColor = cvr.targetShadowColor;
	cvr.focus = cvr.targetFocus;
	cvr.txtAngle = cvr.txtTargetAngle;
	cvr.txtPos = cvr.txtTargetPos;
	cvr.txtColor = cvr.txtTargetColor;
}

bool CCoverFlow::_sortByPlayCount(CItem item1, CItem item2)
{
	return (item1.playcount == item2.playcount) ? _sortByAlpha(item1, item2) : item1.playcount > item2.playcount;
}

bool CCoverFlow::_sortByLastPlayed(CItem item1, CItem item2)
{
	return (item1.lastPlayed == item2.lastPlayed) ? _sortByPlayCount(item1, item2) : item1.lastPlayed > item2.lastPlayed;
}

bool CCoverFlow::_sortByGameID(CItem item1, CItem item2)
{
	u32 s = min(strlen(item1.hdr->id), strlen(item2.hdr->id));
	for(u32 k = 0; k < s; ++k)
	{
		if(toupper(item1.hdr->id[k]) > toupper(item2.hdr->id[k]))
			return false;
		else if(toupper(item1.hdr->id[k]) < toupper(item2.hdr->id[k]))
			return true;
	}

	return strlen(item1.hdr->id) < strlen(item2.hdr->id);
}

/* By sort key: the title folded (case, accents, leading "The"), with a mod, hack or extra
   disc placed right after its parent game; equal keys fall back to the titles. */
bool CCoverFlow::_sortByAlpha(CItem item1, CItem item2)
{
	if(item1.sortIdx < s_sortKeys.size() && item2.sortIdx < s_sortKeys.size())
	{
		int c = s_sortKeys[item1.sortIdx].compare(s_sortKeys[item2.sortIdx]);
		if(c != 0)
			return c < 0;
	}
	const wchar_t *first = item1.hdr->title;
	const wchar_t *second = item2.hdr->title;
	return wchar_cmp(first, second, wcslen(first), wcslen(second));
}

bool CCoverFlow::_sortByPlayers(CItem item1, CItem item2)
{
	if(item1.hdr->players == item2.hdr->players) return _sortByAlpha(item1, item2);
	return item1.hdr->players < item2.hdr->players;
}

bool CCoverFlow::_sortByWifiPlayers(CItem item1, CItem item2)
{
	if(item1.hdr->wifi == item2.hdr->wifi) return _sortByAlpha(item1, item2);
	return item1.hdr->wifi < item2.hdr->wifi;
}

bool CCoverFlow::_sortByBtnNumbers(CItem item1, CItem item2)
{
	if(item1.hdr->settings[0] == item2.hdr->settings[0]) return _sortByAlpha(item1, item2);
	return item1.hdr->settings[0] < item2.hdr->settings[0];
}

bool CCoverFlow::_sortByYear(CItem item1, CItem item2)
{
	if(item1.hdr->year == item2.hdr->year) return _sortByAlpha(item1, item2);
	return item1.hdr->year < item2.hdr->year;
}

bool CCoverFlow::_loadDefCovers(const string &imgsDir)
{
	if(m_pngLoadCover.empty() || TexHandle.fromImageFile(m_boxLoadingTexture, m_pngLoadCover.c_str(), GX_TF_CMPR, 32, 512) != TE_OK)
	{
		if(TexHandle.fromImageFile(m_boxLoadingTexture, fmt("%s/loading.png", imgsDir.c_str()), GX_TF_CMPR, 32, 512) != TE_OK)
			return false;
	}
	if(m_pngNoCover.empty() || TexHandle.fromImageFile(m_boxNoCoverTexture, m_pngNoCover.c_str(), GX_TF_CMPR, 32, 512) != TE_OK)
	{
		if(TexHandle.fromImageFile(m_boxNoCoverTexture, fmt("%s/nopic.png", imgsDir.c_str()), GX_TF_CMPR, 32, 512) != TE_OK)
			return false;
	}
	if(m_pngLoadCoverFlat.empty() || TexHandle.fromImageFile(m_flatLoadingTexture, m_pngLoadCoverFlat.c_str(), GX_TF_CMPR, 32, 512) != TE_OK)
	{
		if(TexHandle.fromImageFile(m_flatLoadingTexture, fmt("%s/flatloading.png", imgsDir.c_str()), GX_TF_CMPR, 32, 512) != TE_OK)
			return false;
	}
	if(m_pngNoCoverFlat.empty() || TexHandle.fromImageFile(m_flatNoCoverTexture, m_pngNoCoverFlat.c_str(), GX_TF_CMPR, 32, 512) != TE_OK)
	{
		if(TexHandle.fromImageFile(m_flatNoCoverTexture, fmt("%s/flatnopic.png", imgsDir.c_str()), GX_TF_CMPR, 32, 512) != TE_OK)
			return false;
	}
	m_defcovers_loaded = true;
	m_tintSharedOld = true;
	return true;
}

void CCoverFlow::changeTextures(const string &loadingPic, const string &loadingPicFlat, const string &noCoverPic, const string &noCoverPicFlat, const string &imgsDir)
{
	if(m_pngLoadCover == loadingPic && m_pngLoadCoverFlat == loadingPicFlat && m_pngNoCover == noCoverPic && m_pngNoCoverFlat == noCoverPicFlat)
		return;
	m_pngLoadCover = loadingPic;
	m_pngLoadCoverFlat = loadingPicFlat;
	m_pngNoCover = noCoverPic;
	m_pngNoCoverFlat = noCoverPicFlat;
	if(!m_defcovers_loaded)
		return;// start() will
	m_defcovers_loaded = false;
	_loadDefCovers(imgsDir);// the menu's thread, which also draws them
	_tintSharedTextures();
}

bool CCoverFlow::start(const string &m_imgsDir)
{
	if (m_items.empty()) return true;

	/* sort coverflow items list based on sort type */
	if (m_sorting == SORT_ALPHA)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByAlpha);
	else if (m_sorting == SORT_PLAYCOUNT)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByPlayCount);
	else if (m_sorting == SORT_LASTPLAYED)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByLastPlayed);
	else if (m_sorting == SORT_GAMEID)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByGameID);
	else if (m_sorting == SORT_PLAYERS)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByPlayers);
	else if (m_sorting == SORT_WIFIPLAYERS)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByWifiPlayers);
	else if (m_sorting == SORT_BTN_NUMBERS)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByBtnNumbers);
	else if (m_sorting == SORT_YEAR)
		sort(m_items.begin(), m_items.end(), CCoverFlow::_sortByYear);

	/* load the colored skin/spine images if not already done */
	if(!m_dvdskin_loaded)
	{
		if(TexHandle.fromImageFile(m_dvdSkin, fmt("%s/dvdskin.png", m_imgsDir.c_str())) != TE_OK)
			return false;
		if(TexHandle.fromImageFile(m_dvdSkin_Red, fmt("%s/dvdskin_red.png", m_imgsDir.c_str())) != TE_OK)
			return false;
		if(TexHandle.fromImageFile(m_dvdSkin_Black, fmt("%s/dvdskin_black.png", m_imgsDir.c_str())) != TE_OK)
			return false;
		if(TexHandle.fromImageFile(m_dvdSkin_Yellow, fmt("%s/dvdskin_yellow.png", m_imgsDir.c_str())) != TE_OK)
			return false;
		if(TexHandle.fromImageFile(m_dvdSkin_GreenOne, fmt("%s/dvdskin_greenone.png", m_imgsDir.c_str())) != TE_OK)
			return false;
		if(TexHandle.fromImageFile(m_dvdSkin_GreenTwo, fmt("%s/dvdskin_greentwo.png", m_imgsDir.c_str())) != TE_OK)
			return false;
		if(TexHandle.fromImageFile(m_dvdSkin_Clear, fmt("%s/dvdskin_clear.png", m_imgsDir.c_str())) != TE_OK)
			return false;
		m_dvdskin_loaded = true;
		m_tintSharedOld = true;
	}
	/* load the no pic or loading cover images if not already done */
	if(!m_defcovers_loaded && !_loadDefCovers(m_imgsDir))
		return false;
	if(m_tintSharedOld)
		_tintSharedTextures();

	/* allocate enough memory for the covers list (m_covers) based on rows * columns (m_range) */
	if(m_covers != NULL)
		MEM2_free(m_covers);
	m_covers = NULL;
	if(m_range > 0)
	{
		m_covers = (CCover*)MEM2_alloc(sizeof(CCover) * m_range);
		for(size_t i = 0; i < m_range; ++i)
			m_covers[i] = *(new(m_covers+i) CCover);
	}
	m_jump = 0;
	m_sweep = false;
	_pickBetween();
	m_selected = false;
	m_moved = true;
	return true;
}

/* The games are in a line: a step past an end goes to the other end, back past the flow; with a game open it goes
   nowhere. */
void CCoverFlow::_step(int dir, u32 step)
{
	if (m_covers == NULL || m_items.empty()) return;
	if (m_sweep || m_jump != 0 || m_delay > 0) return;

	LockMutex lock(m_mutex);
	const int to = m_covers[m_range / 2].line + dir * (int)step;
	if (to < 0 || to >= (int)m_items.size())
	{
		if (!m_selected)
			_startSweep(loopNum(to, m_items.size()));
	}
	else if (dir < 0)
		_left(m_minDelay, step);
	else
		_right(m_minDelay, step);
}

void CCoverFlow::up(void)
{
	_step(-1, 1);
}

void CCoverFlow::down(void)
{
	_step(1, 1);
}

void CCoverFlow::left(void)
{
	_step(-1, m_rows >= 3 ? m_rows - 2 : 1);
}

void CCoverFlow::right(void)
{
	_step(1, m_rows >= 3 ? m_rows - 2 : 1);
}

void CCoverFlow::_left(int repeatDelay, u32 step)
{
	int prev, arrStep;

	if (m_delay > 0) return;

	m_moved = true;
	m_delay = repeatDelay;
	m_covers[m_range / 2].angle += _coverMovesA();
	m_covers[m_range / 2].pos += _coverMovesP();
	if (m_rows >= 3)
	{
		prev = m_covers[m_range / 2].line;
		// Shift the array to the right
		arrStep = step % (m_rows - 2) + (step / (m_rows - 2)) * m_rows;
		for (int i = (int)m_range - 1; i >= arrStep; --i)
			m_covers[i] = m_covers[i - arrStep];
		_loadAllCovers(prev - (int)step);
		_updateAllTargets();
		if (arrStep % m_rows != 0)
			for (u32 i = 0; i < m_columns; ++i)
				_instantTarget(i * m_rows);
		if (arrStep / m_rows != 0)
			for (u32 i = 0; i < m_rows; ++i)
				_instantTarget(i);
	}
	else
	{
		prev = m_covers[0].line;
		// Shift the array to the right
		for (int i = (int)m_range - 1; i > 0; --i)
			m_covers[i] = m_covers[i - 1];
		_loadCover(0, prev - (int)step);
		_updateAllTargets();
		_instantTarget(0);
	}
	_playSound(m_flipSound);
	m_covers[m_range / 2].angle -= _coverMovesA();
	m_covers[m_range / 2].pos -= _coverMovesP();
}

void CCoverFlow::_right(int repeatDelay, u32 step)
{
	int prev, arrStep;

	if (m_delay > 0) return;

	m_moved = true;
	m_delay = repeatDelay;
	m_covers[m_range / 2].angle += _coverMovesA();
	m_covers[m_range / 2].pos += _coverMovesP();
	if (m_rows >= 3)
	{
		prev = m_covers[m_range / 2].line;
		// Shift the array to the left
		arrStep = step % (m_rows - 2) + (step / (m_rows - 2)) * m_rows;
		for (u32 i = 0; i < m_range - arrStep; ++i)
			m_covers[i] = m_covers[i + arrStep];
		_loadAllCovers(prev + (int)step);
		_updateAllTargets();
		if (arrStep % m_rows != 0)
			for (u32 i = 0; i < m_columns; ++i)
				_instantTarget(i * m_rows + m_rows - 1);
		if (arrStep / m_rows != 0)
			for (u32 i = 0; i < m_rows; ++i)
				_instantTarget(i + (m_columns - 1) * m_rows);
	}
	else
	{
		prev = m_covers[m_range - 1].line;
		// Shift the array to the left
		for (u32 i = 0; i < m_range - 1; ++i)
			m_covers[i] = m_covers[i + 1];
		_loadCover(m_range - 1, prev + (int)step);
		_updateAllTargets();
		_instantTarget(m_range - 1);
	}
	_playSound(m_flipSound);
	m_covers[m_range / 2].angle -= _coverMovesA();
	m_covers[m_range / 2].pos -= _coverMovesP();
}

void CCoverFlow::mouse(int chan, int x, int y)
{
	if (m_covers == NULL || m_sweep) return;// nothing to point at in a sweep

	int m = m_mouse[chan];
	if (x < 0 || y < 0)
		m_mouse[chan] = -1;
	else
	{
		m_vid.prepareStencil();
		_draw(CCoverFlow::CFDR_STENCIL, false, false);
		m_vid.renderStencil();
		m_mouse[chan] = m_vid.stencilVal(x, y) - 1;
	}
	if (m != m_mouse[chan])
	{
		if ((u32)m_mouse[chan] < m_range && m_mouse[chan] >= 0)
			_playSound(m_hoverSound);
		_updateAllTargets();
	}
}

bool CCoverFlow::mouseOver(int x, int y)
{
	if (m_covers == NULL) return false;

	m_vid.prepareStencil();
	_draw(CCoverFlow::CFDR_STENCIL, false, false);
	m_vid.renderStencil();
	m_vid.prepareStencil();
	_draw(CCoverFlow::CFDR_STENCIL, false, false);
	m_vid.renderStencil();
	return m_vid.stencilVal(x, y) == (int)m_range / 2 + 1;
}

void CCoverFlow::setSelected(int i)
{
	LockMutex lock(m_mutex);
	m_sweep = false;
	m_jump = 0;
	m_moved = true;
	_loadAllCovers(i);
	_updateAllTargets(true);
	select();
}

/* left() (-1) or right() (1) would go past an end of the line */
bool CCoverFlow::atEnd(int dir) const
{
	if (m_covers == NULL) return true;
	const int to = m_covers[m_range / 2].line + dir * (m_rows >= 3 ? (int)m_rows - 2 : 1);
	return to < 0 || to >= (int)m_items.size();
}

/* A screen of covers on, or as far as the line goes; from its end to the other one. */
void CCoverFlow::_page(int dir)
{
	if (m_covers == NULL || m_items.empty() || m_sweep) return;

	LockMutex lock(m_mutex);
	const int step = m_rows >= 3 ? (int)max(1u, m_columns - 2) * ((int)m_rows - 2) : (int)max(1u, m_range / 2);
	const int last = (int)m_items.size() - 1;
	const int cur = _currentPos();
	const int from = cur + m_jump;
	if (from == (dir < 0 ? 0 : last))
	{
		if (!m_selected)
			_startSweep(last - from);
	}
	else
		_setJump(min(max(from + dir * step, 0), last) - cur);
}

void CCoverFlow::pageUp(void)
{
	_page(-1);
}

void CCoverFlow::pageDown(void)
{
	_page(1);
}

void CCoverFlow::flip(bool force, bool f)
{
	if (m_covers == NULL || !m_selected) return;
	LockMutex lock(m_mutex);

	CCoverFlow::CCover &cvr = m_covers[m_range / 2];
	if (!force)
		f = m_loSelected.centerAngle == cvr.targetAngle && m_loSelected.centerPos == cvr.targetPos && m_loSelected.centerScale == cvr.targetScale;
	if (f)
	{
		cvr.targetPos = m_loSelected.centerPos + m_flipCoverPos;
		cvr.targetAngle = m_loSelected.centerAngle + m_flipCoverAngle;
		cvr.targetScale = m_loSelected.centerScale * m_flipCoverScale;
		cvr.txtTargetColor = m_flipCoverPos == Vector3D(0.f, 0.f, 0.f) ? 0xFF : 0;
	}
	else
	{
		cvr.targetPos = m_loSelected.centerPos;
		cvr.targetAngle = m_loSelected.centerAngle;
		cvr.targetScale = m_loSelected.centerScale;
		cvr.txtTargetColor = 0xFF;
	}
}

bool CCoverFlow::_invisibleCover(u32 x, u32 y)
{
	return (m_rows > 1 && (y == 0 || y == m_rows - 1)) || x == 0 || x == m_columns - 1;
}

void CCoverFlow::_loadAllCovers(int i)
{
	int r = (int)m_rows;
	int c = (int)m_columns;

	i = loopNum(i, m_items.size());// the centre cover is always there
	if (m_rows >= 3)
		for (int j = 0; j < r; ++j)
			for (int k = 0; k < c; ++k)
				_loadCover(j + k * r, i + (j - r / 2) + (k - c / 2) * (r - 2));
	else
		for (int k = 0; k < (int)m_range; ++k)
			_loadCover(k, i + k - (int)m_range / 2);
}

void CCoverFlow::_setJump(int j)
{
	const int cur = _currentPos();
	m_sweep = false;
	_loadAllCovers(cur);
	m_jump = loopNum(cur + j, m_items.size()) - cur;// along the line, never past its ends
	if (m_jump == 0)
		_updateAllTargets();
}

void CCoverFlow::_completeJump(void)
{
	m_sweep = false;
	_loadAllCovers((int)m_covers[m_range / 2].index + m_jump);
	m_jump = 0;
}

void CCoverFlow::nextLetter(wchar_t *c)
{
	if (m_covers == NULL)
	{
		c[0] = L'\0';
		return;
	}

	if (m_sorting == SORT_WIFIPLAYERS || m_sorting == SORT_PLAYERS)
		return nextPlayers(m_sorting == SORT_WIFIPLAYERS, c);

	if (m_sorting == SORT_GAMEID)
		return nextID(c);

	if (m_sorting == SORT_YEAR)
		return nextYear(c);
		
	LockMutex lock(m_mutex);

	u32 i, j = 0, k = 0, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();

	while (!iswalnum(m_items[curPos].hdr->title[j]) && m_items[curPos].hdr->title[j+1] != L'\0') j++;
	c[0] = upperCaseWChar(m_items[curPos].hdr->title[j]);

	for (i = 1; i < n; ++i)
	{
		k = 0;
		while (!iswalnum(m_items[loopNum(curPos + i, n)].hdr->title[k]) && m_items[loopNum(curPos + i, n)].hdr->title[k+1] != L'\0') k++;
		if (upperCaseWChar(m_items[loopNum(curPos + i, n)].hdr->title[k]) != c[0])
			break;
	}
	if (i < n)
	{
		_setJump(i);
		c[0] = upperCaseWChar(m_items[loopNum(curPos + i, n)].hdr->title[k]);
	}
	_updateAllTargets();
}

void CCoverFlow::prevLetter(wchar_t *c)
{
	if (m_covers == NULL)
	{
		c[0] = L'\0';
		return;
	}

	if (m_sorting == SORT_WIFIPLAYERS || m_sorting == SORT_PLAYERS)
		return prevPlayers(m_sorting == SORT_WIFIPLAYERS, c);

	if (m_sorting == SORT_GAMEID)
		return prevID(c);
		
	if (m_sorting == SORT_YEAR)
		return prevYear(c);

	LockMutex lock(m_mutex);
	u32 i, j = 0, k = 0, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();
	
	while (!iswalnum(m_items[curPos].hdr->title[j]) && m_items[curPos].hdr->title[j+1] != L'\0') j++;
	c[0] = upperCaseWChar(m_items[curPos].hdr->title[j]);

	for (i = 1; i < n; ++i)
	{
		k = 0;
		while (!iswalnum(m_items[loopNum(curPos - i, n)].hdr->title[k]) && m_items[loopNum(curPos - i, n)].hdr->title[k+1] != L'\0') k++;
		if (upperCaseWChar(m_items[loopNum(curPos - i, n)].hdr->title[k]) != c[0])
		{
			c[0] = upperCaseWChar(m_items[loopNum(curPos - i, n)].hdr->title[k]);
			while(i < n)
			{
				++i;
				k = 0;
				while (!iswalnum(m_items[loopNum(curPos - i, n)].hdr->title[k]) && m_items[loopNum(curPos - i, n)].hdr->title[k+1] != L'\0') k++;
				if(upperCaseWChar(m_items[loopNum(curPos - i, n)].hdr->title[k]) != c[0])
					break;
			}
			i--;
			break;
		}
	}

	if (i < n)
	{
		_setJump(-i);
		k = 0;
		while (!iswalnum(m_items[loopNum(curPos - i, n)].hdr->title[k]) && m_items[loopNum(curPos - i, n)].hdr->title[k+1] != L'\0') k++;
		c[0] = upperCaseWChar(m_items[loopNum(curPos - i, n)].hdr->title[k]);
	}

	_updateAllTargets();
}

void CCoverFlow::nextYear(wchar_t *c)
{
	LockMutex lock(m_mutex);
	u32 i, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();
	int year = m_items[curPos].hdr->year;

	for (i = 1; i < n; ++i)
		if (m_items[loopNum(curPos + i, n)].hdr->year != year)
			break;

	if (i < n)
	{
		_setJump(i);
		year = m_items[loopNum(curPos + i, n)].hdr->year;
	}

	char y[5] = {0 ,0 ,0 ,0, 0};
	itoa(year, y, 10);
	mbstowcs(c, y, strlen(y));

	_updateAllTargets();
}

void CCoverFlow::prevYear(wchar_t *c)
{
	LockMutex lock(m_mutex);
	u32 i, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();
	int year = m_items[curPos].hdr->year;

	for (i = 1; i < n; ++i)
		if (m_items[loopNum(curPos - i, n)].hdr->year != year)
		{
			year = m_items[loopNum(curPos - i, n)].hdr->year;
			while(i < n && (m_items[loopNum(curPos - i, n)].hdr->year == year)) ++i;
			i--;
			break;
		}

	if (i < n)
	{
		_setJump(-i);
		year = m_items[loopNum(curPos - i, n)].hdr->year;
	}

	char y[5] = {0 ,0 ,0 ,0, 0};
	itoa(year, y, 10);
	mbstowcs(c, y, strlen(y));

	_updateAllTargets();
}

void CCoverFlow::nextPlayers(bool wifi, wchar_t *c)
{
	LockMutex lock(m_mutex);
	u32 i, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();
	int players = wifi ? m_items[curPos].hdr->wifi : m_items[curPos].hdr->players;

	for (i = 1; i < n; ++i)
		if ((wifi ? m_items[loopNum(curPos + i, n)].hdr->wifi : m_items[loopNum(curPos + i, n)].hdr->players) != players)
			break;

	if (i < n)
	{
		_setJump(i);
		players = wifi ? m_items[loopNum(curPos + i, n)].hdr->wifi : m_items[loopNum(curPos + i, n)].hdr->players;
	}

	char p[2] = {0 ,0};
	itoa(players, p, 10);
	mbstowcs(c, p, strlen(p));

	_updateAllTargets();
}

void CCoverFlow::prevPlayers(bool wifi, wchar_t *c)
{
	LockMutex lock(m_mutex);
	u32 i, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();
	int players = wifi ? m_items[curPos].hdr->wifi : m_items[curPos].hdr->players;

	for (i = 1; i < n; ++i)
		if ((wifi ? m_items[loopNum(curPos - i, n)].hdr->wifi : m_items[loopNum(curPos - i, n)].hdr->players) != players)
		{
			players = wifi ? m_items[loopNum(curPos - i, n)].hdr->wifi : m_items[loopNum(curPos - i, n)].hdr->players;
			while(i < n && (wifi ? m_items[loopNum(curPos - i, n)].hdr->wifi : m_items[loopNum(curPos - i, n)].hdr->players) == players) ++i;
			i--;
			break;
		}

	if (i < n)
	{
		_setJump(-i);
		players = wifi ? m_items[loopNum(curPos - i, n)].hdr->wifi : m_items[loopNum(curPos - i, n)].hdr->players;
	}

	char p[2] = {0 ,0};
	itoa(players, p, 10);
	mbstowcs(c, p, strlen(p));

	_updateAllTargets();
}

void CCoverFlow::nextID(wchar_t *c)
{
	LockMutex lock(m_mutex);
	u32 i, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();
	char *system = m_items[curPos].hdr->id;

	for (i = 1; i < n; ++i)
		if (m_items[loopNum(curPos + i, n)].hdr->id[0] != system[0])
			break;

	if (i < n)
	{
		_setJump(i);
		system = m_items[loopNum(curPos + i, n)].hdr->id;
	}

	system[1] = '\0';// wouldn't this ruin the 4 or 6 digit ID for m_items since system is a pointer? 
	// the above isn't really needed for mbstowcs which copies only 1 character and c[1] is already 0
	mbstowcs(c, system, 1);

	_updateAllTargets();
}

void CCoverFlow::prevID(wchar_t *c)
{
	LockMutex lock(m_mutex);
	u32 i, n = m_items.size();

	_completeJump();
	u32 curPos = _currentPos();
	char *system = m_items[curPos].hdr->id;

	for(i = 1; i < n; ++i)
		if(m_items[loopNum(curPos - i, n)].hdr->id[0] != system[0])
		{
			system = m_items[loopNum(curPos - i, n)].hdr->id;
			while(i < n && m_items[loopNum(curPos - i, n)].hdr->id[0] == system[0]) ++i;
			i--;
			break;
		}

	if (i < n)
	{
		_setJump(-i);
		system = m_items[loopNum(curPos - i, n)].hdr->id;
	}

	system[1] = '\0';
	mbstowcs(c, system, 1);

	_updateAllTargets();
}

void CCoverFlow::_coverTick(int i)
{
	float speed = m_selected ? m_selected_speed : m_normal_speed;
	Vector3D posDist(m_covers[i].targetPos - m_covers[i].pos);

	if (posDist.sqNorm() < 0.5f)
		speed *= 0.5f;
	m_covers[i].angle += (m_covers[i].targetAngle - m_covers[i].angle) * speed;
	m_covers[i].pos += posDist * speed;
	m_covers[i].scale += (m_covers[i].targetScale - m_covers[i].scale) * speed;
	if (m_covers[i].color != m_covers[i].targetColor)
	{
		CColor c(m_covers[i].color);
		m_covers[i].color = CColor::interpolate(c, m_covers[i].targetColor, 0x20);
		if (m_covers[i].color == c)	// If the interpolation doesn't do anything because of numerical approximation, force the target color
			m_covers[i].color = m_covers[i].targetColor;
	}
	if (m_covers[i].shadowColor != m_covers[i].targetShadowColor)
	{
		CColor c(m_covers[i].shadowColor);
		m_covers[i].shadowColor = CColor::interpolate(c, m_covers[i].targetShadowColor, 0x20);
		if (m_covers[i].shadowColor == c)	// If the interpolation doesn't do anything because of numerical approximation, force the target color
			m_covers[i].shadowColor = m_covers[i].targetShadowColor;
	}
	/* its own colours come and go at the speed the covers move */
	m_covers[i].focus += (m_covers[i].targetFocus - m_covers[i].focus) * (m_selected ? m_selected_speed : m_normal_speed);
	if (fabsf(m_covers[i].targetFocus - m_covers[i].focus) < 0.015f)
		m_covers[i].focus = m_covers[i].targetFocus;
	m_covers[i].txtAngle += (m_covers[i].txtTargetAngle - m_covers[i].txtAngle) * speed;
	m_covers[i].txtPos += (m_covers[i].txtTargetPos - m_covers[i].txtPos) * speed;
	int colorDist = (int)m_covers[i].txtTargetColor - (int)m_covers[i].txtColor;
	m_covers[i].txtColor += abs(colorDist) >= 8 ? (u8)(colorDist / 8) : (u8)colorDist;
	m_covers[i].title.tick();
	/* a cover shows only once its texture (or the no-cover art) is fully loaded, fading in */
	CItem &item = m_items[m_covers[i].index];
	if (item.state == STATE_Loading)
		item.fade = 0;
	else if (item.fade < 0xFF)
		item.fade = item.fade > 0xFF - 0x20 ? 0xFF : item.fade + 0x20;
}

void CCoverFlow::_unselect(void)
{
	if (m_selected)
	{
		m_cameraPos += _cameraMoves();
		m_covers[m_range / 2].angle += _coverMovesA();
		m_covers[m_range / 2].pos += _coverMovesP();
		m_selected = false;
		m_covers[m_range / 2].angle -= _coverMovesA();
		m_covers[m_range / 2].pos -= _coverMovesP();
		m_cameraPos -= _cameraMoves();
	}
}

void CCoverFlow::_jump(void)
{
	int step, delay = 4;// a page or letter jump: half the speed it was (2)

	if (m_rows >= 3)
		step = (u32)abs(m_jump) < m_rows - 2 ? 1 : m_rows - 2;// never past the end of the line
	else
		// Cheat and skip covers we wouldn't see anyway
		// This means the jump shouldn't be modified before it's done completely
		step = (u32)abs(m_jump) > m_range + 1 ? abs(m_jump) - (m_range + 1) : 1;
	if (m_jump < 0)
	{
		_left(delay, step);
		m_jump += step;
	}
	else if (m_jump > 0)
	{
		_right(delay, step);
		m_jump -= step;
	}
}

/* The games of a long flow that pass by between its two ends: some from all over it, others each time. */
void CCoverFlow::_pickBetween(void)
{
	const int n = (int)m_items.size() - 2 * SWEEP_KEEP;
	int last = -1;
	for (int k = 0; k < SWEEP_BETWEEN; ++k)
	{
		if (n >= SWEEP_BETWEEN)
			last = min(max((k * n + (int)((rand() + gettick()) % (u32)n)) / SWEEP_BETWEEN, last + 1), n - 1);
		m_between[k] = n >= SWEEP_BETWEEN ? SWEEP_KEEP + last : 0;
	}
}

bool CCoverFlow::_isBetween(u32 item) const
{
	for (int k = 0; k < SWEEP_BETWEEN; ++k)
		if (m_between[k] == item)
			return true;
	return false;
}

/* The game q places on from where the sweep began (behind it: below 0): those around both of its
   ends are the ones that are there, so nothing changes in the middle of the view. */
int CCoverFlow::_sweepItem(int q) const
{
	const int length = m_sweepColumns * (m_rows >= 3 ? (int)m_rows - 2 : 1);
	if (q < SWEEP_KEEP || abs(m_sweepTo - m_sweepFrom) == length)
		return m_sweepFrom + m_sweepDir * q;
	if (q > length - SWEEP_KEEP)
		return m_sweepTo + m_sweepDir * (q - length);
	return m_sweepBetween[(q - SWEEP_KEEP) % SWEEP_BETWEEN];
}

/* The covers for the columns that have passed. One that's now another game, with nothing of it
   having moved there (far from the centre when the sweep begins), fades in. */
void CCoverFlow::_sweepCovers(void)
{
	const int row = m_rows >= 3 ? (int)m_rows - 2 : 1;
	for (int i = 0; i < (int)m_range; ++i)
	{
		const int place = i % (int)m_rows - (int)m_rows / 2 + (i / (int)m_rows - (int)m_columns / 2) * row;
		const int item = _sweepItem(m_sweepDir * place + m_sweepDone * row);
		if (m_sweepDone == 0 && item != m_covers[i].line)
		{
			m_covers[i].color.a = 0;
			m_covers[i].shadowColor.a = 0;
		}
		_loadCover(i, item, false);
	}
}

/* From one end of the line to the other: the flow passes by, slow at the start and at the end. The
   covers aren't eased towards their places as in a step, they are put between them. m_jump stays
   what's left to go, so everything that waits for a jump to end waits for this too. */
void CCoverFlow::_startSweep(int to)
{
	const int row = m_rows >= 3 ? (int)m_rows - 2 : 1;
	const int cur = _currentPos();
	const int columns = (to - cur) / row;// what's left over goes in steps afterwards
	if (abs(columns) < 2)
	{
		_setJump(to - cur);
		return;
	}
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		m_mouse[chan] = -1;
	_loadAllCovers(cur);
	_updateAllTargets();
	m_jump = to - cur;
	m_sweepFrom = cur;
	m_sweepTo = cur + columns * row;
	m_sweepDir = columns < 0 ? -1 : 1;
	m_sweepColumns = min(abs(columns), max((SWEEP_GAMES - 1) / row, 2));
	m_sweepDone = 0;
	m_sweepTime = 0;
	m_sweepLength = 16 + m_sweepColumns * 5 / 2;
	m_sweepSound = 0;
	m_sweepBlend = 0.2f;
	/* the games between: the picked ones, or for one that isn't loaded yet one near an end that is */
	for (int k = 0; k < SWEEP_BETWEEN; ++k)
	{
		const int picked = m_between[m_sweepDir > 0 ? k : SWEEP_BETWEEN - 1 - k];
		m_sweepBetween[k] = picked;
		for (int t = -1; t < 32; ++t)
		{
			const int away = SWEEP_KEEP + t / 2;
			const int item = t < 0 ? picked : ((t & 1) ? cur + m_sweepDir * away : m_sweepTo - m_sweepDir * away);
			bool good = item >= 0 && item < (int)m_items.size() && m_items[item].state == STATE_Ready
				&& abs(item - cur) >= SWEEP_KEEP && abs(item - m_sweepTo) >= SWEEP_KEEP;
			for (int u = 0; u < k && good; ++u)
				good = m_sweepBetween[u] != item;
			if (good)
			{
				m_sweepBetween[k] = item;
				break;
			}
		}
	}
	_sweepCovers();
	m_covers[m_range / 2].angle += _coverMovesA();
	m_covers[m_range / 2].pos += _coverMovesP();
	m_sweep = true;
	m_moved = true;// the covers of the other end are loaded from now on
}

void CCoverFlow::_sweepTick(void)
{
	const int dir = m_sweepDir;
	const int range = m_range;
	const int center = range / 2;

	++m_sweepTime;
	const float time = min((float)m_sweepTime / (float)m_sweepLength, 1.f);
	const float at = (float)m_sweepColumns * time * time * (3.f - 2.f * time);
	const int done = (int)(at + 0.5f);
	const float part = at - (float)done;// -0.5 to 0.5 of a column past the one in the centre
	if (m_sweepSound > 0)
		--m_sweepSound;
	if (done != m_sweepDone)
	{
		/* each cover goes on from where it is, in its new column */
		const int shift = dir * (done - m_sweepDone) * (int)m_rows;
		for (int k = 0; k < range && m_sweepBlend < 1.f; ++k)
		{
			const int i = dir > 0 ? k : range - 1 - k;
			CCover &cvr = m_covers[i];
			if (i + shift < 0 || i + shift >= range)
			{
				_instantTarget(i);
				continue;
			}
			const CCover &from = m_covers[i + shift];
			cvr.angle = from.angle;
			cvr.pos = from.pos;
			cvr.scale = from.scale;
			cvr.color = from.color;
			cvr.shadowColor = from.shadowColor;
			cvr.focus = from.focus;
		}
		const int to = m_covers[center].line + m_jump;
		m_sweepDone = done;
		_sweepCovers();
		m_jump = to - m_covers[center].line;
		if (m_sweepSound == 0)
		{
			_playSound(m_flipSound);
			m_sweepSound = 6;
		}
	}
	/* between its column's place and the next one's */
	const int next = (part * dir > 0.f ? -1 : 1) * (int)m_rows;
	const float w = fabsf(part);
	const Vector3D moveA(_coverMovesA());
	const Vector3D moveP(_coverMovesP());
	for (int i = 0; i < range; ++i)
	{
		CCover &cvr = m_covers[i];
		const int n = i + next < 0 || i + next >= range ? i : i + next;
		const CCover &other = m_covers[n];
		Vector3D angle(cvr.targetAngle + (other.targetAngle - cvr.targetAngle) * w);
		Vector3D pos(cvr.targetPos + (other.targetPos - cvr.targetPos) * w);
		if (i == center || n == center)
		{
			const float c = i == center ? 1.f - w : w;
			angle += moveA * c;
			pos += moveP * c;
		}
		const Vector3D scale(cvr.targetScale + (other.targetScale - cvr.targetScale) * w);
		const u8 mix = (u8)(w * 255.f);
		const u8 blend = (u8)(m_sweepBlend * 255.f);
		cvr.angle += (angle - cvr.angle) * m_sweepBlend;
		cvr.pos += (pos - cvr.pos) * m_sweepBlend;
		cvr.scale += (scale - cvr.scale) * m_sweepBlend;
		cvr.color = CColor::interpolate(cvr.color, CColor::interpolate(cvr.targetColor, other.targetColor, mix), blend);
		cvr.shadowColor = CColor::interpolate(cvr.shadowColor, CColor::interpolate(cvr.targetShadowColor, other.targetShadowColor, mix), blend);
		cvr.focus += (cvr.targetFocus + (other.targetFocus - cvr.targetFocus) * w - cvr.focus) * m_sweepBlend;
		cvr.txtColor = 0;// the title comes back at the end
		CItem &item = m_items[cvr.index];
		item.fade = item.state == STATE_Loading ? 0 : 0xFF;
	}
	m_sweepBlend = min(m_sweepBlend + 0.08f, 1.f);
	if (m_sweepTime < m_sweepLength)
		return;
	m_covers[center].angle -= moveA;
	m_covers[center].pos -= moveP;
	m_sweep = false;// first: the draw adds them again
	m_moved = true;
	m_delay = m_minDelay;
	for (int i = 0; i < range; ++i)// as at the start: other games far from the centre fade in
	{
		const int place = i % (int)m_rows - (int)m_rows / 2 + (i / (int)m_rows - (int)m_columns / 2) * (m_rows >= 3 ? (int)m_rows - 2 : 1);
		if (m_covers[i].line != m_sweepTo + place)
		{
			m_covers[i].color.a = 0;
			m_covers[i].shadowColor.a = 0;
		}
	}
	_loadAllCovers(m_sweepTo);
	_updateAllTargets();
	_pickBetween();
}

void CCoverFlow::tick(void)
{
	if (m_covers == NULL) return;

	LockMutex lock(m_mutex);
	++m_tickCount;
	if (m_sweep)
		_sweepTick();
	else
	{
		if (m_delay > 0)
			--m_delay;
		else
			_jump();
		for (u32 i = 0; i < m_range; ++i)
			_coverTick(i);
	}
	m_cameraPos += (m_targetCameraPos - m_cameraPos) * 0.2f;
	m_cameraAim += (m_targetCameraAim - m_cameraAim) * 0.2f;
}

struct SWFCHeader
{
	u8 newFmt : 1;	// Was 0 in beta
	u8 full : 1;
	u8 cmpr : 1;
	u8 zipped : 1;
	u8 backCover : 1;
	u16 width;
	u16 height;
	u8 maxLOD;
	u16 backWidth;
	u16 backHeight;
	u8 backMaxLOD;
public:
	u32 getWidth(void) const { return width * 4; }
	u32 getHeight(void) const { return height * 4; }
	u32 getBackWidth(void) const { return backWidth * 4; }
	u32 getBackHeight(void) const { return backHeight * 4; }
	u32 artWidth(void) const { return backCover ? 0 : backWidth; }// 0 in caches made before this was kept
	u32 artHeight(void) const { return backCover ? 0 : backHeight; }
	SWFCHeader(void)
	{
		memset(this, 0, sizeof *this);
	}
	SWFCHeader(const TexData &tex, bool f, bool z, const TexData &backTex = TexData())
	{
		newFmt = 1;
		full = f ? 1 : 0;
		cmpr = tex.format == GX_TF_CMPR ? 1 : 0;
		zipped = z ? 1 : 0;
		width = tex.width / 4;
		height = tex.height / 4;
		maxLOD = tex.maxLOD;
		backCover = !!backTex.data ? 1 : 0;
		/* no back cover is ever stored, so the back size fields keep the size of the image the
		   texture was made from (the texture itself is resized to a power of 2): see artWidth() */
		backWidth = backCover ? backTex.width / 4 : tex.srcWidth;
		backHeight = backCover ? backTex.height / 4 : tex.srcHeight;
		backMaxLOD = backTex.maxLOD;
	}
};

/* After the texture a cache file made since 2026-12-16 holds this: CRCs of the whole texture
   and of the part a low quality load reads (its end), so a load can tell its data is the data
   that was written. Earlier files have none and are checked by their size only. WiiFlow builds
   without it read the texture by its size and ignore what follows. */
struct SWFCTrailer
{
	u32 magic;// WFC_TRAILER_MAGIC
	u32 crcFull;
	u32 crcLQ;
};
static const u32 WFC_TRAILER_MAGIC = 0x5746434B;// "WFCK"

/* the length of the end of a texture that a low quality load reads */
static u32 wfcLQLength(const TexData &full)
{
	TexData lq;
	lq.format = full.format;
	lq.width = full.width;
	lq.height = full.height;
	lq.maxLOD = full.maxLOD;
	while(lq.width > 512 && lq.height > 512 && lq.maxLOD > 0)// as _calcTexLQLOD
	{
		--lq.maxLOD;
		lq.width >>= 1;
		lq.height >>= 1;
	}
	return fixGX_GetTexBufferSize(lq.width, lq.height, lq.format, lq.maxLOD > 0 ? GX_TRUE : GX_FALSE, lq.maxLOD);
}

/* Writes a cache file: to a temporary file first, read back and checked, then put in place of
   the old one. A write that fails (the card full, say) leaves the old file as it was. */
static bool wfcWrite(const char *wfcPath, const SWFCHeader &header, const TexData &tex, u32 bufSize)
{
	SWFCTrailer trailer;
	trailer.magic = WFC_TRAILER_MAGIC;
	trailer.crcFull = crc32(0, tex.data, bufSize);
	const u32 lqLen = std::min(wfcLQLength(tex), bufSize);
	trailer.crcLQ = crc32(0, tex.data + (bufSize - lqLen), lqLen);

	char tmpPath[MAX_FAT_PATH + 32];
	snprintf(tmpPath, sizeof(tmpPath), "%s.tmp", wfcPath);
	FILE *file = fopen(tmpPath, "wb");
	if(file == NULL)
		return false;
	bool ok = fwrite(&header, 1, sizeof(header), file) == sizeof(header)
		&& fwrite(tex.data, 1, bufSize, file) == bufSize
		&& fwrite(&trailer, 1, sizeof(trailer), file) == sizeof(trailer);
	ok = (fclose(file) == 0) && ok;
	if(ok)
	{
		/* read it back: what is on the card must be what was meant */
		ok = false;
		u8 *check = (u8*)MEM2_alloc(bufSize);
		file = fopen(tmpPath, "rb");
		if(check != NULL && file != NULL)
		{
			SWFCHeader back;
			SWFCTrailer backTrailer;
			ok = fread(&back, 1, sizeof(back), file) == sizeof(back)
				&& memcmp(&back, &header, sizeof(back)) == 0
				&& fread(check, 1, bufSize, file) == bufSize
				&& fread(&backTrailer, 1, sizeof(backTrailer), file) == sizeof(backTrailer)
				&& memcmp(&backTrailer, &trailer, sizeof(trailer)) == 0
				&& crc32(0, check, bufSize) == trailer.crcFull;
		}
		if(file != NULL)
			fclose(file);
		if(check != NULL)
			MEM2_free(check);
	}
	if(ok)
	{
		remove(wfcPath);
		ok = rename(tmpPath, wfcPath) == 0;
	}
	if(!ok)
	{
		remove(tmpPath);
		gprintf("Cover cache not written: %s\n", wfcPath);
	}
	return ok;
}

bool CCoverFlow::cacheCoverFile(const char *wfcPath, const char *coverPath, bool full)
{
	TexData tex;
	tex.thread = true;// lets TexHandle know this texture is a cover image and in case its a homebrew icon.png
	m_renderingTex = &tex;// only used if cover has alpha transparency - homebrew icon.png and sourceflow smallbox
	u8 textureFmt = m_compressTextures ? GX_TF_CMPR : GX_TF_RGB565;// always GX_TF_CMPR
	if(TexHandle.fromImageFile(tex, coverPath, textureFmt, 32) != TE_OK)
	{
		m_renderingTex = NULL;
		return false;
	}
	m_renderingTex = NULL;
	tex.thread = false;
	u32 bufSize = fixGX_GetTexBufferSize(tex.width, tex.height, tex.format, tex.maxLOD > 0 ? GX_TRUE : GX_FALSE, tex.maxLOD);
	bool ok = false;
	if(tex.data != NULL)
		ok = wfcWrite(wfcPath, SWFCHeader(tex, full, false), tex, bufSize);
	TexHandle.Cleanup(tex);
	return ok;
}

bool CCoverFlow::cacheCoverBuffer(const char *wfcPath, const u8 *png, bool full)
{
	TexData tex;
	u8 textureFmt = m_compressTextures ? GX_TF_CMPR : GX_TF_RGB565;// always GX_TF_CMPR
	if(TexHandle.fromPNG(tex, png, textureFmt, 32) != TE_OK)
		return false;

	u32 bufSize = fixGX_GetTexBufferSize(tex.width, tex.height, tex.format, tex.maxLOD > 0 ? GX_TRUE : GX_FALSE, tex.maxLOD);
	bool ok = false;
	if(tex.data != NULL)
		ok = wfcWrite(wfcPath, SWFCHeader(tex, full, false), tex, bufSize);
	TexHandle.Cleanup(tex);
	return ok;
}

bool CCoverFlow::fullCoverCached(const char *wfcPath)
{
	bool found = false;

	FILE *file = fopen(wfcPath, "rb");
	if(file != NULL)
	{
		SWFCHeader header;
		found = fread(&header, 1, sizeof header, file) == sizeof header
			&& header.full != 0 && m_compressTextures == (header.cmpr != 0)
			&& header.getWidth() >= 8 && header.getHeight() >= 8
			&& header.getWidth() <= 1090 && header.getHeight() <= 1090;
		fclose(file);
	}
	return found;
}

bool CCoverFlow::_calcTexLQLOD(TexData &tex)
{
	bool done = false;

	while (tex.width > 512 && tex.height > 512 && tex.maxLOD > 0)
	{
		--tex.maxLOD;
		tex.width >>= 1;// divide by 2
		tex.height >>= 1;// divide by 2
		done = true;
	}
	return done;
}

void CCoverFlow::_dropHQLOD(int i)
{
	if ((u32)i >= m_items.size()) return;

	LockMutex lock(m_mutex);

	const TexData &prevTex = m_items[i].texture;
	if(prevTex.data == NULL)
		return;
	TexData newTex;

	newTex.maxLOD = prevTex.maxLOD;
	newTex.width = prevTex.width;
	newTex.height = prevTex.height;
	newTex.format = prevTex.format;
	newTex.srcWidth = prevTex.srcWidth;
	newTex.srcHeight = prevTex.srcHeight;

	if (!CCoverFlow::_calcTexLQLOD(newTex)) return;

	u32 prevTexLen = fixGX_GetTexBufferSize(prevTex.width, prevTex.height, prevTex.format, prevTex.maxLOD > 0 ? GX_TRUE : GX_FALSE, prevTex.maxLOD);
	u32 newTexLen = fixGX_GetTexBufferSize(newTex.width, newTex.height, newTex.format, newTex.maxLOD > 0 ? GX_TRUE : GX_FALSE, newTex.maxLOD);
	newTex.data = (u8*)MEM2_alloc(newTexLen);
	if(newTex.data == NULL)
		return;
	memcpy(newTex.data, prevTex.data + (prevTexLen - newTexLen), newTexLen);
	DCFlushRange(newTex.data, newTexLen);
	TexHandle.Cleanup(m_items[i].texture);
	m_items[i].texture = newTex;
}

const char *CCoverFlow::getFilenameId(const dir_discHdr *curHdr)
{
	if(NoGameID(curHdr->type))
	{
		if(strrchr(curHdr->path, '/') != NULL)
			return strrchr(curHdr->path, '/') + 1;// app folder or rom name.ext
		else
			return curHdr->path;// title for scummvm
	}
	return curHdr->id;// ID for Wii, GC, & Channels
}

CCoverFlow::CLRet CCoverFlow::_loadCoverTex(u32 i, bool box, bool hq, bool blankBoxCover)
{
	if(!m_loadingCovers) 
		return CL_ERROR;

	if(box && m_smallBox)// prevent smallbox from loading full box cover
		return CL_ERROR;
		
	bool allocFailed = false;

	/* try to find the wfc texture file in the cache folder */
	if(!m_cachePath.empty())
	{
		char wfcTitle[128];
		wfcTitle[127] = '\0';
		const char *wfcCoverDir = NULL;
		char *full_path = (char*)MEM2_alloc(MAX_FAT_PATH+1);
		if(full_path == NULL)
			return CL_NOMEM;
		memset(full_path, 0, MAX_FAT_PATH+1);
		
		/* get title for wfc file. This runs in the cover loader thread: the main thread uses
		   fmt()'s few shared buffers all the time, so names and paths are built in our own
		   buffers - with fmt() a cover could load another game's (or wrongly sized) file */
		if(blankBoxCover)
		{
			if(!mainMenu.getBlankCoverNameBuf(m_items[i].hdr, wfcTitle, sizeof(wfcTitle)))
			{
				free(full_path);
				return CL_ERROR;
			}
		}
		else
			mainMenu.getCoverNameBuf(m_items[i].hdr, wfcTitle, sizeof(wfcTitle));
			
		/* get coverfolder for plugins and homebrew */
		if(m_items[i].hdr->type == TYPE_PLUGIN)
		{
			wfcCoverDir = m_plugin.GetCoverFolderName(m_items[i].hdr->settings[0]);
			if(wfcCoverDir == NULL)// plugin removed
			{
				free(full_path);
				return CL_ERROR;
			}
		}
		if(m_items[i].hdr->type == TYPE_HOMEBREW)
			wfcCoverDir = "homebrew";
			
		/* set full path of wfc file */
		if(wfcCoverDir != NULL)
		{
			if(m_smallBox)
				snprintf(full_path, MAX_FAT_PATH, "%s/%s/%s_small.wfc", m_cachePath.c_str(), wfcCoverDir, wfcTitle);
			else
			{
				snprintf(full_path, MAX_FAT_PATH, "%s/%s/%s.wfc", m_cachePath.c_str(), wfcCoverDir, wfcTitle);
				/*if(!fsop_FileExist(full_path))
				{
					if(strrchr(wfcTitle, '.') != NULL)
					{
						*strrchr(wfcTitle, '.') = '\0';
						strncpy(full_path, fmt("%s/%s/%s.wfc", m_cachePath.c_str(), wfcCoverDir, wfcTitle), MAX_FAT_PATH);
					}
				}*/
			}
		}
		else
		{
			if(m_smallBox)
				snprintf(full_path, MAX_FAT_PATH, "%s/%s_small.wfc", m_cachePath.c_str(), wfcTitle);
			else
				snprintf(full_path, MAX_FAT_PATH, "%s/%s.wfc", m_cachePath.c_str(), wfcTitle);
		}
		DCFlushRange(full_path, MAX_FAT_PATH+1);
		
		/* load wfc file */
		FILE *fp;
		errno = 0;
		fp = fopen(full_path, "rb");
		/* not there, or the card failed to answer (then it is tried again later) */
		const bool openFailed = fp == NULL && errno != ENOENT && errno != ENOTDIR;

		if(fp != NULL)//if wfc chache file is found
		{
			bool success = false;
			bool readFailed = false;
			if(fseek(fp, 0, SEEK_END) != 0)
			{
				fclose(fp);
				free(full_path);
				return CL_READFAIL;
			}
			u32 fileSize = ftell(fp);
			if(fseek(fp, 0, SEEK_SET) != 0)
			{
				fclose(fp);
				free(full_path);
				return CL_READFAIL;
			}
			
			SWFCHeader header;
			if(fileSize > sizeof(header))
			{
				if(fread(&header, 1, sizeof(header), fp) != sizeof(header))
				{
					fclose(fp);
					free(full_path);
					return CL_READFAIL;
				}
				DCFlushRange(&header, sizeof(header));
				//make sure wfc cache file matches what we want
				if(header.newFmt == 1 && (header.full != 0) == box && (header.cmpr != 0) == m_compressTextures)
				{
					TexData tex;
					tex.format = header.cmpr != 0 ? GX_TF_CMPR : GX_TF_RGB565;
					tex.width = header.getWidth();
					tex.height = header.getHeight();
					tex.maxLOD = header.maxLOD;
					tex.srcWidth = header.artWidth();
					tex.srcHeight = header.artHeight();

					/* note bufSize and texLen will be the same if cover is HQ */
					u32 bufSize = fixGX_GetTexBufferSize(tex.width, tex.height, tex.format, tex.maxLOD > 0 ? GX_TRUE : GX_FALSE, tex.maxLOD);
					if(!hq)
						CCoverFlow::_calcTexLQLOD(tex);
					u32 texLen = fixGX_GetTexBufferSize(tex.width, tex.height, tex.format, tex.maxLOD > 0 ? GX_TRUE : GX_FALSE, tex.maxLOD);

					/* a file made since the trailer was added says what its data must be */
					SWFCTrailer trailer;
					memset(&trailer, 0, sizeof(trailer));
					const bool hasTrailer = fileSize >= sizeof(header) + bufSize + sizeof(trailer)
						&& fseek(fp, sizeof(header) + bufSize, SEEK_SET) == 0
						&& fread(&trailer, 1, sizeof(trailer), fp) == sizeof(trailer)
						&& trailer.magic == WFC_TRAILER_MAGIC;
					tex.data = fileSize < sizeof(header) + bufSize ? NULL : (u8*)MEM2_alloc(texLen);// too short: it was cut off
					if(fileSize < sizeof(header) + bufSize)
						gprintf("Cover cache too short: %s\n", full_path);
					else if(tex.data == NULL)
						allocFailed = true;
					else
					{
						/* if not HQ cover then skip (bufSize - texLen) texture data after header */
						bool read = fseek(fp, sizeof(header) + (bufSize - texLen), SEEK_SET) == 0
							&& fread(tex.data, 1, texLen, fp) == texLen;
						if(!read)
							readFailed = true;
						else if(hasTrailer && crc32(0, tex.data, texLen) != (texLen == bufSize ? trailer.crcFull : trailer.crcLQ)
							&& !(fseek(fp, sizeof(header) + (bufSize - texLen), SEEK_SET) == 0
								&& fread(tex.data, 1, texLen, fp) == texLen
								&& crc32(0, tex.data, texLen) == (texLen == bufSize ? trailer.crcFull : trailer.crcLQ)))
						{
							/* not the data that was written, read twice: the file was damaged on the card */
							gprintf("Cover cache damaged, removed: %s\n", full_path);
							read = false;
							fclose(fp);
							fp = NULL;
							remove(full_path);
						}
						if(read)
						{
							DCFlushRange(tex.data, texLen);
							u32 tintCount = m_tintCount;
							TexData tint = _tintedCopy(tex);
							LockMutex lock(m_mutex);
							if(tintCount != m_tintCount)// other colours meanwhile
							{
								TexHandle.Cleanup(tint);
								tint = _tintedCopy(tex);
							}
							TexHandle.Cleanup(m_items[i].texture);
							TexHandle.Cleanup(m_items[i].tint);
							m_items[i].texture = tex;
							m_items[i].tint = tint;
							m_items[i].state = STATE_Ready;
							m_items[i].boxTexture = header.full != 0;
							success = true;
						}
					}
					if(!success && tex.data != NULL)
					{
						free(tex.data);
						tex.data = NULL;
					}
				}
			}
			if(fp != NULL)
				fclose(fp);
			free(full_path);
			if(success)
				return CL_OK;
			if(readFailed)
				return CL_READFAIL;
		}
		else
			free(full_path);
		if(openFailed)
			return CL_READFAIL;
	}
	if(allocFailed)
		return CL_NOMEM;

	return CL_ERROR;
}

void * CCoverFlow::_coverLoader(void *obj)
{
	CCoverFlow *cf = static_cast<CCoverFlow *>(obj);
	cf->m_coverThrdBusy = true;
	CLRet ret;
	u32 firstItem;
	bool update;
	u32 i, j;
	bool hq_req = cf->m_useHQcover;
	bool cur_pos_hq = false;
	u32 bufferSize = min(cf->m_numBufCovers * max(2u, cf->m_rows), 80u);
	u32 readRetries = 0;// passes in a row in which the card failed a read

	while(cf->m_loadingCovers)
	{
		update = cf->m_moved;
		cf->m_moved = false;
		firstItem = cf->m_sweep ? (u32)cf->m_sweepTo : cf->m_covers[cf->m_range / 2].index;
		/* near an end also the games a sweep to the other end passes */
		const u32 n = cf->m_items.size();
		const u32 between = n > SWEEP_GAMES && (firstItem < SWEEP_GAMES || firstItem + SWEEP_GAMES >= n) ? SWEEP_BETWEEN : 0;
		for(j = cf->m_items.size(); j >= bufferSize && !cf->m_moved && update; --j)
		{
			i = loopNum((j & 1) ? firstItem - (j + 1) / 2 : firstItem + j / 2, cf->m_items.size());
			if(cf->m_items[i].state != STATE_Loading && !(between > 0 && cf->_isBetween(i)))
			{
				LWP_MutexLock(cf->m_mutex);
				TexHandle.Cleanup(cf->m_items[i].texture);
				TexHandle.Cleanup(cf->m_items[i].tint);
				cf->m_items[i].state = STATE_Loading;
				LWP_MutexUnlock(cf->m_mutex);
			}
		}
		ret = CL_OK;
		bool hq_done = false;
		bool readFailed = false;
		/* we try 3 passes to get the full cover. because the cover loader randomly skips the wfc file for unknown reasons */
		/* first time is full cover only */
		/* second time is full then front */
		/* third is full then front then custom blank cover */
		for(u8 k = 1; k < 4 && !cf->m_moved && update && ret != CL_NOMEM; k++)
		{
			for(j = 0; j <= bufferSize + between && !cf->m_moved && update && ret != CL_NOMEM; ++j)
			{
				if(j > bufferSize)
					i = cf->m_between[j - bufferSize - 1];
				else
					i = loopNum((j & 1) ? firstItem - (j + 1) / 2 : firstItem + j / 2, cf->m_items.size());
				cur_pos_hq = (hq_req && i == firstItem);
				if(!cur_pos_hq && cf->m_items[i].state != STATE_Loading)
					continue;
				if(cur_pos_hq && hq_done)
					continue;
				/* a cover the card failed to read stays loading (not "no cover"), and no lesser
				   cover is put in its place: it is read again in the next pass */
				if(((ret = cf->_loadCoverTex(i, true, cur_pos_hq, false)) == CL_ERROR) && k > 1)
				{
					if(((ret = cf->_loadCoverTex(i, false, cur_pos_hq, false)) == CL_ERROR) && k > 2)
					{
						if((ret = cf->_loadCoverTex(i, true, cur_pos_hq, true)) == CL_ERROR)
							cf->m_items[i].state = STATE_NoCover;
					}
				}
				const bool itemReadFailed = ret == CL_READFAIL;
				if(itemReadFailed)
				{
					readFailed = true;
					ret = CL_OK;// carry on with the others
				}
				if(cur_pos_hq && ret == CL_OK && !itemReadFailed)// stays set for the rest of this update
					hq_done = true;
			}
		}
		if(ret == CL_NOMEM && bufferSize > 3)
			bufferSize -= 2;
		/* the card failed a read: go over the covers again after a pause (longer each time) */
		if(readFailed && update && !cf->m_moved)
		{
			readRetries++;
			if((readRetries & (readRetries - 1)) == 0)// 1, 2, 4, 8...: the log is on the card too
				gprintf("Cover loader: the card failed a read, trying again (%u)\n", readRetries);
			for(u32 t = 0; t < min(readRetries, 8u) && cf->m_loadingCovers && !cf->m_moved; ++t)
				usleep(250000);
			cf->m_moved = true;
		}
		else if(update)
			readRetries = 0;
	}
	cf->m_coverThrdBusy = false;
	return 0;
}
