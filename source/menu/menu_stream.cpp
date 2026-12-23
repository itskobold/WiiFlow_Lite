/* The Stream button (Home menu): live streams from the computer that runs tools/stream_server,
   set in wiiflow_lite.ini as [STREAM] server=. They play inside WiiFlow (stream/StreamPlayer.hpp),
   with the music and the soundscape going on. */
#include <network.h>
#include <ogc/lwp_watchdog.h>

#include "menu.hpp"
#include "stream/StreamPlayer.hpp"

#define STREAM_TRIES	3		// failed in a row: say why
#define STREAM_WAIT_MS	25000	// the longest wait for the first picture
#define STREAM_TITLE_MS	3500	// the title stays this long over the picture, then fades out
#define STREAM_CHOOSE_MS	250	// after LEFT or RIGHT: the title is there at once, the stream follows

static s16 streamLblTitle = -1;
static s16 streamLblShadow = -1;

extern s16 m_homeBtnStream;// menu_home.cpp

static int streamEntry = 0;// the stream shown last
static bool streamNetAvailable = false;// a connection is set up in the Wii's settings

bool CMenu::_streamsSet(void)
{
	return !m_cfg.getString("STREAM", "server", "").empty();
}

/* In the stream player's own thread: brings the network up, and leaves it up for all of WiiFlow */
bool CMenu::_streamNetwork(void *obj)
{
	CMenu *m = (CMenu *)obj;
	if(networkInit)
		return true;
	if(!streamNetAvailable)
		return false;
	m->m_thrdNetwork = true;// _initNetwork waits for this one
	s32 ret = net_init();
	_networkComplete(ret, m);
	return networkInit;
}

/* Stays connected from here on, so a stream can start at once */
void CMenu::_startStreams(void)
{
	if(!_streamsSet() || isWiiVC)
		return;
	streamNetAvailable = networkInit || _isNetworkAvailable();
	StreamPlayer.Start(m_cfg.getString("STREAM", "server", "").c_str(), m_vid.wide(), _streamNetwork, this);
}

/* The Home menu opens: get the first pictures now, before the button is pressed */
void CMenu::_prepareStream(void)
{
	if(!_streamsSet())
		return;
	_startStreams();// again, if a change of IOS ended it
	StreamPlayer.Open(streamEntry);
}

void CMenu::_streamError(void)
{
	StreamError error = StreamPlayer.Error();
	StreamPlayer.Close();
	_hideHome(true);
	if(error == STREAM_NO_NETWORK)
		_error(_t("stream2", L"The Wii can't connect to the network."));
	else if(error == STREAM_NO_SERVER)
		_error(_t("stream3", L"The stream server doesn't answer. Is it running on the computer?"));
	else if(error == STREAM_BAD_VIDEO)
		_error(_t("stream4", L"This video can't be shown."));
	else if(error == STREAM_NO_MEMORY)
		_error(_t("stream6", L"There isn't enough free memory for the stream."));
	else
		_error(_t("stream5", L"The stream didn't start. Try again later."));
}

/* Until the first pictures are there, with the Home menu still on screen. false: not to be played */
bool CMenu::_waitForStream(void)
{
	if(!StreamPlayer.IsOpen() && !StreamPlayer.Open(streamEntry))
	{
		_streamError();
		return false;
	}
	StreamPlayer.ClearFailures();
	if(!StreamPlayer.IsReady())
		_showHome();// something to look at, when coming from one of its submenus
	u64 start = gettime();
	bool told = false;
	while(!m_exit && !StreamPlayer.IsReady())
	{
		u32 waited = ticks_to_millisecs(gettime() - start);
		if(!told && waited > 300)
		{
			told = true;
			m_btnMgr.setText(m_homeBtnStream, _t("home17", L"Wait..."));
		}
		_mainLoopCommon();
		if(BTN_B_PRESSED || BTN_HOME_PRESSED)
			break;
		if(StreamPlayer.Failures() >= STREAM_TRIES || waited > STREAM_WAIT_MS || StreamPlayer.Error() == STREAM_BAD_VIDEO)
		{
			_streamError();
			break;
		}
	}
	if(told)
		m_btnMgr.setText(m_homeBtnStream, _t("home16", L"Stream"));
	return !m_exit && StreamPlayer.IsReady();
}

/* the title, over a dark copy of itself: it has to be readable on any picture */
void CMenu::_initStreamMenu(void)
{
	const s16 style = FTGX_JUSTIFY_CENTER | FTGX_ALIGN_MIDDLE;
	streamLblShadow = m_btnMgr.addLabel(theme.titleFont, L"", 2, 22, 640, 60, CColor(0, 0, 0, 0xFF), style);
	streamLblTitle = m_btnMgr.addLabel(theme.titleFont, L"", 0, 20, 640, 60, CColor(0xFF, 0xFF, 0xFF, 0xFF), style);
	_hideStreamTitle(true);
}

void CMenu::_hideStreamTitle(bool instant)
{
	/* it fades where it is */
	m_btnMgr.hide(streamLblShadow, 0, 0, 1.f, 1.f, instant);
	m_btnMgr.hide(streamLblTitle, 0, 0, 1.f, 1.f, instant);
}

void CMenu::_showStreamTitle(int entry)
{
	wstringEx title;
	title.fromUTF8(StreamPlayer.Name(entry));
	m_btnMgr.setText(streamLblShadow, title);
	m_btnMgr.setText(streamLblTitle, title);
	m_btnMgr.show(streamLblShadow);
	m_btnMgr.show(streamLblTitle);
}

/* Plays the stream over the whole screen. back: goes on with the one HOME left */
CMenu::StreamEnd CMenu::_playStream(bool back)
{
	bool resumed = back && StreamPlayer.IsOpen();
	if(!_waitForStream())
	{
		StreamPlayer.Close();
		return STREAM_FAILED;
	}
	_hideHome(true);
	m_btnMgr.hide(m_mainLblCurMusic, true);// a song's title has the same place

	const int hz = m_vid.vid_50hz() ? 50 : 60;
	StreamEnd end = STREAM_HOME;
	u64 lastPicture = gettime();
	int chosen = StreamPlayer.Entry();
	u64 chosenTime = 0;// 0: the chosen stream is the open one
	u64 titleTime = 0;// since when the title is over the picture
	bool titleShown = !resumed;
	if(titleShown)
		_showStreamTitle(chosen);
	while(!Sys_Exiting())// POWER and RESET: _mainLoopCommon sees to them, in the Home menu
	{
		m_vid.prepare();
		m_vid.setup2DProjection(false, true);
		ScanInput();// it draws the pointers, which the picture then covers
		if(BTN_B_PRESSED)
		{
			_shortcutClick();
			end = STREAM_CLOSED;
			break;
		}
		if(BTN_HOME_PRESSED)
		{
			_shortcutClick();
			break;
		}
		if(StreamPlayer.Count() > 1 && (BTN_LEFT_PRESSED || BTN_RIGHT_PRESSED))
		{
			int count = StreamPlayer.Count();
			chosen = (chosen + (BTN_LEFT_PRESSED ? count - 1 : 1)) % count;
			chosenTime = gettime();
			titleTime = 0;
			titleShown = true;
			_showStreamTitle(chosen);
		}
		if(chosenTime != 0 && ticks_to_millisecs(gettime() - chosenTime) > STREAM_CHOOSE_MS)
		{
			chosenTime = 0;
			if(chosen != StreamPlayer.Entry())
			{
				StreamPlayer.Switch(chosen);
				lastPicture = gettime();
			}
		}
		if(StreamPlayer.Draw(hz))
		{
			lastPicture = gettime();
			if(titleShown && titleTime == 0 && chosenTime == 0)
			{
				titleTime = lastPicture;
				_showStreamTitle(StreamPlayer.Entry());// known by now, if it wasn't
			}
		}
		else
		{
			DrawRectangle(0.f, 0.f, 640.f, 480.f, (GXColor) {0, 0, 0, 0xFF});
			if(ticks_to_millisecs(gettime() - lastPicture) > STREAM_WAIT_MS)
				end = STREAM_FAILED;
		}
		if(titleShown && titleTime != 0 && ticks_to_millisecs(gettime() - titleTime) > STREAM_TITLE_MS)
		{
			titleShown = false;
			_hideStreamTitle(false);
		}
		m_vid.setup2DProjection();
		m_btnMgr.tick();
		m_btnMgr.draw();
		m_vid.render();
		MusicPlayer.Tick(m_gameSound.IsPlaying());
		if(end == STREAM_FAILED || !StreamPlayer.IsOpen() || StreamPlayer.Failures() >= STREAM_TRIES * 2)
		{
			end = STREAM_FAILED;
			break;
		}
	}
	_hideStreamTitle(true);
	streamEntry = StreamPlayer.Entry();
	if(end == STREAM_FAILED)
		_streamError();
	else if(end == STREAM_CLOSED)
		StreamPlayer.Close();
	return end;
}
