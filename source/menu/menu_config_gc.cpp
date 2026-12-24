
#include "menu.hpp"


s16 m_configGCLblTitle;
s16 m_configGCBtnBack;
s16 m_configGCLblUser[4];

template <class T> static inline T loopNum(T i, T s)
{
	return (i + s) % s;
}

void CMenu::_hideConfigGC(bool instant)
{
	m_btnMgr.hide(m_configGCLblTitle, instant);
	m_btnMgr.hide(m_configGCBtnBack, instant);
	for(u8 i = 0; i < ARRAY_SIZE(m_configGCLblUser); ++i)
		if(m_configGCLblUser[i] != -1)
			m_btnMgr.hide(m_configGCLblUser[i], instant);
	_hideConfigButtons(instant);
}

void CMenu::_showConfigGC(void)
{
	_setBg("CONFIGGC/BG");
	m_btnMgr.show(m_configGCLblTitle);
	m_btnMgr.show(m_configGCBtnBack);
	for(u8 i = 0; i < ARRAY_SIZE(m_configGCLblUser); ++i)
		if(m_configGCLblUser[i] != -1)
			m_btnMgr.show(m_configGCLblUser[i]);

	_hideConfigButtons(true);

	int i;
	m_btnMgr.setText(m_configLbl1, _t("cfgb5", L"Video mode"));
	m_btnMgr.setText(m_configLbl2, _t("cfgb6", L"Game language"));
	m_btnMgr.setText(m_configLbl3, _t("cfgb2", L"Game loader"));
	m_btnMgr.setText(m_configLbl4, _t("cfgb11", L"Nintendont Emu Memcard"));
	m_btnMgr.show(m_configLbl1);
	m_btnMgr.show(m_configLbl2);
	m_btnMgr.show(m_configLbl3);
	m_btnMgr.show(m_configLbl4);
	
	i = min(max(0, m_cfg.getInt(GC_DOMAIN, "video_mode", 0)), (int)ARRAY_SIZE(CMenu::_GlobalGCvideoModes) - 1);
	m_btnMgr.setText(m_configLbl1Val, _t(CMenu::_GlobalGCvideoModes[i].id, CMenu::_GlobalGCvideoModes[i].text));
	
	i = min(max(0, m_cfg.getInt(GC_DOMAIN, "game_language", 0)), (int)ARRAY_SIZE(CMenu::_GlobalGClanguages) - 1);
	m_btnMgr.setText(m_configLbl2Val, _t(CMenu::_GlobalGClanguages[i].id, CMenu::_GlobalGClanguages[i].text));

	i = min(max(0, m_cfg.getInt(GC_DOMAIN, "default_loader", 2)), (int)ARRAY_SIZE(CMenu::_GlobalGCLoaders) - 1);
	m_btnMgr.setText(m_configLbl3Val, _t(CMenu::_GlobalGCLoaders[i].id, CMenu::_GlobalGCLoaders[i].text));

	// minus 2 and [i + 1] because there is no global array that does not include 'default'
	i = min(max(0, m_cfg.getInt(GC_DOMAIN, "emu_memcard", 1)), (int)ARRAY_SIZE(CMenu::_NinEmuCard) - 2);
	m_btnMgr.setText(m_configLbl4Val, _t(CMenu::_NinEmuCard[i + 1].id, CMenu::_NinEmuCard[i + 1].text));
	
	m_btnMgr.show(m_configLbl1Val);
	m_btnMgr.show(m_configBtn1M);
	m_btnMgr.show(m_configBtn1P);
	m_btnMgr.show(m_configLbl2Val);
	m_btnMgr.show(m_configBtn2M);
	m_btnMgr.show(m_configBtn2P);
	m_btnMgr.show(m_configLbl3Val);
	m_btnMgr.show(m_configBtn3M);
	m_btnMgr.show(m_configBtn3P);
	m_btnMgr.show(m_configLbl4Val);
	m_btnMgr.show(m_configBtn4M);
	m_btnMgr.show(m_configBtn4P);
}

void CMenu::_configGC(void)
{
	int i;
	SetupInput();
	_showConfigGC();
	while(!m_exit)
	{
		_mainLoopCommon();
		if(BTN_B_PRESSED)
			{
				_shortcutClick();
				break;
			}
		else if(BTN_HOME_PRESSED)// the Home menu on top of this one
		{
			_shortcutClick();
			_hideConfigGC();
			if(_homeFromMenu())
				break;
			_showConfigGC();
		}
		else if(BTN_UP_PRESSED)
			m_btnMgr.up();
		else if(BTN_DOWN_PRESSED)
			m_btnMgr.down();
		else if(BTN_A_PRESSED)
		{
			if(m_btnMgr.selected(m_configGCBtnBack))
				break;
			if(m_btnMgr.selected(m_configBtn2P) || m_btnMgr.selected(m_configBtn2M))
			{
				s8 direction = m_btnMgr.selected(m_configBtn2P) ? 1 : -1;
				i = loopNum(m_cfg.getInt(GC_DOMAIN, "game_language", 0) + direction, (int)ARRAY_SIZE(CMenu::_GlobalGClanguages));
				m_cfg.setInt(GC_DOMAIN, "game_language", i);
				m_btnMgr.setText(m_configLbl2Val, _t(CMenu::_GlobalGClanguages[i].id, CMenu::_GlobalGClanguages[i].text));
			}
			else if(m_btnMgr.selected(m_configBtn1P) || m_btnMgr.selected(m_configBtn1M))
			{
				s8 direction = m_btnMgr.selected(m_configBtn1P) ? 1 : -1;
				i = loopNum(m_cfg.getInt(GC_DOMAIN, "video_mode", 0) + direction, (int)ARRAY_SIZE(CMenu::_GlobalGCvideoModes));
				m_cfg.setInt(GC_DOMAIN, "video_mode", i);
				m_btnMgr.setText(m_configLbl1Val, _t(CMenu::_GlobalGCvideoModes[i].id, CMenu::_GlobalGCvideoModes[i].text));
			}
			else if(m_btnMgr.selected(m_configBtn3P) || m_btnMgr.selected(m_configBtn3M))
			{
				s8 direction = m_btnMgr.selected(m_configBtn3P) ? 1 : -1;
				i = loopNum(m_cfg.getInt(GC_DOMAIN, "default_loader", 1) + direction, (int)ARRAY_SIZE(CMenu::_GlobalGCLoaders));
				m_cfg.setInt(GC_DOMAIN, "default_loader", i);
				m_btnMgr.setText(m_configLbl3Val, _t(CMenu::_GlobalGCLoaders[i].id, CMenu::_GlobalGCLoaders[i].text));
			}
			else if(m_btnMgr.selected(m_configBtn4P) || m_btnMgr.selected(m_configBtn4M))
			{
				s8 direction = m_btnMgr.selected(m_configBtn4P) ? 1 : -1;
				i = loopNum(m_cfg.getInt(GC_DOMAIN, "emu_memcard", 1) + direction, (int)ARRAY_SIZE(CMenu::_NinEmuCard) - 1);
				m_cfg.setInt(GC_DOMAIN, "emu_memcard", i);
				m_btnMgr.setText(m_configLbl4Val, _t(CMenu::_NinEmuCard[i + 1].id, CMenu::_NinEmuCard[i + 1].text));
			}
		}
	}
	_hideConfigGC();
}

void CMenu::_initConfigGCMenu(void)
{

	_addUserLabels(m_configGCLblUser, ARRAY_SIZE(m_configGCLblUser), "CONFIGGC");
	m_configGCLblTitle = _addLabel("CONFIGGC/TITLE", theme.titleFont, L"", 0, 10, 640, 60, theme.titleFontColor, FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE);
	m_configGCBtnBack = _addButton("CONFIGGC/BACK_BTN", theme.btnFont, L"", 420, 400, 200, 48, theme.btnFontColor);

	_setHideAnim(m_configGCLblTitle, "CONFIGGC/TITLE", 0, 0, -2.f, 0.f);
	_setHideAnim(m_configGCBtnBack, "CONFIGGC/BACK_BTN", 0, 0, 1.f, -1.f);

	_hideConfigGC(true);
	_textConfigGC();
}

void CMenu::_textConfigGC(void)
{
	m_btnMgr.setText(m_configGCLblTitle, _t("cfgb8", L"GC Default Settings"));
	m_btnMgr.setText(m_configGCBtnBack, _t("cfg10", L"Back"));
}
