#include <algorithm>
#include "gui.hpp"
#include <algorithm>

template <class T> static inline T loopNum(T i, T s)
{
	return (i + s) % s;
}

TexData CButtonsMgr::_noTexture;

CButtonsMgr m_btnMgr;

bool CButtonsMgr::init()
{
	m_elts.clear();
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
	{
		m_selected[chan] = -1;
		m_rumble[chan] = 0;
	}
	m_rumbleEnabled = false;
	m_soundVolume = 0xFF;
	m_sndClick = NULL;
	m_sndHover = NULL;
	m_noclick = false;
	m_mouse = false;
	m_navX = 0;
	m_navXFor = -1;
	soundInit();

	return true;
}

void CButtonsMgr::beginRebuild(void)
{
	m_oldElts.swap(m_elts);
	m_elts.reserve(m_oldElts.size());
	deselect();
	m_navXFor = -1;
}

void CButtonsMgr::endRebuild(void)
{
	/* a theme with other labels of its own has its elements at other places: those start afresh */
	bool same = m_elts.size() == m_oldElts.size();
	for(u32 i = 0; same && i < m_elts.size(); ++i)
		same = m_elts[i]->t == m_oldElts[i]->t;
	for(u32 i = 0; i < m_oldElts.size(); ++i)
	{
		if(same)
		{
			const SElement *old = m_oldElts[i];
			if(m_elts[i]->str != old->str || old->strLine > 0 || old->strUnwrap)
			{
				if(old->strLine > 0)
					setText(i, old->str, old->strLine, old->strUnwrap);
				else
					setText(i, old->str, old->strUnwrap);
			}
			if(old->t == GUIELT_BUTTON)
			{
				((SButton*)m_elts[i])->disabled = ((const SButton*)old)->disabled;
				((SButton*)m_elts[i])->highlighted = ((const SButton*)old)->highlighted;
			}
			else if(old->t == GUIELT_PROGRESS)
			{
				((SProgressBar*)m_elts[i])->val = ((const SProgressBar*)old)->val;
				((SProgressBar*)m_elts[i])->targetVal = ((const SProgressBar*)old)->targetVal;
			}
		}
		delete m_oldElts[i];
	}
	m_oldElts.clear();
}

s16 CButtonsMgr::addButton(SFont font, const wstringEx &text, int x, int y, u32 width, u32 height, const CColor &color,
	const SButtonTextureSet &texSet, GuiSound *clickSound, GuiSound *hoverSound)
{
	SButton *b = new SButton;

	b->font = font;
	b->visible = false;
	b->text.setText(b->font, text);
	b->str = text;
	b->textColor = color;
	b->x = x + width / 2;
	b->y = y + height / 2;
	b->w = width;
	b->h = height;
	b->alpha = 0;
	b->targetAlpha = 0;
	b->scaleX = 0.f;
	b->scaleY = 0.f;
	b->targetScaleX = 0.f;
	b->targetScaleY = 0.f;
	b->click = 0.f;
	b->tex = texSet;
	b->clickSound = clickSound;
	b->hoverSound = hoverSound;
	b->moveByX = 0;
	b->moveByY = 0;

	u16 sz = m_elts.size();
	m_elts.push_back(b);

	return m_elts.size() > sz ? m_elts.size() - 1 : -2;
}

s16 CButtonsMgr::addPicButton(TexData &texNormal, TexData &texSelected, int x, int y, u32 width, u32 height, GuiSound *clickSound, GuiSound *hoverSound)
{
	SButtonTextureSet texSet;

	texSet.center = texNormal;
	texSet.centerSel = texSelected;
	return addButton(SFont(), wstringEx(), x, y, width, height, CColor(), texSet, clickSound, hoverSound);
}

s16 CButtonsMgr::addPicButton(const u8 *pngNormal, const u8 *pngSelected, int x, int y, u32 width, u32 height, GuiSound *clickSound, GuiSound *hoverSound)
{
	SButtonTextureSet texSet;

	TexHandle.fromPNG(texSet.center, pngNormal);
	TexHandle.fromPNG(texSet.centerSel, pngSelected);
	return addButton(SFont(), wstringEx(), x, y, width, height, CColor(), texSet, clickSound, hoverSound);
}

s16 CButtonsMgr::addLabel(SFont font, const wstringEx &text, int x, int y, u32 width, u32 height, const CColor &color, s16 style, const TexData &bg)
{
	SLabel *lbl = new SLabel;

	lbl->font = font;
	lbl->visible = false;
	lbl->textStyle = style;
	lbl->text.setText(lbl->font, text);
	lbl->str = text;
	lbl->text.setFrame(width, lbl->textStyle, false, true);
	lbl->textColor = color;
	lbl->x = x + width / 2;
	lbl->y = y + height / 2;
	lbl->w = width;
	lbl->h = height;
	lbl->alpha = 0;
	lbl->targetAlpha = 0;
	lbl->scaleX = 0.f;
	lbl->scaleY = 0.f;
	lbl->targetScaleX = 0.f;
	lbl->targetScaleY = 0.f;
	lbl->texBg = bg;
	lbl->moveByX = 0;
	lbl->moveByY = 0;

	u32 sz = m_elts.size();
	m_elts.push_back(lbl);

	return m_elts.size() > sz ? m_elts.size() - 1 : -2;
}

s16 CButtonsMgr::addProgressBar(int x, int y, u32 width, u32 height, SButtonTextureSet &texSet)
{
	SProgressBar *pb = new SProgressBar;

	pb->visible = false;
	pb->x = x + width / 2;
	pb->y = y + height / 2;
	pb->w = width;
	pb->h = height;
	pb->alpha = 0;
	pb->targetAlpha = 0;
	pb->scaleX = 0.f;
	pb->scaleY = 0.f;
	pb->targetScaleX = 0.f;
	pb->targetScaleY = 0.f;
	pb->tex = texSet;
	pb->val = 0.f;
	pb->targetVal = 0.f;
	pb->moveByX = 0;
	pb->moveByY = 0;

	u32 sz = m_elts.size();
	m_elts.push_back(pb);

	return m_elts.size() > sz ? m_elts.size() - 1 : -2;
}

void CButtonsMgr::setText(s16 id, const wstringEx &text, bool unwrap)// unwrap means no wrap
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		m_elts[id]->str = text;
		m_elts[id]->strLine = 0;
		m_elts[id]->strUnwrap = unwrap;
		SLabel *lbl = NULL;
		SButton *btn = NULL;
		switch (m_elts[id]->t)
		{
			case GUIELT_BUTTON:
				btn = (SButton*)m_elts[id];
				btn->text.setText(btn->font, text);
				break;
			case GUIELT_LABEL:
				lbl = (SLabel*)m_elts[id];
				lbl->text.setText(lbl->font, text);
				if (unwrap) 
					lbl->text.setFrame(100000, lbl->textStyle, true, true);
				else
					lbl->text.setFrame(lbl->w, lbl->textStyle, false, !unwrap);
				break;
			case GUIELT_PROGRESS:
				break;
		}
	}
}

void CButtonsMgr::setText(s16 id, const wstringEx &text, u32 startline, bool unwrap)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		m_elts[id]->str = text;
		m_elts[id]->strLine = startline;
		m_elts[id]->strUnwrap = unwrap;
		SButton *btn = NULL;
		SLabel *lbl = NULL;
		switch(m_elts[id]->t)
		{
			case GUIELT_BUTTON:
				btn = (SButton*)m_elts[id];
				btn->text.setText(btn->font, text);
				break;
			case GUIELT_LABEL:
				lbl = (SLabel*)m_elts[id];
				lbl->text.setText(lbl->font, text, startline);
				if (unwrap) 
					lbl->text.setFrame(100000, lbl->textStyle, true, true);
				else
					lbl->text.setFrame(lbl->w, lbl->textStyle, false, !unwrap);
				break;
			case GUIELT_PROGRESS:
				break;
		}
	}
}

void CButtonsMgr::setBtnTexture(s16 id, TexData &texNormal, TexData &texSelected, bool cleanup)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SButton *b = (SButton*)m_elts[id];// buttons only. ie. source buttons and checkboxes
		if(cleanup)/* free old textures for source buttons */
		{
			TexHandle.Cleanup(b->tex.center);
			TexHandle.Cleanup(b->tex.centerSel);
		}
		/*change textures */
		b->tex.center = texNormal;
		b->tex.centerSel = texSelected;
	}
}

void CButtonsMgr::setBtnLook(s16 id, const SButtonTextureSet &texSet, const CColor &color)
{
	if(id < 0 || id >= (s32)m_elts.size() || m_elts[id]->t != GUIELT_BUTTON)
		return;
	SButton *b = (SButton*)m_elts[id];
	b->tex = texSet;
	b->textColor = color;
	b->hasTextColorSel = false;
}

void CButtonsMgr::setTextColor(s16 id, const CColor &color)
{
	if(id < 0 || id >= (s32)m_elts.size())
		return;
	if(m_elts[id]->t == GUIELT_LABEL)
		((SLabel*)m_elts[id])->textColor = color;
	else if(m_elts[id]->t == GUIELT_BUTTON)
		((SButton*)m_elts[id])->textColor = color;
}

void CButtonsMgr::setPointerOnly(s16 id, bool pointerOnly)
{
	if(id == -1) return;
	if(id < (s32)m_elts.size() && m_elts[id]->t == GUIELT_BUTTON)
		((SButton*)m_elts[id])->pointerOnly = pointerOnly;
}

void CButtonsMgr::setSpinner(s16 minus, s16 value, s16 plus, const TexData &texSel)
{
	const s16 ids[] = { minus, value, plus };
	for(int i = 0; i < 3; ++i)
		if(ids[i] < 0 || ids[i] >= (s32)m_elts.size() || m_elts[ids[i]]->t != (i == 1 ? GUIELT_LABEL : GUIELT_BUTTON))
			return;
	for(int i = 0; i < 3; ++i)
	{
		m_elts[ids[i]]->spinMinus = minus;
		m_elts[ids[i]]->spinValue = value;
		m_elts[ids[i]]->spinPlus = plus;
	}
	((SLabel*)m_elts[value])->texSel = texSel;
}

/* the button, if it's a spinner's - or + */
const CButtonsMgr::SButton *CButtonsMgr::_spinnerOf(s32 id) const
{
	if(id < 0 || id >= (s32)m_elts.size() || m_elts[id]->t != GUIELT_BUTTON)
		return NULL;
	const SButton *b = (const SButton*)m_elts[id];
	return b->spinPlus >= 0 ? b : NULL;
}

/* the d-pad's highlight enlarges a spinner as one: all of it has the size of the half that's selected
   (or was, going back). 1: as it is */
float CButtonsMgr::_spinnerGrowth(const SElement &e) const
{
	if(m_mouse || e.spinPlus < 0 || !e.visible)
		return 1.f;
	return std::max(1.f, std::max(m_elts[e.spinMinus]->scaleX, m_elts[e.spinPlus]->scaleX));
}

bool CButtonsMgr::getSpinner(s16 id, s16 &minus, s16 &plus) const
{
	const SButton *b = _spinnerOf(id);
	if(b == NULL)
		return false;
	minus = b->spinMinus;
	plus = b->spinPlus;
	return true;
}

void CButtonsMgr::setDisabled(s16 id, bool disabled)
{
	if(id < 0 || id >= (s32)m_elts.size() || m_elts[id]->t != GUIELT_BUTTON)
		return;
	((SButton*)m_elts[id])->disabled = disabled;
	if(!disabled)
		return;
	/* it can't stay selected */
	for(int chan = WPAD_MAX_WIIMOTES - 1; chan >= 0; chan--)
		if(m_selected[chan] == id)
			m_selected[chan] = -1;
	m_elts[id]->targetScaleX = 1.f;
	m_elts[id]->targetScaleY = 1.f;
}

void CButtonsMgr::setHighlight(s16 id, bool highlight)
{
	if(id >= 0 && id < (s32)m_elts.size() && m_elts[id]->t == GUIELT_BUTTON)
		((SButton*)m_elts[id])->highlighted = highlight;
}

void CButtonsMgr::setFixedSize(s16 id, bool fixedSize)
{
	if(id >= 0 && id < (s32)m_elts.size() && m_elts[id]->t == GUIELT_BUTTON)
		((SButton*)m_elts[id])->fixedSize = fixedSize;
}

/* the button's text keeps its line breaks, and its first line has its own font */
void CButtonsMgr::setOwnLines(s16 id, const SFont &firstFont)
{
	if(id < 0 || id >= (s32)m_elts.size() || m_elts[id]->t != GUIELT_BUTTON)
		return;
	((SButton*)m_elts[id])->ownLines = true;
	((SButton*)m_elts[id])->firstFont = firstFont;
	((SButton*)m_elts[id])->text.setFirstFont(firstFont);
}

void CButtonsMgr::setSelTextColor(s16 id, const CColor &color)
{
	if(id >= 0 && id < (s32)m_elts.size() && m_elts[id]->t == GUIELT_BUTTON)
	{
		((SButton*)m_elts[id])->textColorSel = color;
		((SButton*)m_elts[id])->hasTextColorSel = true;
	}
}

/* how much a selected element is enlarged: scale, or 1 for a fixed size button */
float CButtonsMgr::_selScale(const SElement &e, float scale)
{
	return e.t == GUIELT_BUTTON && ((const SButton*)&e)->fixedSize ? 1.f : scale;
}

void CButtonsMgr::freeBtnTexture(s16 id)
{
	if(id == -1) return;
	if(id < (s32)m_elts.size())
	{
		SButton *b = (SButton*)m_elts[id];// for buttons only. ie. source buttons
		TexHandle.Cleanup(b->tex.center);
		TexHandle.Cleanup(b->tex.centerSel);
	}
}

void CButtonsMgr::setTexture(s16 id, TexData &bg)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SLabel *lbl = NULL;
		switch(m_elts[id]->t)
		{
			case GUIELT_BUTTON:
				break;
			case GUIELT_LABEL:
				lbl = (SLabel*)m_elts[id];
				lbl->texBg = bg;//change texture
				break;
			case GUIELT_PROGRESS:
				break;
		}
	}
}

void CButtonsMgr::setTexture(s16 id, TexData &bg, int width, int height)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SLabel *lbl = NULL;
		switch(m_elts[id]->t)
		{
			case GUIELT_BUTTON:
				break;
			case GUIELT_LABEL:
				lbl = (SLabel*)m_elts[id];
				lbl->texBg = bg;//change texture
				/* x and y are currently the center of the w and h plus x and y */
				/* we need to set x and y back to upper left corner */
				lbl->x = lbl->x - lbl->w / 2;
				lbl->y = lbl->y - lbl->h / 2;
				lbl->w = width;
				lbl->h = height;
				lbl->x = lbl->x + width / 2;// set to new center based on new w and h
				lbl->y = lbl->y + height / 2;
				lbl->targetPos = Vector3D((float)(lbl->x + lbl->hideParam.dx), (float)(lbl->y + lbl->hideParam.dy), 0.f);
				lbl->pos = lbl->targetPos;
				break;
			case GUIELT_PROGRESS:
				break;
		}
	}
}

void CButtonsMgr::setTexture(s16 id, TexData &bg, int x_pos, int y_pos, int width, int height)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SLabel *lbl = NULL;
		switch(m_elts[id]->t)
		{
			case GUIELT_BUTTON:
				break;
			case GUIELT_LABEL:
				lbl = (SLabel*)m_elts[id];
				lbl->texBg = bg;//change texture
				lbl->w = width;
				lbl->h = height;
				lbl->x = x_pos + width / 2;
				lbl->y = y_pos + height / 2;
				lbl->targetPos = Vector3D((float)(lbl->x + lbl->hideParam.dx), (float)(lbl->y + lbl->hideParam.dy), 0.f);
				lbl->pos = lbl->targetPos;
				break;
			case GUIELT_PROGRESS:
				break;
		}
	}
}

void CButtonsMgr::setPosition(s16 id, int x, int y)
{
	if(id < 0 || id >= (s32)m_elts.size())
		return;
	SElement &e = *m_elts[id];
	e.x = x;
	e.y = y;
	e.targetPos = Vector3D((float)x, (float)y, 0.f);
	e.pos = e.targetPos;
}

void CButtonsMgr::setProgress(s16 id, float f, bool instant)
{
	if(m_elts[id]->t == GUIELT_PROGRESS)
	{
		SProgressBar *p = (SProgressBar*)m_elts[id];
		p->targetVal = std::min(std::max(0.f, f), 1.f);
		if (instant) p->val = p->targetVal;
	}
}

void CButtonsMgr::reset(s16 id, bool instant)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SElement &e = *m_elts[id];
		e.x -= e.moveByX;
		e.y -= e.moveByY;
		if (instant)
		{
			e.pos.x -= e.moveByX;
			e.pos.y -= e.moveByY;
		}
		e.targetPos.x -= e.moveByX;
		e.targetPos.y -= e.moveByY;
		e.moveByX = 0;
		e.moveByY = 0;
	}
}

void CButtonsMgr::moveBy(s16 id, int x, int y, bool instant)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		CButtonsMgr::SElement &e = *m_elts[id];
		e.moveByX += x;
		e.moveByY += y;
		e.x += x;
		e.y += y;
		if (instant)
		{
			e.pos.x += x;
			e.pos.y += y;
		}
		e.targetPos.x += x;
		e.targetPos.y += y;
	}
}

void CButtonsMgr::getTotalHeight(s16 id, int &height)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SLabel *l = (SLabel*)m_elts[id];
		height = l->text.getTotalHeight();
	}
}

void CButtonsMgr::getDimensions(s16 id, int &x, int &y, u32 &width, u32 &height)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		CButtonsMgr::SElement &e = *m_elts[id];
		x = e.targetPos.x;
		y = e.targetPos.y;
		width = e.w;
		height = e.h;
		if(e.t == GUIELT_LABEL)
		{
			SLabel *l = (SLabel*)m_elts[id];
			// Calculate height
			height = l->text.getTotalHeight();
		}
	}
}

void CButtonsMgr::hide(s16 id, int dx, int dy, float scaleX, float scaleY, bool instant)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SElement &e = *m_elts[id];
		e.hideParam.dx = dx;
		e.hideParam.dy = dy;
		e.hideParam.scaleX = scaleX;
		e.hideParam.scaleY = scaleY;
		e.visible = false;
		e.targetScaleX = scaleX;
		e.targetScaleY = scaleY;
		e.targetPos = Vector3D((float)(e.x + dx), (float)(e.y + dy), 0.f);
		e.targetAlpha = 0x00;
		if (instant)
		{
			e.scaleX = e.targetScaleX;
			e.scaleY = e.targetScaleY;
			e.pos = e.targetPos;
			e.alpha = e.targetAlpha;
		}
		for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
			if (m_selected[chan] == id)
				m_selected[chan] = -1;
	}
}

void CButtonsMgr::hide(s16 id, bool instant)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		CButtonsMgr::SElement &e = *m_elts[id];
		hide(id, e.hideParam.dx, e.hideParam.dy, e.hideParam.scaleX, e.hideParam.scaleY, instant);
	}
}

void CButtonsMgr::show(s16 id, bool instant)
{
	if (id == -1) return;
	if (id < (s32)m_elts.size())
	{
		SElement &e = *m_elts[id];
		e.visible = true;
		/* shown again while the d-pad is on it (its menu turned a page): it stays enlarged */
		const float scale = !m_mouse && m_selected[0] == id ? _selScale(e, 1.1f) : 1.f;
		e.targetScaleX = scale;
		e.targetScaleY = scale;
		e.targetPos = Vector3D((float)e.x, (float)e.y, 0);
		e.targetAlpha = 0xFF;
		if (instant)
		{
			e.scaleX = e.targetScaleX;
			e.scaleY = e.targetScaleY;
			e.pos = e.targetPos;
			e.alpha = e.targetAlpha;
		}
	}
}

void CButtonsMgr::stopSounds(void)
{
	for (u32 i = 0; i < m_elts.size(); ++i)
		if (m_elts[i]->t == GUIELT_BUTTON)
		{
			SButton *b = (SButton*)m_elts[i];
			if(b->hoverSound != NULL)
				b->hoverSound->Stop();
			if(b->clickSound != NULL)
				b->clickSound->Stop();
		}
	if(m_sndClick != NULL)
		m_sndClick->Stop();
}

/* The GUI's one sound: the click. Buttons play it when they are used (selected() / click()), and
   the menus for the shortcuts that change what's on screen. Silent at a GUI volume of 0. */
void CButtonsMgr::setClickSound(GuiSound *snd)
{
	m_sndClick = snd;
}

void CButtonsMgr::playClick(void)
{
	if(m_soundVolume > 0 && m_sndClick != NULL)
		m_sndClick->Play(m_soundVolume);
}

void CButtonsMgr::setSoundVolume(int vol)
{
	m_soundVolume = std::min(std::max(0, vol), 0xFF);
}

void CButtonsMgr::setRumble(int chan, bool wii, bool gc, bool wupc)
{
	wii_rumble[chan] = wii;
	gc_rumble[chan] = gc;
	wupc_rumble[chan] = wupc;
}

void CButtonsMgr::setMouse(bool enable)
{
	m_mouse = enable;
}

void CButtonsMgr::noClick(bool noclick)
{
	m_noclick = noclick;
}

// **********************************************************************************************
// * This makes the click sound when a button is selected unless m_noclick is true.             *
// * You check to see if a controller button pressed and then call m_btnMgr.selected(btn name)  *
// **********************************************************************************************
bool CButtonsMgr::selected(s16 button)
{
	for(int chan = WPAD_MAX_WIIMOTES - 1; chan >= 0; chan--)
	{
		if(m_selected[chan] == button)
		{
			if(m_selected[chan] != -1 && !m_noclick) 
				click(m_selected[chan]);
			return true;
		}
	}
	return false;
}

// we use this for checkboxes. when clicked it is hidden which looses the selected state. so when its re-shown we call this to also auto select it.
void CButtonsMgr::setSelected(s16 button)
{
	SElement &e = *m_elts[button];
	m_selected[0] = button;
	m_preselected = true;
	e.targetScaleX = _selScale(e, 1.1f);
	e.targetScaleY = _selScale(e, 1.1f);
}


// **********************************************************************************************
// * Plays the click sound for the function above.  Also sets rumble off and enlarges button    *
// **********************************************************************************************
void CButtonsMgr::click(s16 id)
{
	bool played = false;// once, not once per controller
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
	{
		WUPC_Rumble(chan, 0);
		WPAD_Rumble(chan, 0);
		PAD_ControlMotor(chan, 0);

		if (id == -1) id = m_selected[chan];
		if (id == -1) continue;
		if (id < (s32)m_elts.size() && m_elts[id]->t == GUIELT_BUTTON)
		{
			SButton *b = (SButton*)m_elts[id];
			if (!b->fixedSize)// fixed-size buttons don't do the growing, fading copy either
				b->click = 1.f;
			b->scaleX = _selScale(*b, 1.1f);
			b->scaleY = _selScale(*b, 1.1f);
			if (!played)
			{
				GuiSound *snd = b->clickSound != NULL ? b->clickSound : m_sndClick;
				if (m_soundVolume > 0 && snd != NULL)
					snd->Play(m_soundVolume);
				played = true;
			}
		}
	}
}

// ********************************************************************************************
// * This is for using the mouse/pointer to select a button. It slightly enlarges the button, *
// * makes the hover sound if it's newly selected and if m_noHover is not set, and uses		  *
// * rumble if set on.																		  *
// ********************************************************************************************
void CButtonsMgr::mouse(int chan, int x, int y)
{
	if (m_elts.empty()) return;

	if(chan == 0)
		m_preselected = false;
	float w, h;
	s32 start = -1;// used as the current or last button
	if(m_selected[chan] != -1 && m_selected[chan] < (s32)m_elts.size())
	{
		// return current or last button to its normal scale
		m_elts[m_selected[chan]]->targetScaleX = 1.f;
		m_elts[m_selected[chan]]->targetScaleY = 1.f;
		start = m_selected[chan];
	}
	m_selected[chan] = -1;
	for(int i = (int)m_elts.size() - 1; i >= 0; --i)
	{
		SElement &e = *m_elts[i];
		if(e.t == GUIELT_BUTTON)
		{
			SButton &but = *(SButton*)&e;
			w = (float)(but.w / 2);
			h = (float)(but.h / 2);
			if(but.visible && (float)x >= but.pos.x - w && (float)x < but.pos.x + w && (float)y >= but.pos.y - h && (float)y < but.pos.y + h)
			{
				if(but.disabled)// under the pointer, but nothing is selected
					break;
				m_selected[chan] = i;
				/* another player's pointer comes to a button: the preselected one gives way, or A would
				   press both (Shutdown in the Home menu, whatever player 2 pointed at) */
				if(m_preselected && start != i)
				{
					m_preselected = false;
					if(m_selected[0] != -1 && m_selected[0] < (s32)m_elts.size())
					{
						m_elts[m_selected[0]]->targetScaleX = 1.f;
						m_elts[m_selected[0]]->targetScaleY = 1.f;
					}
					m_selected[0] = -1;
				}
				but.targetScaleX = _selScale(but, 1.05f);
				but.targetScaleY = _selScale(but, 1.05f);
				// 
				if(start != m_selected[chan])// if it's a new button: rumble (no sound: only using a button clicks)
				{
					if(m_rumbleEnabled)
					{
						m_rumble[chan] = 4;
						if(wupc_rumble[chan]) WUPC_Rumble(chan, 1);
						if(wii_rumble[chan]) WPAD_Rumble(chan, 1);
						if(gc_rumble[chan]) PAD_ControlMotor(chan, 1);
					}
				}
				break;
			}
		}
	}
}

// **************************************************************************************************
// * This is for moving backwards to the next available button when using the d-pad instead of the  *
// * pointer/mouse. The Button is slightly enlarged to show it's been selected. 		 			*
// **************************************************************************************************
void CButtonsMgr::up(void)
{
	_stepSelection(false);
}

void CButtonsMgr::down(void)
{
	_stepSelection(true);
}

/* Up/down used to step through buttons in the order the menu created them. That order often
   doesn't match the screen: the settings menus create every row's main button (e.g. "Go")
   before the -/+ buttons, so going down from a -/+ row jumped back to the bottom of the
   screen and the Go buttons seemed to be skipped. Step in reading order instead: top to
   bottom, left to right. Each button's layout position (theme-adjusted) is used, not its
   animated one. Buttons whose centres are within ROW_TOLERANCE pixels vertically count as
   one row. */
#define ROW_TOLERANCE 12

struct SNavEntry
{
	u32 idx;
	int x, y, row;
};

static bool navByY(const SNavEntry &a, const SNavEntry &b)
{
	if(a.y != b.y) return a.y < b.y;
	if(a.x != b.x) return a.x < b.x;
	return a.idx < b.idx;
}

static bool navByRow(const SNavEntry &a, const SNavEntry &b)
{
	if(a.row != b.row) return a.row < b.row;
	if(a.x != b.x) return a.x < b.x;
	return a.idx < b.idx;
}

void CButtonsMgr::_stepSelection(bool forward)
{
	if(m_elts.empty() || m_mouse)
		return;
	s32 current = -1;
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
	{
		// check if a element is selected and if so use it as start element
		if(m_selected[chan] != -1 && m_selected[chan] < (s32)m_elts.size())
		{
			// return current or last button to its normal scale
			m_elts[m_selected[chan]]->targetScaleX = 1.f;
			m_elts[m_selected[chan]]->targetScaleY = 1.f;
			current = m_selected[chan];
		}
		m_selected[chan] = -1;
	}
	if(_spinnerOf(current) != NULL)
		current = _spinnerOf(current)->spinPlus;
	vector<SNavEntry> order;
	for(u32 i = 0; i < m_elts.size(); ++i)
	{
		SElement &e = *m_elts[i];
		if(e.t == GUIELT_BUTTON && e.visible && !((SButton*)&e)->pointerOnly && !((SButton*)&e)->disabled && ((SButton*)&e)->spinMinus != (s32)i)
		{
			SNavEntry n = { i, e.x, e.y, 0 };
			order.push_back(n);
		}
	}
	if(order.empty())
		return;
	/* group into rows: a new row starts when a centre is more than ROW_TOLERANCE below the row's first */
	sort(order.begin(), order.end(), navByY);
	int row = 0, rowY = order[0].y;
	for(u32 i = 0; i < order.size(); ++i)
	{
		if(order[i].y - rowY > ROW_TOLERANCE)
		{
			++row;
			rowY = order[i].y;
		}
		order[i].row = row;
	}
	sort(order.begin(), order.end(), navByRow);

	u32 n = order.size(), pos;
	for(pos = 0; pos < n && (s32)order[pos].idx != current; ++pos)
		;
	u32 next;
	if(pos == n)// nothing selected (or it was hidden): start at the top, or the bottom going up
		next = forward ? 0 : n - 1;
	else
		next = forward ? (pos + 1) % n : (pos + n - 1) % n;

	SElement &e = *m_elts[order[next].idx];
	m_selected[0] = order[next].idx;
	m_preselected = true;
	e.targetScaleX = _selScale(e, 1.1f);// mouse only enlarges 1.05
	e.targetScaleY = _selScale(e, 1.1f);
}

int CButtonsMgr::stepDir(int dx, int dy)
{
	if(m_elts.empty() || m_mouse)
		return -1;
	s32 current = -1;
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		if(m_selected[chan] != -1 && m_selected[chan] < (s32)m_elts.size())
		{
			SElement &e = *m_elts[m_selected[chan]];
			if(e.t == GUIELT_BUTTON && e.visible)
				current = m_selected[chan];
		}
	if(current == -1)// nothing selected: start at the top left
	{
		_stepSelection(true);
		return 1;
	}
	if(_spinnerOf(current) != NULL)
		current = _spinnerOf(current)->spinPlus;
	SElement &cur = *m_elts[current];
	int navX = (m_navXFor == current) ? m_navX : cur.x;
	s32 best = -1;
	int bestRow = 0, bestDist = 0;
	for(u32 i = 0; i < m_elts.size(); ++i)
	{
		SElement &e = *m_elts[i];
		if((s32)i == current || e.t != GUIELT_BUTTON || !e.visible || ((SButton*)&e)->pointerOnly || ((SButton*)&e)->disabled || ((SButton*)&e)->spinMinus == (s32)i)
			continue;
		int rx = e.x - cur.x, ry = e.y - cur.y;
		if(dx != 0)// same row, that side, nearest
		{
			if(abs(ry) > ROW_TOLERANCE || rx * dx <= 0)
				continue;
			if(best == -1 || abs(rx) < bestDist)
			{
				best = i;
				bestDist = abs(rx);
			}
		}
		else// nearest row that way, then nearest to the column
		{
			if(ry * dy <= ROW_TOLERANCE)
				continue;
			int row = abs(ry), dist = abs(e.x - navX);
			if(best == -1 || row < bestRow - ROW_TOLERANCE || (abs(row - bestRow) <= ROW_TOLERANCE && (dist < bestDist || (dist == bestDist && e.x < m_elts[best]->x))))
			{
				best = i;
				bestRow = row;
				bestDist = dist;
			}
		}
	}
	if(best == -1)
		return 0;
	cur.targetScaleX = 1.f;
	cur.targetScaleY = 1.f;
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		m_selected[chan] = -1;
	m_selected[0] = best;
	SElement &e = *m_elts[best];
	e.targetScaleX = _selScale(e, 1.1f);
	e.targetScaleY = _selScale(e, 1.1f);
	m_navX = dy != 0 ? navX : e.x;
	m_navXFor = best;
	return 1;
}

void CButtonsMgr::tick(void)
{
	for (u32 i = 0; i < m_elts.size(); ++i)
		m_elts[i]->tick();
	for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
		if (m_rumble[chan] > 0 && --m_rumble[chan] == 0)
		{
			WUPC_Rumble(chan, 0);
			WPAD_Rumble(chan, 0);
			PAD_ControlMotor(chan, 0);
		}

}

void CButtonsMgr::SLabel::tick(void)
{
	CButtonsMgr::SElement::tick();
	text.tick();
}

void CButtonsMgr::SButton::tick(void)
{
	CButtonsMgr::SElement::tick();
	click += -click * 0.2f;
	if (click < 0.01f) click = 0.f;
	text.tick();
}

void CButtonsMgr::SProgressBar::tick(void)
{
	CButtonsMgr::SElement::tick();
	val += (targetVal - val) * 0.1f;
}

void CButtonsMgr::SElement::tick(void)
{
	scaleX += (targetScaleX - scaleX) * (targetScaleX > scaleX ? 0.3f : 0.1f);
	scaleY += (targetScaleY - scaleY) * (targetScaleY > scaleY ? 0.3f : 0.1f);
	int alphaDist = (int)targetAlpha - (int)alpha;
	alpha += abs(alphaDist) >= 8 ? (u8)(alphaDist / 8) : (u8)alphaDist;
	pos += (targetPos - pos) * 0.1f;
}

void CButtonsMgr::setMixTexture(s16 id, const TexData &tex)
{
	if(id >= 0 && id < (s32)m_elts.size() && m_elts[id]->t == GUIELT_LABEL)
		((SLabel*)m_elts[id])->texMix = tex;
}

/* The next quads show the texture in GX_TEXMAP0 (its alpha is the one that counts) with the second
   one mixed in: colour = first * (1 - mix) + second * mix. false: nothing to mix */
bool CButtonsMgr::_beginMix(const SElement &e, const TexData &second)
{
	if(e.mix <= 0 || second.data == NULL)
		return false;
	GXTexObj texObj;
	GX_InitTexObj(&texObj, second.data, second.width, second.height, second.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
	GX_LoadTexObj(&texObj, GX_TEXMAP1);
	const u8 k = e.mix;
	GX_SetTevKColor(GX_KCOLOR0, CColor(k, k, k, 0xFF));
	GX_SetTevDirect(GX_TEVSTAGE1);
	GX_SetTevSwapMode(GX_TEVSTAGE1, GX_TEV_SWAP0, GX_TEV_SWAP0);
	GX_SetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD0, GX_TEXMAP1, GX_COLORNULL);
	GX_SetTevKColorSel(GX_TEVSTAGE1, GX_TEV_KCSEL_K0);
	GX_SetTevColorIn(GX_TEVSTAGE1, GX_CC_CPREV, GX_CC_TEXC, GX_CC_KONST, GX_CC_ZERO);
	GX_SetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
	GX_SetTevColorOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetTevAlphaOp(GX_TEVSTAGE1, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
	GX_SetNumTevStages(2);
	return true;
}

void CButtonsMgr::_endMix(void)
{
	GX_SetNumTevStages(1);
}

void CButtonsMgr::_drawBtn(CButtonsMgr::SButton &b, bool selected, bool click)
{
	GXTexObj texObjLeft;
	GXTexObj texObjCenter;
	GXTexObj texObjRight;
	Mtx modelViewMtx;
	u8 alpha = b.alpha;
	float w, h, wh, scaleX = b.scaleX, scaleY = b.scaleY;

	if (click)
	{
		alpha = (u8)(b.click * 255.f);
		scaleX = (1.f - b.click) * 1.6f;
		scaleY = (1.f - b.click) * 1.6f;
	}
	if (alpha == 0 || scaleX == 0.f || scaleY == 0.f) return;
	guMtxIdentity(modelViewMtx);
	guMtxTransApply(modelViewMtx, modelViewMtx, b.pos.x, b.pos.y, 0.f);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	if (!!b.tex.left.data && !!b.tex.right.data && !!b.tex.leftSel.data && !!b.tex.rightSel.data && !!b.tex.center.data && !!b.tex.centerSel.data)
	{
		if (selected)
		{
			GX_InitTexObj(&texObjLeft, b.tex.leftSel.data, b.tex.leftSel.width, b.tex.leftSel.height, b.tex.leftSel.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
			GX_InitTexObj(&texObjCenter, b.tex.centerSel.data, b.tex.centerSel.width, b.tex.centerSel.height, b.tex.centerSel.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
			GX_InitTexObj(&texObjRight, b.tex.rightSel.data, b.tex.rightSel.width, b.tex.rightSel.height, b.tex.rightSel.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		}
		else
		{
			GX_InitTexObj(&texObjLeft, b.tex.left.data, b.tex.left.width, b.tex.left.height, b.tex.left.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
			GX_InitTexObj(&texObjCenter, b.tex.center.data, b.tex.center.width, b.tex.center.height, b.tex.center.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
			GX_InitTexObj(&texObjRight, b.tex.right.data, b.tex.right.width, b.tex.right.height, b.tex.right.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		}
		w = (float)(b.w / 2) * scaleX;
		h = (float)(b.h / 2) * scaleY;
		wh = (float)(b.h / 2) * scaleX;
		GX_LoadTexObj(&texObjLeft, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(-w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(2.f * wh - w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(2.f * wh - w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(-w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		GX_LoadTexObj(&texObjCenter, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(2.f * wh - w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(w - 2.f * wh, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(w - 2.f * wh, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(2.f * wh - w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		GX_LoadTexObj(&texObjRight, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(w - 2.f * wh, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(w - 2.f * wh, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
	}
	else if (!!b.tex.center.data && !!b.tex.centerSel.data)
	{
		if (selected && b.mix < 0)
			GX_InitTexObj(&texObjLeft, b.tex.centerSel.data, b.tex.centerSel.width, b.tex.centerSel.height, b.tex.centerSel.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		else
			GX_InitTexObj(&texObjLeft, b.tex.center.data, b.tex.center.width, b.tex.center.height, b.tex.center.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		w = (float)(b.w / 2) * scaleX;
		h = (float)(b.h / 2) * scaleY;
		GX_LoadTexObj(&texObjLeft, GX_TEXMAP0);
		const bool mixed = _beginMix(b, b.tex.centerSel);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(-w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(-w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		if (mixed)
			_endMix();
	}
	if (!b.font.font) return;
	b.font.font->reset();
	b.font.font->setXScale(scaleX);
	b.font.font->setYScale(scaleY);
	if(b.firstFont.font != NULL)
	{
		b.firstFont.font->reset();
		b.firstFont.font->setXScale(scaleX);
		b.firstFont.font->setYScale(scaleY);
	}
	const CColor &tc = selected && b.hasTextColorSel ? b.textColorSel : b.textColor;
	b.text.setColor(CColor(tc.r, tc.g, tc.b, (u8)((int)tc.a * (int)alpha / 0xFF)));
	b.text.setFrame(b.w, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE, !b.ownLines, true);
	b.text.draw();
}

/* One direction of a frame: where its pieces are and which part of the picture each shows. The caps
   at both ends keep their size, the middle's part of the picture is repeated between them. */
struct FramePiece
{
	float p0, p1;// on the screen
	float t0, t1;// in the picture, 0 to 1
};
static void framePieces(vector<FramePiece> &out, float size, float tex, float cap, float scale)
{
	out.clear();
	const float c = cap * scale;
	const float mid = tex - 2.f * cap;
	const float start = -size / 2.f;
	const float end = size / 2.f;
	if(c > 0.f)
		out.push_back({ start, start + c, 0.f, cap / tex });
	if(size - 2.f * c > 0.01f)
	{
		if(mid < 4.f)// hardly a middle: its centre line, stretched
			out.push_back({ start + c, end - c, 0.5f, 0.5f });
		else
			for(float p = start + c; p < end - c - 0.01f; p += mid * scale)
			{
				const float len = std::min(mid * scale, end - c - p);
				out.push_back({ p, p + len, cap / tex, (cap + len / scale) / tex });
			}
	}
	if(c > 0.f)
		out.push_back({ end - c, end, 1.f - cap / tex, 1.f });
}

/* A frame of w x h: the corners as they are, the border and the inside repeated, nothing stretched.
   All of it is smaller only when the corners wouldn't fit. */
static void drawFrame(const TexData &tex, float w, float h, float scaleX, float scaleY, u8 alpha)
{
	static vector<FramePiece> cols, rows;// kept: no memory asked for in every frame
	const float scale = std::min(1.f, std::min(w / (2.f * std::max((int)tex.capX, 1)), h / (2.f * std::max((int)tex.capY, 1))));
	framePieces(cols, w, tex.width, tex.capX, scale);
	framePieces(rows, h, tex.height, tex.capY, scale);
	GX_Begin(GX_QUADS, GX_VTXFMT0, cols.size() * rows.size() * 4);
	for(const FramePiece &r : rows)
		for(const FramePiece &c : cols)
		{
			GX_Position3f32(c.p0 * scaleX, r.p0 * scaleY, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(c.t0, r.t0);
			GX_Position3f32(c.p1 * scaleX, r.p0 * scaleY, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(c.t1, r.t0);
			GX_Position3f32(c.p1 * scaleX, r.p1 * scaleY, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(c.t1, r.t1);
			GX_Position3f32(c.p0 * scaleX, r.p1 * scaleY, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(c.t0, r.t1);
		}
	GX_End();
}

void CButtonsMgr::_drawLbl(CButtonsMgr::SLabel &b, bool selected)
{
	const TexData &texBg = selected && b.texSel.data != NULL ? b.texSel : b.texBg;
	GXTexObj texObj;
	Mtx modelViewMtx;
	u8 alpha = b.alpha;
	float scaleX = b.scaleX;
	float scaleY = b.scaleY;

	if (alpha == 0 || scaleX == 0.f || scaleY == 0.f)
		return;
	float w = (float)(b.w / 2) * scaleX;
	float h = (float)(b.h / 2) * scaleY;
	guMtxIdentity(modelViewMtx);
	guMtxTransApply(modelViewMtx, modelViewMtx, b.pos.x, b.pos.y, 0.f);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	if (texBg.data != NULL)
	{
		GX_InitTexObj(&texObj, texBg.data, texBg.width, texBg.height, texBg.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		GX_LoadTexObj(&texObj, GX_TEXMAP0);
		if(texBg.capX > 0 || texBg.capY > 0)
			drawFrame(texBg, (float)(b.w / 2 * 2), (float)(b.h / 2 * 2), scaleX, scaleY, alpha);
		else
		{
			const bool mixed = _beginMix(b, b.texMix);
			GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
			GX_Position3f32(-w, -h, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(0.f, 0.f);
			GX_Position3f32(w, -h, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(1.f, 0.f);
			GX_Position3f32(w, h, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(1.f, 1.f);
			GX_Position3f32(-w, h, 0.f);
			GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
			GX_TexCoord2f32(0.f, 1.f);
			GX_End();
			if (mixed)
				_endMix();
		}
	}

	if (!b.font.font) return;

	b.font.font->reset();
	b.font.font->setXScale(scaleX);
	b.font.font->setYScale(scaleY);
	float posX = b.pos.x;
	float posY = b.pos.y;
	if ((b.textStyle & FTGX_JUSTIFY_CENTER) == 0)
	{
		if ((b.textStyle & FTGX_JUSTIFY_RIGHT) != 0)
			posX += w;
		else
			posX -= w;
	}
	if ((b.textStyle & FTGX_ALIGN_MIDDLE) == 0)
	{
		if ((b.textStyle & FTGX_ALIGN_BOTTOM) != 0)
			posY += h;
		else
			posY -= h;
	}
	guMtxIdentity(modelViewMtx);
	guMtxTransApply(modelViewMtx, modelViewMtx, posX, posY, 0.f);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	if (b.moveByX != 0 || b.moveByY != 0)
		GX_SetScissor(b.targetPos.x - b.moveByX - b.w/2, b.targetPos.y - b.moveByY - b.h/2, b.w, b.h);

	b.text.setColor(CColor(b.textColor.r, b.textColor.g, b.textColor.b, (u8)((int)b.textColor.a * (int)alpha / 0xFF)));
	b.text.draw();
	if (b.moveByX != 0 || b.moveByY != 0)
		GX_SetScissor(0, 0, m_vid.width(), m_vid.height());
}

void CButtonsMgr::_drawPBar(const CButtonsMgr::SProgressBar &b)
{
	Mtx modelMtx, modelViewMtx, viewMtx;
	u8 alpha = b.alpha;
	float scaleX = b.scaleX;
	float scaleY = b.scaleY;

	if (alpha == 0 || scaleX == 0.f || scaleY == 0.f) return;

	guMtxIdentity(modelMtx);
	guMtxIdentity(viewMtx);
	guMtxTransApply(modelMtx, modelMtx, b.pos.x, b.pos.y, 0.f);
	guMtxConcat(viewMtx, modelMtx, modelViewMtx);
	GX_LoadPosMtxImm(modelViewMtx, GX_PNMTX0);
	if (!!b.tex.left.data && !!b.tex.right.data && !!b.tex.leftSel.data && !!b.tex.rightSel.data && !!b.tex.center.data && !!b.tex.centerSel.data)
	{
		GXTexObj texObjBg, texObjBgL, texObjBgR, texObjBar, texObjBarL, texObjBarR;
		float w, h, wh, x1,x2, tx;
		GX_InitTexObj(&texObjBarL, b.tex.leftSel.data, b.tex.leftSel.width, b.tex.leftSel.height, b.tex.leftSel.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		GX_InitTexObj(&texObjBar, b.tex.centerSel.data, b.tex.centerSel.width, b.tex.centerSel.height, b.tex.centerSel.format, GX_REPEAT, GX_CLAMP, GX_FALSE);
		GX_InitTexObj(&texObjBarR, b.tex.rightSel.data, b.tex.rightSel.width, b.tex.rightSel.height, b.tex.rightSel.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		GX_InitTexObj(&texObjBgL, b.tex.left.data, b.tex.left.width, b.tex.left.height, b.tex.left.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		GX_InitTexObj(&texObjBg, b.tex.center.data, b.tex.center.width, b.tex.center.height, b.tex.center.format, GX_REPEAT, GX_CLAMP, GX_FALSE);
		GX_InitTexObj(&texObjBgR, b.tex.right.data, b.tex.right.width, b.tex.right.height, b.tex.right.format, GX_CLAMP, GX_CLAMP, GX_FALSE);
		w = (float)(b.w / 2) * scaleX;
		h = (float)(b.h / 2) * scaleY;
		wh = (float)(b.h / 2) * scaleX;
		x1 = 2.f * wh - w;
		x2 = w - 2.f * wh;
		GX_LoadTexObj(&texObjBgL, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(-w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(x1, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(x1, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(-w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		GX_LoadTexObj(&texObjBg, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(x1, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(x2, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(x2, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(x1, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		GX_LoadTexObj(&texObjBgR, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(x2, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(x2, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		// 
		x2 = x1 + (2.f * w - 4.f * wh) * b.val;
		tx = (2.f * b.w - 4.f * b.h) * b.val / b.h * b.tex.centerSel.height / b.tex.centerSel.width;
		GX_LoadTexObj(&texObjBarL, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(-w, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(x1, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(x1, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(-w, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		GX_LoadTexObj(&texObjBar, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(x1, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(x2, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(tx, 0.f);
		GX_Position3f32(x2, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(tx, 1.f);
		GX_Position3f32(x1, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
		GX_LoadTexObj(&texObjBarR, GX_TEXMAP0);
		GX_Begin(GX_QUADS, GX_VTXFMT0, 4);
		GX_Position3f32(x2, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 0.f);
		GX_Position3f32(x2 + wh * 2.f, -h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 0.f);
		GX_Position3f32(x2 + wh * 2.f, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(1.f, 1.f);
		GX_Position3f32(x2, h, 0.f);
		GX_Color4u8(0xFF, 0xFF, 0xFF, alpha);
		GX_TexCoord2f32(0.f, 1.f);
		GX_End();
	}
}

void CButtonsMgr::draw(void)
{
	if (m_elts.empty()) return;
	GX_SetNumChans(1);
	GX_ClearVtxDesc();
	GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
	GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
	GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
	GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
	GX_SetNumTexGens(1);
	GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);
	GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
	GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
	GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
	GX_SetAlphaUpdate(GX_TRUE);
	GX_SetCullMode(GX_CULL_NONE);
	GX_SetZMode(GX_DISABLE, GX_LEQUAL, GX_TRUE);

	/* the spinner the d-pad is on */
	const SButton *spin = m_mouse ? NULL : _spinnerOf(m_selected[0]);
	for(s32 i = 0; i < (s32)m_elts.size(); ++i)
	{
		SButton *btn = NULL;
		SLabel *lbl = NULL;
		SProgressBar *prg = NULL;
		SElement &e = *m_elts[i];
		const float ownX = e.scaleX, ownY = e.scaleY, ownPos = e.pos.x;
		const float growth = _spinnerGrowth(e);
		if(growth > 1.f)// around its middle
		{
			const float middle = m_elts[e.spinValue]->pos.x;
			e.scaleX = growth;
			e.scaleY = growth;
			e.pos.x = middle + (ownPos - middle) * growth;
		}
		switch(e.t)
		{
			case GUIELT_BUTTON:
			{
				btn = (SButton*)m_elts[i];
				bool drawSelected = btn->highlighted || (spin != NULL && (i == spin->spinMinus || i == spin->spinPlus));
				for(int chan = WPAD_MAX_WIIMOTES-1; chan >= 0; chan--)
				{
					if (i == m_selected[chan])
					{
						drawSelected = true;
						break;
					}
				}

				_drawBtn(*btn, drawSelected, false);
				if (btn->click > 0.f)
					_drawBtn(*btn, true, true);
				break;
			}
			case GUIELT_LABEL:
			{
				lbl = (SLabel*)m_elts[i];
				_drawLbl(*lbl, spin != NULL && i == spin->spinValue);
				break;
			}
			case CButtonsMgr::GUIELT_PROGRESS:
			{
				prg = (SProgressBar*)m_elts[i];
				_drawPBar(*prg);
				break;
			}
		}
		e.scaleX = ownX;
		e.scaleY = ownY;
		e.pos.x = ownPos;
	}
}
