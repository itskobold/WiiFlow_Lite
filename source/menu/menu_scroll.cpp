/* The scrolling lists, Settings and Select Series: their scroll bar and the buttons that scroll them.
   Both menus work the same way:
     d-pad up/down                                  a row, again and again while held
     right stick, Nunchuk stick, C-stick up/down    scrolls, the highlight stays where it is
     Classic Controller and GameCube L/R            a page up/down
     pointer                                        A on the thumb and drag, or on the track for a page
   And the volume sliders of Settings and the Theme menu. */
#include "menu.hpp"

#define REPEAT_WAIT		25// frames a button is held before it repeats
#define REPEAT_EVERY	5// and frames from then on, also for the sticks

#define PRESS_STEP	5// left/right on a slider: one press
#define HOLD_STEP	2// and per frame while it's held
#define TRACK_H		24
#define KNOB_W		24
#define KNOB_H		40

static Slider *dragSlider = NULL;// the slider A holds, by the pointer of
static int dragChan = 0;
static int dragGrab = 0;// where on the knob

/* the bar in the place given, with the theme's images of Select Series' bar */
void CMenu::_initScrollBar(ScrollBar &bar, int x, int y, int w, int h)
{
	bar.x = x;
	bar.y = y;
	bar.w = w;
	bar.h = h;
	bar.thumbY = y;
	bar.thumbH = 48;
	bar.grab = -1;
	bar.hot = false;
	TexData trackTex = _texture("SOURCE/SERIES_SCROLL", "texture", theme.btnTexC);
	bar.tex = _texture("SOURCE/SERIES_THUMB", "texture", theme.btnTexCS);
	bar.texS = _texture("SOURCE/SERIES_THUMB", "texture_selected", bar.tex);
	bar.track = _addLabel("SOURCE/SERIES_SCROLL", theme.lblFont, L"", x, y, w, h, theme.lblFontColor, 0, trackTex);
	bar.thumb = _addLabel("SOURCE/SERIES_THUMB", theme.lblFont, L"", x, y, w, bar.thumbH, theme.lblFontColor, 0, bar.tex);
	_setHideAnim(bar.track, "SOURCE/SERIES_SCROLL", 0, 0, 0.f, 0.f);
	_setHideAnim(bar.thumb, "SOURCE/SERIES_THUMB", 0, 0, 0.f, 0.f);
}

void CMenu::_hideScrollBar(ScrollBar &bar, bool instant)
{
	m_btnMgr.hide(bar.track, instant);
	m_btnMgr.hide(bar.thumb, instant);
	bar.grab = -1;
}

/* the thumb for a list of n rows with shown of them on the screen, from top on; its size is the part
   shown. No bar when they all fit */
void CMenu::_updateScrollBar(ScrollBar &bar, u32 top, u32 shown, u32 n)
{
	if(n <= shown)
	{
		_hideScrollBar(bar, true);
		return;
	}
	bar.thumbH = max(bar.tex.capY > 0 ? 2 * bar.tex.capY : 48, bar.h * (int)shown / (int)n);// at least its two caps
	bar.thumbY = bar.y + (bar.h - bar.thumbH) * (int)top / (int)(n - shown);
	m_btnMgr.setTexture(bar.thumb, bar.hot ? bar.texS : bar.tex, bar.x, bar.thumbY, bar.w, bar.thumbH);
	m_btnMgr.show(bar.track);
	m_btnMgr.show(bar.thumb);
}

/* The bar with the pointer: A on the thumb and drag, or A on the track above or below it for a page.
   Run every frame; true while it has the A button. The list is drawn again if top changed. */
bool CMenu::_dragScrollBar(ScrollBar &bar, u32 &top, u32 shown, u32 n)
{
	if(n <= shown)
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
	bool onBar = pointer && px >= bar.x - 10 && px < bar.x + bar.w + 10 && py >= bar.y && py < bar.y + bar.h;
	bool onThumb = onBar && py >= bar.thumbY && py < bar.thumbY + bar.thumbH;
	bool used = false;

	if(bar.grab >= 0)
	{
		if(!BTN_A_HELD || !pointer)
			bar.grab = -1;
		else
		{
			int range = bar.h - bar.thumbH;
			int pos = min(max(py - bar.grab - bar.y, 0), range);
			top = range > 0 ? (u32)((pos * (int)(n - shown) + range / 2) / range) : 0;
			used = true;
		}
	}
	else if(onBar && BTN_A_PRESSED)
	{
		if(onThumb)
			bar.grab = py - bar.thumbY;
		else
			_scrollList(top, py < bar.thumbY ? -(int)shown : (int)shown, shown, n);
		used = true;
	}

	bool hot = bar.grab >= 0 || onThumb;
	if(hot != bar.hot)
	{
		bar.hot = hot;
		m_btnMgr.setTexture(bar.thumb, bar.hot ? bar.texS : bar.tex, bar.x, bar.thumbY, bar.w, bar.thumbH);
	}
	return used;
}

/* moves top, no further than the list goes; true if it moved */
bool CMenu::_scrollList(u32 &top, int rows, u32 shown, u32 n)
{
	int last = n > shown ? (int)(n - shown) : 0;
	u32 newTop = (u32)min(max((int)top + rows, 0), last);
	bool moved = newTop != top;
	top = newTop;
	return moved;
}

/* D-pad up/down: -1 up, 1 down, 0 neither; held: by being held, not a new press. Run every frame */
int CMenu::_listStep(bool &held)
{
	static int frames = -1;// since it was pressed; -1: not pressed in this menu
	held = false;
	if(BTN_UP_PRESSED || BTN_DOWN_PRESSED)
	{
		frames = 0;
		return BTN_UP_PRESSED ? -1 : 1;
	}
	bool up = BTN_UP_HELD, down = BTN_DOWN_HELD;
	if(up == down)
		frames = -1;
	if(frames < 0 || ++frames < REPEAT_WAIT || (frames - REPEAT_WAIT) % REPEAT_EVERY != 0)
		return 0;
	held = true;
	return up ? -1 : 1;
}

/* how many rows the sticks and L/R scroll the list this frame, up is negative. Run every frame */
int CMenu::_listScroll(u32 shown)
{
	static int wait = 0;
	if(BTN_PAGE_UP_PRESSED)
		return -(int)shown;
	if(BTN_PAGE_DOWN_PRESSED)
		return shown;
	if(wait > 0)
	{
		--wait;
		return 0;
	}
	int rows = RIGHT_STICK_UP ? -1 : RIGHT_STICK_DOWN ? 1 : 0;
	if(rows != 0)
		wait = REPEAT_EVERY - 1;
	return rows;
}

static int knobX(const Slider &s)
{
	return s.x + (s.w - KNOB_W) * s.val / SLIDER_MAX;
}

/* a slider in the row given; track and knob: their sections in the theme. The knob is the scroll bar's
   thumb */
void CMenu::_initSlider(Slider &s, const char *track, const char *knob, int x, int y, int w, int h)
{
	s.x = x;
	s.y = y;
	s.w = max(w, 4 * KNOB_W);
	s.h = h;
	s.val = 0;
	s.hot = false;
	s.shown = false;
	s.tex = _texture("SOURCE/SERIES_THUMB", "texture", theme.btnTexCS);
	s.texS = _texture("SOURCE/SERIES_THUMB", "texture_selected", s.tex);
	s.track = _addButton(track, theme.btnFont, L"", s.x, s.y + (s.h - TRACK_H) / 2, s.w, TRACK_H, theme.btnFontColor);
	m_btnMgr.setFixedSize(s.track);// the knob on it doesn't grow with it
	s.knob = _addLabel(knob, theme.btnFont, L"", s.x, s.y, KNOB_W, KNOB_H, theme.btnFontColor, 0, s.tex);
	_setHideAnim(s.track, track, 0, 0, 1.f, -1.f);
	_setHideAnim(s.knob, knob, 0, 0, 1.f, -1.f);
	if(dragSlider == &s)
		dragSlider = NULL;
}

/* the shown theme's images, for a slider that's there */
void CMenu::_sliderLook(Slider &s, const char *track)
{
	s.tex = _texture("SOURCE/SERIES_THUMB", "texture", theme.btnTexCS);
	s.texS = _texture("SOURCE/SERIES_THUMB", "texture_selected", s.tex);
	_setBtnLook(s.track, track, theme.btnFontColor);
	_drawSlider(s, s.val, s.hot);
}

void CMenu::_showSlider(Slider &s, bool instant)
{
	m_btnMgr.show(s.track, instant);
	m_btnMgr.show(s.knob, instant);
	s.shown = true;
}

void CMenu::_hideSlider(Slider &s, bool instant)
{
	m_btnMgr.hide(s.track, instant);
	m_btnMgr.hide(s.knob, instant);
	s.shown = false;
	if(dragSlider == &s)
		dragSlider = NULL;
}

void CMenu::_drawSlider(Slider &s, int val, bool hot)
{
	s.val = min(max(val, 0), SLIDER_MAX);
	s.hot = hot;
	m_btnMgr.setTexture(s.knob, hot ? s.texS : s.tex, knobX(s), s.y + (s.h - KNOB_H) / 2, KNOB_W, KNOB_H);
}

/* A menu's sliders: A on one and drag, or left/right while it's selected. Run every frame; true while
   one has the A button. changed: the one with a new val, or -1 */
bool CMenu::_runSliders(Slider *sliders, int count, int &changed)
{
	changed = -1;
	if(dragSlider != NULL && (dragSlider < sliders || dragSlider >= sliders + count))// left in another menu
		dragSlider = NULL;
	if(dragSlider == NULL && BTN_A_PRESSED)
	{
		for(int chan = WPAD_MAX_WIIMOTES - 1; chan >= 0 && dragSlider == NULL; chan--)
		{
			if(!WPadIR_Valid(chan) && !m_show_pointer[chan])
				continue;
			int px = m_cursor[chan].x();
			int py = m_cursor[chan].y();
			for(int i = 0; i < count; ++i)
			{
				Slider &s = sliders[i];
				if(!s.shown || px < s.x || px >= s.x + s.w || py < s.y || py >= s.y + s.h)
					continue;
				dragSlider = &s;
				dragChan = chan;
				dragGrab = px - knobX(s);
				if(dragGrab < 0 || dragGrab >= KNOB_W)// beside the knob: it comes to the pointer
					dragGrab = KNOB_W / 2;
				break;
			}
		}
	}
	else if(dragSlider != NULL && !BTN_A_HELD)
		dragSlider = NULL;

	/* both are asked every frame: that's how they notice that the button was let go */
	bool left = BTN_LEFT_REPEAT;
	bool right = BTN_RIGHT_REPEAT;
	int step = 0;
	if(BTN_LEFT_PRESSED || BTN_RIGHT_PRESSED)
		step = BTN_RIGHT_PRESSED ? PRESS_STEP : -PRESS_STEP;
	else if(left != right)
		step = right ? HOLD_STEP : -HOLD_STEP;

	m_btnMgr.noClick(true);// only looking
	for(int i = 0; i < count; ++i)
	{
		Slider &s = sliders[i];
		if(!s.shown)
			continue;
		const bool hot = dragSlider == NULL ? m_btnMgr.selected(s.track) : dragSlider == &s;
		int val = s.val;
		if(dragSlider == &s)
		{
			/* off the screen it waits where it was, until the pointer is back or A is let go */
			if(WPadIR_Valid(dragChan) || m_show_pointer[dragChan])
			{
				int range = s.w - KNOB_W;
				int pos = min(max(m_cursor[dragChan].x() - dragGrab - s.x, 0), range);
				if(pos != knobX(s) - s.x)// a still pointer doesn't round the volume
					val = (pos * SLIDER_MAX + range / 2) / range;
			}
		}
		else if(hot)
			val = min(max(val + step, 0), SLIDER_MAX);
		if(val != s.val)
			changed = i;
		if(val != s.val || hot != s.hot)
			_drawSlider(s, val, hot);
	}
	m_btnMgr.noClick();
	return dragSlider != NULL;
}
