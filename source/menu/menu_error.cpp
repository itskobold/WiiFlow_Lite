
#include "menu.hpp"

s16 m_errorLblMessage;
s16 m_errorLblIcon;
s16 m_errorLblUser[4];
/* the welcome message's page number and controls, small, on the bottom edge of its panel */
s16 m_welcomeLblPage;
s16 m_welcomeLblHint;

void CMenu::_hideError(bool instant)
{
	m_btnMgr.hide(m_errorLblIcon, instant);
	m_btnMgr.hide(m_errorLblMessage, instant);
	m_btnMgr.hide(m_welcomeLblPage, instant);
	m_btnMgr.hide(m_welcomeLblHint, instant);
	for(u8 i = 0; i < ARRAY_SIZE(m_errorLblUser); ++i)
		if(m_errorLblUser[i] != -1)
			m_btnMgr.hide(m_errorLblUser[i], instant);
}

void CMenu::_showError(void)
{
	_setBg("ERROR/BG");
	m_btnMgr.show(m_errorLblMessage);
	m_btnMgr.show(m_errorLblIcon);
	for(u8 i = 0; i < ARRAY_SIZE(m_errorLblUser); ++i)
		if(m_errorLblUser[i] != -1)
			m_btnMgr.show(m_errorLblUser[i]);
}

void CMenu::_error(const wstringEx &msg)
{
	SetupInput();
	_hideAbout();
	_hideCode();
	_hideConfigMain();
	_hideConfigGCGame();
	_hideDownload();
	_hideExitTo();
	_hideGame();
	_hideMain();
	_hideWBFS();
	_hideCFTheme();
	_hideConfigGame();
	_hideWaitMessage();
	m_btnMgr.setText(m_errorLblMessage, msg);
	_showError();

	gprintf("error msg: %s\n", msg.toUTF8().c_str());
	do
	{
		_mainLoopCommon();
	} while (!m_exit && !BTN_B_PRESSED && !BTN_A_PRESSED && !BTN_HOME_PRESSED);
	if(!m_exit)
		_shortcutClick();// the message closed
	_hideError(false);
}

void CMenu::_initErrorMenu()
{
	_addUserLabels(m_errorLblUser, ARRAY_SIZE(m_errorLblUser), "ERROR");
	m_errorLblMessage = _addLabel("ERROR/MESSAGE", theme.lblFont, L"", 112, 20, 500, 440, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	m_errorLblIcon = _addLabel("ERROR/ICON", theme.lblFont, L"", 40, 200, 64, 64, theme.lblFontColor, 0, _img("error.png"));
	SFont small = theme.lblFont;// this size, unless the theme has its own
	small.fSize = 15;
	small.lineSpacing = 18;
	m_welcomeLblPage = _addLabel("WELCOME/PAGE", small, L"", 40, 425, 180, 20, theme.lblFontColor, FTGX_JUSTIFY_LEFT | FTGX_ALIGN_MIDDLE);
	m_welcomeLblHint = _addLabel("WELCOME/HINT", small, L"", 230, 425, 370, 20, theme.lblFontColor, FTGX_JUSTIFY_RIGHT | FTGX_ALIGN_MIDDLE);
	// 
	_setHideAnim(m_welcomeLblPage, "WELCOME/PAGE", 0, 0, 0.f, 0.f);
	_setHideAnim(m_welcomeLblHint, "WELCOME/HINT", 0, 0, 0.f, 0.f);
	_setHideAnim(m_errorLblMessage, "ERROR/MESSAGE", 0, 0, 0.f, 0.f);
	_setHideAnim(m_errorLblIcon, "ERROR/ICON", -50, 0, 0.f, 0.f);
	// 
	_hideError(true);
	_textError();
}

void CMenu::_textError(void)
{
}
