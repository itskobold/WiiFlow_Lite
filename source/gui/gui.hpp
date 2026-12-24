
// Buttons

#ifndef __GUI_HPP
#define __GUI_HPP

#include <ogc/pad.h>
#include "wiiuse/wpad.h"
#include "wupc/wupc.h"

#include "video.hpp"
#include "FreeTypeGX.h"
#include "text.hpp"
#include "music/gui_sound.h"
#include "wstringEx/wstringEx.hpp"

struct SButtonTextureSet
{
	TexData left;
	TexData right;
	TexData center;
	TexData leftSel;
	TexData rightSel;
	TexData centerSel;
};

class CButtonsMgr
{
public:
	bool init();
	/* making every element again (another theme): between the two calls the elements are added in the
	   same order as before. endRebuild gives them the old ones' texts and states and frees those */
	void beginRebuild(void);
	void endRebuild(void);
	void setRumble(bool enabled) { m_rumbleEnabled = enabled; }
	void reserve(u32 capacity) { m_elts.reserve(capacity); }
	s16 addButton(SFont font, const wstringEx &text, int x, int y, u32 width, u32 height, const CColor &color,
		const SButtonTextureSet &texSet, GuiSound *clickSound = NULL, GuiSound *hoverSound = NULL);
	s16 addLabel(SFont font, const wstringEx &text, int x, int y, u32 width, u32 height, const CColor &color, 
		s16 style, const TexData &bg = _noTexture);
	s16 addPicButton(const u8 *pngNormal, const u8 *pngSelected, int x, int y, u32 width, u32 height,
		GuiSound *clickSound = NULL, GuiSound *hoverSound = NULL);
	s16 addPicButton(TexData &texNormal, TexData &texSelected, int x, int y, u32 width, u32 height,
		GuiSound *clickSound = NULL, GuiSound *hoverSound = NULL);
	s16 addProgressBar(int x, int y, u32 width, u32 height, SButtonTextureSet &texSet);
	void setText(s16 id, const wstringEx &text, bool unwrap = false);
	void setText(s16 id, const wstringEx &text, u32 startline, bool unwrap = false);
	void setBtnTexture(s16 id, TexData &texNormal, TexData &texSelected, bool cleanup = true);
	void freeBtnTexture(s16 id);
	void setPointerOnly(s16 id, bool pointerOnly = true);// skipped by d-pad up/down
	/* a value or page between its - and + buttons. For the d-pad these are one: it goes to + (never to -)
	   and all three are highlighted, the value with texSel if it has data. The pointer has them as two */
	void setSpinner(s16 minus, s16 value, s16 plus, const TexData &texSel);
	bool getSpinner(s16 id, s16 &minus, s16 &plus) const;// the one id (its - or +) is of
	void setDisabled(s16 id, bool disabled = true);// shown, but the pointer and the d-pad pass over it
	void setHighlight(s16 id, bool highlight = true);// drawn as selected, whatever is selected
	void setFixedSize(s16 id, bool fixedSize = true);// not enlarged when selected or clicked
	void setOwnLines(s16 id, const SFont &firstFont);// a button's text keeps its line breaks
	void setSelTextColor(s16 id, const CColor &color);// a button's text colour while selected
	void setBtnLook(s16 id, const SButtonTextureSet &texSet, const CColor &color);// all its images and its text's colour, selected or not
	void setTextColor(s16 id, const CColor &color);
	void setTexture(s16 id ,TexData &bg);
	void setTexture(s16 id, TexData &bg, int width, int height);
	void setTexture(s16 id, TexData &bg, int x_pos, int y_pos, int width, int height);
	void setPosition(s16 id, int x, int y);// its middle, at once
	void setProgress(s16 id, float f, bool instant = false);
	void reset(s16 id, bool instant = false);
	void moveBy(s16 id, int x, int y, bool instant = false);
	void getTotalHeight(s16 id, int &height);
	void getDimensions(s16 id, int &x, int &y, u32 &width, u32 &height);
	void hide(s16 id, int dx, int dy, float scaleX, float scaleY, bool instant = false);
	void hide(s16 id, bool instant = false);
	void show(s16 id, bool instant = false);
	u8 getAlpha(s16 id) const { return id >= 0 && id < (s32)m_elts.size() ? m_elts[id]->alpha : 0; }
	void setAlpha(s16 id, u8 alpha) { if(id >= 0 && id < (s32)m_elts.size()) m_elts[id]->alpha = alpha; }// from there it fades on to shown or hidden
	void mouse(int chan, int x, int y);
	/* Two pictures of the same shape in one place, as the covers have in the theme's colours and in their
	   own: how much of the second shows, 0 to 255. A picture button's second one is its selected one
	   (which it then doesn't switch to), a label's is set here. -1: no mixing */
	void setMix(s16 id, s16 mix) { if(id >= 0 && id < (s32)m_elts.size()) m_elts[id]->mix = mix; }
	void setMixTexture(s16 id, const TexData &tex);
	void setMouse(bool enable);
	void up(void);
	void down(void);
	/* d-pad on a grid of buttons: move to the nearest one in that direction.
	   1 moved, 0 no button that way, -1 ignored (the pointer is in use) */
	int stepDir(int dx, int dy);
	s16 getSelected(void) const { return m_selected[0]; }
	void draw(void);
	void tick(void);
	void noClick(bool noclick = false);
	void click(s16 id = -1);
	bool selected(s16 button = -1);
	void setSelected(s16 button);
	void setRumble(int, bool wii = false, bool gc = false, bool wupc = false);
	void deselect(void){ for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--) m_selected[chan] = -1; }
	void stopSounds(void);
	void setSoundVolume(int vol);
	void setClickSound(GuiSound *snd);
	void playClick(void);// the click sound alone: for shortcuts
private:
	struct SHideParam
	{
		int dx;
		int dy;
		float scaleX;
		float scaleY;
	public:
		SHideParam(void) : dx(0), dy(0), scaleX(1.f), scaleY(1.f) { }
	};
	enum EltType {
		GUIELT_BUTTON,
		GUIELT_LABEL,
		GUIELT_PROGRESS
	};
	struct SElement
	{
		wstringEx str;// its text as given, for endRebuild
		u32 strLine;
		bool strUnwrap;
		SHideParam hideParam;
		EltType t;
		bool visible;
		int x;// x & y center of element (x + (width/2))
		int y;
		int w;
		int h;
		Vector3D pos;// actual current position (x,y,z) as it moves from hide x,y to targetpos or vice versa
		Vector3D targetPos;// position to move to (x,y,z) usually hide position or x,y of element
		u8 alpha;
		u8 targetAlpha;
		float scaleX;
		float scaleY;
		float targetScaleX;
		float targetScaleY;
		int moveByX;// keeps track of how much element has moved so when reset function is called x and y can be reset.
		int moveByY;
		s16 mix;// see setMix
		s16 spinMinus = -1, spinValue = -1, spinPlus = -1;// the spinner it's in, see setSpinner
	public:
		virtual ~SElement(void) { }
		virtual void tick(void);
	protected:
		SElement(void) : strLine(0), strUnwrap(false), mix(-1) { }
	};
	struct SButton : public SElement
	{
		SFont font;
		SButtonTextureSet tex;
		CText text;
		CColor textColor;
		float click;
		GuiSound *clickSound;
		GuiSound *hoverSound;
		bool pointerOnly;
	public:
		bool disabled;// can't be selected or pressed
		bool highlighted;// drawn as selected
		bool fixedSize;
		bool hasTextColorSel;
		bool ownLines = false;// its text keeps its line breaks
		SFont firstFont;// and its first line is in this one
		CColor textColorSel;// the text's colour while selected, when hasTextColorSel
		SButton(void) { t = GUIELT_BUTTON; pointerOnly = false; disabled = false; highlighted = false; fixedSize = false; hasTextColorSel = false; }
		virtual void tick(void);
	};
	struct SLabel : public SElement
	{
		SFont font;
		CText text;
		CColor textColor;
		u16 textStyle;
		TexData texBg;
		TexData texMix;// see setMix
		TexData texSel;// see setSpinner
	public:
		SLabel(void) { t = GUIELT_LABEL; }
		virtual void tick(void);
	};
	struct SProgressBar : public SElement
	{
		SButtonTextureSet tex;
		float val;
		float targetVal;
	public:
		SProgressBar(void) { t = GUIELT_PROGRESS; }
		virtual void tick(void);
	};
private:
	vector<SElement*> m_elts;
	vector<SElement*> m_oldElts;// between beginRebuild and endRebuild
	s32 m_selected[WPAD_MAX_WIIMOTES];
	bool m_preselected = false;// m_selected[0] is from the menu or the d-pad, not from the first pointer
	bool m_rumbleEnabled;
	u8 m_rumble[WPAD_MAX_WIIMOTES];
	bool wii_rumble[WPAD_MAX_WIIMOTES];
	bool gc_rumble[WPAD_MAX_WIIMOTES];
	bool wupc_rumble[WPAD_MAX_WIIMOTES];
	GuiSound *m_sndHover;
	GuiSound *m_sndClick;
	u8 m_soundVolume;
	bool m_noclick;
	bool m_mouse;
	int m_navX;// column kept while stepping up/down through wider buttons
	s32 m_navXFor;// the button m_navX was kept for
private:
	const SButton *_spinnerOf(s32 id) const;
	float _spinnerGrowth(const SElement &e) const;
	static float _selScale(const SElement &e, float scale);// how much a selected element grows
	void _drawBtn(SButton &b, bool selected, bool click);
	void _drawLbl(SLabel &b, bool selected);
	void _drawPBar(const SProgressBar &b);
	void _stepSelection(bool forward);
	static bool _beginMix(const SElement &e, const TexData &second);
	static void _endMix(void);
	static TexData _noTexture;
};

extern CButtonsMgr m_btnMgr;

#endif // !defined(__GUI_HPP)
