/*
 * Wii Remote pointer (IR) re-initialisation.
 *
 * Without an attachment, a remote's IR camera is configured by libogc in one
 * quick burst right after connecting. The documented init sequence ends with a
 * second write of 0x08 to 0xB00030, which libogc skips. If the camera hasn't
 * come up when the first status report arrives, IR is never retried. With an
 * attachment (Nunchuk, MotionPlus, ...) libogc rewrites the IR mode register
 * later, once the attachment handshake finishes, and the pointer works.
 *
 * This re-applies the same IR configuration once, about a second after IR is
 * first set up. It only writes the values libogc already intended to the
 * remote's own camera registers (volatile, reset when the remote powers off).
 * Nothing on the console is written.
 */
#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/machine/processor.h>
#include <wiiuse/wpad.h>

#include "sys.h"

/* from libogc 2.4.0 wiiuse_internal.h (not installed) */
#define WM_STATE_HANDSHAKE_COMPLETE	0x000008
#define WM_STATE_IR					0x000400
#define WM_STATE_WIIU_PRO			0x080000
#define WM_REG_IR					0x04B00030

#define IR_REFRESH_DELAY_MS		1000
#define IR_REFRESH_MAX_TRIES	2

extern void __real_wiiuse_set_ir(struct wiimote_t *wm, int status);
extern void wiiuse_set_ir_mode(struct wiimote_t *wm);

static struct wiimote_t *ir_wm[WPAD_MAX_WIIMOTES];
static u64 ir_time[WPAD_MAX_WIIMOTES];
static u8 ir_pending[WPAD_MAX_WIIMOTES];
static u8 ir_tries[WPAD_MAX_WIIMOTES];

/* Called by libogc (WPAD and the wiiuse status handler) via -Wl,--wrap */
void __wrap_wiiuse_set_ir(struct wiimote_t *wm, int status)
{
	int full_init = (wm != NULL && status
		&& (wm->state & WM_STATE_HANDSHAKE_COMPLETE)
		&& !(wm->state & (WM_STATE_IR | WM_STATE_WIIU_PRO)));

	__real_wiiuse_set_ir(wm, status);

	if(full_init && wm->unid >= 0 && wm->unid < WPAD_MAX_WIIMOTES)
	{
		ir_wm[wm->unid] = wm;
		ir_time[wm->unid] = gettime();
		ir_pending[wm->unid] = 1;
	}
}

void Sys_ResetWiimoteIR(void)
{
	u32 level;
	int chan;

	_CPU_ISR_Disable(level);
	for(chan = 0; chan < WPAD_MAX_WIIMOTES; chan++)
	{
		ir_wm[chan] = NULL;
		ir_pending[chan] = 0;
		ir_tries[chan] = 0;
	}
	_CPU_ISR_Restore(level);
}

/* Call from the main loop after WPAD_ScanPads() */
void Sys_RefreshWiimoteIR(void)
{
	u32 level, type;
	int chan;
	u8 val;

	for(chan = 0; chan < WPAD_MAX_WIIMOTES; chan++)
	{
		if(WPAD_Probe(chan, &type) != WPAD_ERR_NONE)
		{
			/* disconnected: allow a fresh refresh on the next connection */
			ir_pending[chan] = 0;
			ir_tries[chan] = 0;
			continue;
		}
		if(!ir_pending[chan] || ir_tries[chan] >= IR_REFRESH_MAX_TRIES)
			continue;
		if(ticks_to_millisecs(diff_ticks(ir_time[chan], gettime())) < IR_REFRESH_DELAY_MS)
			continue;

		_CPU_ISR_Disable(level);
		struct wiimote_t *wm = ir_wm[chan];
		ir_pending[chan] = 0;
		if(wm != NULL && wm->unid == chan && (wm->state & WM_STATE_HANDSHAKE_COMPLETE)
			&& !(wm->state & WM_STATE_WIIU_PRO))
		{
			ir_tries[chan]++;
			if(wm->state & WM_STATE_IR)
			{
				/* camera is on: rewrite the mode register, then the final step of the init sequence */
				wiiuse_set_ir_mode(wm);
				val = 0x08;
				wiiuse_write_data(wm, WM_REG_IR, &val, 1, NULL);
			}
			else /* camera never reported as enabled: run the whole init again */
				__wrap_wiiuse_set_ir(wm, 1);
		}
		_CPU_ISR_Restore(level);
	}
}
