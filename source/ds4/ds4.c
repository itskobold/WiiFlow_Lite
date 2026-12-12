/*
 * DualShock 4 support over Bluetooth. See ds4.h for the button mapping.
 *
 * The controllers are paired with ds4pair, which sets each DS4's host address
 * to the Wii's, gives it an all-zero link key, and lists the controller in
 * /shared2/sys/ds4wiibt.dat ([u32 count][6-byte MAC]..., or a bare 6-byte MAC
 * from older versions). This file only reads that list.
 *
 * libogc's Bluetooth stack (lwbt) accepts the DS4's baseband connection but
 * only opens HID channels for registered Wii Remotes. For each listed DS4 we:
 *  - listen for its SDP, HID control and HID interrupt channels. A DS4 opens
 *    SDP and waits for the host to open the HID channels (as libds4wiibt
 *    does); if it opens the HID channels itself, those are accepted instead;
 *  - answer its link key request with the all-zero key ds4pair gave it
 *    (other devices' requests are left unanswered, as before);
 *  - once both HID channels are open, set the light bar to the player colour,
 *    which also switches it to full (0x11) input reports;
 *  - copy each input report's buttons and sticks for the main thread.
 *
 * lwbt calls the callbacks below from the IPC interrupt handler on its own
 * stack, so they only update state and queue log events. The main thread
 * disables interrupts while it touches that state or calls into lwbt.
 * Input packets belong to the lower layer, which frees them after the
 * receive callback returns.
 */
#include <stdio.h>
#include <string.h>
#include <gccore.h>
#include <ogc/machine/processor.h>
#include <wiiuse/wpad.h>

#include "ds4.h"
#include "loader/fs.h"
#include "gecko/gecko.hpp"
#include "memory/mem2.hpp"
#include "lwbt/hci.h"
#include "lwbt/l2cap.h"
#include "lwbt/btpbuf.h"

#define DS4_LIST_FILE		"/shared2/sys/ds4wiibt.dat"
#define DS4_LIST_MAX		16	/* entries ds4pair keeps */

#define SDP_PSM				0x0001
#define HID_CTRL_PSM		0x0011
#define HID_INTR_PSM		0x0013

#define HIDP_DATA_INPUT		0xA1	/* HIDP DATA | input */
#define HIDP_DATA_OUTPUT	0xA2	/* HIDP DATA | output */

#define DS4_IN_LEN			9	/* LX LY RX RY buttons0 buttons1 buttons2 L2 R2 */
#define DS4_OUT_LEN			78	/* Bluetooth output report 0x11, CRC included */

struct ds4_pad
{
	/* set by DS4_Init */
	struct bd_addr addr;			/* lwbt (wire) byte order */
	u8 mac[6];						/* display order, for the log */
	bool listening;

	/* callback state */
	struct l2cap_pcb *sdp, *ctrl, *intr;	/* open channels */
	struct l2cap_pcb *ctrl_out, *intr_out;	/* our connection requests in progress */
	bool connected;					/* ctrl and intr both open */
	bool got_input;
	u8 in[DS4_IN_LEN];

	/* main thread state */
	u32 held, pressed;
	s16 lx, ly, rx, ry;
};

static struct ds4_pad pads[DS4_MAX_PADS];
static int num_pads = 0;
static bool list_loaded = false;
static bool registered = false;		/* listeners and link key handler installed */

/* Player light bar colours, as on a PS4: blue, red, green, pink. */
static const u8 player_rgb[DS4_MAX_PADS][3] = {
	{0x00, 0x00, 0x40}, {0x40, 0x00, 0x00}, {0x00, 0x40, 0x00}, {0x40, 0x00, 0x20}
};

/* ---- log events: queued from callbacks, written by the main thread ---- */

enum {
	EV_ACCEPTED, EV_ACCEPT_FAILED, EV_OUT_STARTED, EV_OUT_START_FAILED, EV_OUT_OK,
	EV_OUT_FAILED, EV_DUPLICATE, EV_CONNECTED, EV_CHANNEL_CLOSED, EV_LINK_KEY,
	EV_FIRST_INPUT, EV_LED_FAILED, EV_LATE_CHANNEL
};

static const char *ev_text[] = {
	"accepted channel psm 0x%x",
	"incoming channel psm 0x%x failed (state %d)",
	"opening channel psm 0x%x",
	"could not open channel psm 0x%x (err %d)",
	"opened channel psm 0x%x",
	"channel psm 0x%x refused (result 0x%x)",
	"closing duplicate channel psm 0x%x",
	"connected",
	"channel psm 0x%x closed",
	"answered link key request",
	"first input report 0x%02x",
	"could not set light bar (err %d)",
	"closing channel psm 0x%x opened after shutdown",
};

#define LOG_SIZE 32
static struct { u8 ev, pad; s16 a, b; } log_buf[LOG_SIZE];
static volatile u32 log_head = 0, log_tail = 0;

static void log_event(struct ds4_pad *pad, u8 ev, int a, int b)
{
	u32 n = log_head;
	if(n - log_tail >= LOG_SIZE)
		return;	/* full: drop */
	log_buf[n % LOG_SIZE].ev = ev;
	log_buf[n % LOG_SIZE].pad = pad - pads;
	log_buf[n % LOG_SIZE].a = a;
	log_buf[n % LOG_SIZE].b = b;
	log_head = n + 1;
}

static void flush_log(void)
{
	char msg[96];
	while(log_tail != log_head)
	{
		u32 level;
		_CPU_ISR_Disable(level);
		u32 i = log_tail % LOG_SIZE;
		u8 ev = log_buf[i].ev, p = log_buf[i].pad;
		int a = log_buf[i].a, b = log_buf[i].b;
		log_tail++;
		_CPU_ISR_Restore(level);

		snprintf(msg, sizeof(msg), ev_text[ev], a, b);
		gprintf("DS4 %d (%02X:%02X:%02X:%02X:%02X:%02X): %s\n", p + 1,
			pads[p].mac[0], pads[p].mac[1], pads[p].mac[2],
			pads[p].mac[3], pads[p].mac[4], pads[p].mac[5], msg);
	}
}

/* ---- output report (light bar) ---- */

static u32 crc32_le(u32 crc, const u8 *buf, int len)
{
	crc = ~crc;
	while(len--)
	{
		crc ^= *buf++;
		for(int k = 0; k < 8; k++)
			crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
	}
	return ~crc;
}

/* Bluetooth output report 0x11 on the interrupt channel, as Linux hid-playstation
 * sends it: HID + CRC32 flags, motors/LED/blink valid, CRC over 0xA2 + 74 bytes. */
static err_t send_light_bar(struct ds4_pad *pad)
{
	u8 rep[DS4_OUT_LEN];
	const u8 *rgb = player_rgb[pad - pads];
	struct pbuf *p;
	err_t err;

	memset(rep, 0, sizeof(rep));
	rep[0] = 0x11;
	rep[1] = 0xC0;			/* HID | CRC32 */
	rep[3] = 0x07;			/* motor, LED and blink fields valid */
	rep[8] = rgb[0];		/* rep[6], rep[7]: motors off */
	rep[9] = rgb[1];
	rep[10] = rgb[2];		/* rep[11], rep[12]: no blinking */
	const u8 hdr = HIDP_DATA_OUTPUT;
	u32 crc = crc32_le(crc32_le(0, &hdr, 1), rep, DS4_OUT_LEN - 4);
	rep[74] = crc;
	rep[75] = crc >> 8;
	rep[76] = crc >> 16;
	rep[77] = crc >> 24;

	if(pad->intr == NULL)
		return ERR_CONN;
	if((p = btpbuf_alloc(PBUF_RAW, 1 + DS4_OUT_LEN, PBUF_RAM)) == NULL)
		return ERR_MEM;
	((u8 *)p->payload)[0] = HIDP_DATA_OUTPUT;
	memcpy((u8 *)p->payload + 1, rep, DS4_OUT_LEN);
	err = l2ca_datawrite(pad->intr, p);
	btpbuf_free(p);
	return err;
}

/* ---- lwbt callbacks (interrupt context) ---- */

static err_t channel_closed_ind(void *arg, struct l2cap_pcb *pcb, err_t err);
static err_t channel_closed_cfm(void *arg, struct l2cap_pcb *pcb);
static err_t input_received(void *arg, struct l2cap_pcb *pcb, struct pbuf *p, err_t err);
static err_t out_connected(void *arg, struct l2cap_pcb *pcb, u16_t result, u16_t status);

/* Forget pcb wherever this pad refers to it. */
static void forget(struct ds4_pad *pad, struct l2cap_pcb *pcb)
{
	if(pad->sdp == pcb) pad->sdp = NULL;
	if(pad->ctrl == pcb) pad->ctrl = NULL;
	if(pad->intr == pcb) pad->intr = NULL;
	if(pad->ctrl_out == pcb) pad->ctrl_out = NULL;
	if(pad->intr_out == pcb) pad->intr_out = NULL;
	if(pad->ctrl == NULL || pad->intr == NULL)
	{
		pad->connected = false;
		pad->got_input = false;
	}
}

/* Disconnect an extra channel; channel_closed_cfm closes it when the DS4 replies. */
static void drop_channel(struct ds4_pad *pad, struct l2cap_pcb *pcb)
{
	log_event(pad, EV_DUPLICATE, l2cap_psm(pcb), 0);
	if(l2ca_disconnect_req(pcb, channel_closed_cfm) != ERR_OK)
		l2cap_close(pcb);
}

static void check_connected(struct ds4_pad *pad)
{
	if(pad->connected || pad->ctrl == NULL || pad->intr == NULL)
		return;
	pad->connected = true;
	pad->got_input = false;
	log_event(pad, EV_CONNECTED, 0, 0);
	err_t err = send_light_bar(pad);
	if(err != ERR_OK)
		log_event(pad, EV_LED_FAILED, err, 0);
}

static void open_channel(struct ds4_pad *pad, u16 psm)
{
	struct l2cap_pcb *pcb = l2cap_new();
	if(pcb == NULL)
	{
		log_event(pad, EV_OUT_START_FAILED, psm, ERR_MEM);
		return;
	}
	l2cap_arg(pcb, pad);
	l2cap_recv(pcb, input_received);
	l2cap_disconnect_ind(pcb, channel_closed_ind);
	if(psm == HID_CTRL_PSM)
		pad->ctrl_out = pcb;
	else
		pad->intr_out = pcb;
	err_t err = l2ca_connect_req(pcb, &pad->addr, psm, 0, out_connected);
	if(err != ERR_OK)
	{
		log_event(pad, EV_OUT_START_FAILED, psm, err);
		forget(pad, pcb);
		l2cap_close(pcb);
		return;
	}
	log_event(pad, EV_OUT_STARTED, psm, 0);
}

/* A channel the DS4 opened (SDP, control or interrupt) is configured. */
static err_t channel_accepted(void *arg, struct l2cap_pcb *pcb, err_t err)
{
	struct ds4_pad *pad = (struct ds4_pad *)arg;
	if(pad == NULL || pcb == NULL)
		return ERR_OK;
	/* lwbt also reports a configuration timeout here; it disconnects that channel itself */
	if(err != ERR_OK || pcb->state != L2CAP_OPEN)
	{
		log_event(pad, EV_ACCEPT_FAILED, l2cap_psm(pcb), pcb->state);
		return ERR_OK;
	}
	l2cap_recv(pcb, input_received);
	l2cap_disconnect_ind(pcb, channel_closed_ind);
	if(!registered)
	{
		log_event(pad, EV_LATE_CHANNEL, l2cap_psm(pcb), 0);
		if(l2ca_disconnect_req(pcb, channel_closed_cfm) != ERR_OK)
			l2cap_close(pcb);
		return ERR_OK;
	}
	log_event(pad, EV_ACCEPTED, l2cap_psm(pcb), 0);

	switch(l2cap_psm(pcb))
	{
		case SDP_PSM:
			if(pad->sdp != NULL)
			{
				drop_channel(pad, pcb);
				break;
			}
			pad->sdp = pcb;
			/* the DS4 waits for us to open its HID channels */
			if(pad->ctrl == NULL && pad->ctrl_out == NULL)
				open_channel(pad, HID_CTRL_PSM);
			break;
		case HID_CTRL_PSM:
			if(pad->ctrl != NULL)
				drop_channel(pad, pcb);
			else
				pad->ctrl = pcb;
			break;
		case HID_INTR_PSM:
			if(pad->intr != NULL)
				drop_channel(pad, pcb);
			else
				pad->intr = pcb;
			break;
		default:
			drop_channel(pad, pcb);
			break;
	}
	check_connected(pad);
	return ERR_OK;
}

/* One of our connection requests finished. */
static err_t out_connected(void *arg, struct l2cap_pcb *pcb, u16_t result, u16_t status)
{
	struct ds4_pad *pad = (struct ds4_pad *)arg;
	(void)status;
	if(pad == NULL || pcb == NULL)
		return ERR_OK;
	u16 psm = l2cap_psm(pcb);
	if(pad->ctrl_out == pcb)
		pad->ctrl_out = NULL;
	if(pad->intr_out == pcb)
		pad->intr_out = NULL;

	if(result != L2CAP_CONN_SUCCESS)
	{
		log_event(pad, EV_OUT_FAILED, psm, result);
		/* a configuration timeout already sent a disconnect request; close when it's confirmed */
		if(result == L2CAP_CONN_CFG_TO)
			pcb->l2ca_disconnect_cfm = channel_closed_cfm;
		else
			l2cap_close(pcb);
		return ERR_OK;
	}
	log_event(pad, EV_OUT_OK, psm, 0);
	if(!registered)
	{
		drop_channel(pad, pcb);
		return ERR_OK;
	}
	if(psm == HID_CTRL_PSM)
	{
		if(pad->ctrl != NULL)
			drop_channel(pad, pcb);
		else
		{
			pad->ctrl = pcb;
			if(pad->intr == NULL && pad->intr_out == NULL)
				open_channel(pad, HID_INTR_PSM);
		}
	}
	else
	{
		if(pad->intr != NULL)
			drop_channel(pad, pcb);
		else
			pad->intr = pcb;
	}
	check_connected(pad);
	return ERR_OK;
}

/* The DS4 closed a channel, or the link dropped: close it on our side too. */
static err_t channel_closed_ind(void *arg, struct l2cap_pcb *pcb, err_t err)
{
	struct ds4_pad *pad = (struct ds4_pad *)arg;
	(void)err;
	if(pcb == NULL)
		return ERR_OK;
	if(pad != NULL)
	{
		log_event(pad, EV_CHANNEL_CLOSED, l2cap_psm(pcb), 0);
		forget(pad, pcb);
	}
	l2cap_close(pcb);
	return ERR_OK;
}

/* The DS4 confirmed a disconnect we asked for. */
static err_t channel_closed_cfm(void *arg, struct l2cap_pcb *pcb)
{
	return channel_closed_ind(arg, pcb, ERR_OK);
}

static err_t input_received(void *arg, struct l2cap_pcb *pcb, struct pbuf *p, err_t err)
{
	struct ds4_pad *pad = (struct ds4_pad *)arg;
	if(pad == NULL || pcb == NULL || p == NULL || err != ERR_OK)
		return ERR_OK;
	if(pcb != pad->intr || !pad->connected)
		return ERR_OK;	/* only the interrupt channel carries input */

	const u8 *d = p->payload;
	u16 len = p->len;
	const u8 *in = NULL;
	if(len >= 2 && d[0] == HIDP_DATA_INPUT)
	{
		if(d[1] == 0x11 && len >= 4 + DS4_IN_LEN)		/* full report */
			in = d + 4;
		else if(d[1] == 0x01 && len >= 2 + DS4_IN_LEN)	/* reduced report */
			in = d + 2;
	}
	if(in == NULL)
		return ERR_OK;
	if(!pad->got_input)
		log_event(pad, EV_FIRST_INPUT, d[1], 0);
	memcpy(pad->in, in, DS4_IN_LEN);
	pad->got_input = true;
	return ERR_OK;
}

static err_t link_key_requested(void *arg, struct bd_addr *bdaddr)
{
	static u8 zero_key[16];
	(void)arg;
	for(int i = 0; i < num_pads; i++)
	{
		if(bd_addr_cmp(&pads[i].addr, bdaddr))
		{
			log_event(&pads[i], EV_LINK_KEY, 0, 0);
			return hci_link_key_req_reply(bdaddr, zero_key);
		}
	}
	return ERR_OK;	/* not a DS4: unanswered, as without DS4 support */
}

/* ---- main thread ---- */

static void load_list(void)
{
	u32 size = 0, count;
	const u8 *mac;
	u8 *buf;

	if(list_loaded)
		return;
	buf = ISFS_GetFile(DS4_LIST_FILE, &size, -1);
	if(buf == NULL)
	{
		gprintf("DS4: no paired controllers (%s not found)\n", DS4_LIST_FILE);
		return;
	}
	list_loaded = true;
	if(size == 6)	/* older ds4pair: one bare MAC */
	{
		count = 1;
		mac = buf;
	}
	else
	{
		count = size >= 4 ? (u32)buf[0] << 24 | buf[1] << 16 | buf[2] << 8 | buf[3] : 0;
		mac = buf + 4;
		if(size < 4 || count > DS4_LIST_MAX || 4 + 6 * count > size)
		{
			gprintf("DS4: %s is not a valid controller list (%lu bytes)\n", DS4_LIST_FILE, (unsigned long)size);
			count = 0;
		}
	}
	if(count > DS4_MAX_PADS)
		count = DS4_MAX_PADS;
	for(u32 i = 0; i < count; i++, mac += 6)
	{
		memcpy(pads[i].mac, mac, 6);
		BD_ADDR(&pads[i].addr, mac[5], mac[4], mac[3], mac[2], mac[1], mac[0]);
	}
	num_pads = count;
	MEM2_free(buf);
	gprintf("DS4: %d paired controller(s) listed\n", num_pads);
}

static bool listen_on(struct ds4_pad *pad, u16 psm)
{
	struct l2cap_pcb *pcb = l2cap_new();
	if(pcb == NULL)
		return false;
	l2cap_arg(pcb, pad);
	/* l2cap_connect_ind() frees pcb when it succeeds */
	if(l2cap_connect_ind(pcb, &pad->addr, psm, channel_accepted) != ERR_OK)
	{
		l2cap_close(pcb);
		return false;
	}
	return true;
}

static void reset_pad(struct ds4_pad *pad)
{
	pad->sdp = pad->ctrl = pad->intr = pad->ctrl_out = pad->intr_out = NULL;
	pad->connected = pad->got_input = false;
	pad->held = pad->pressed = 0;
	pad->lx = pad->ly = pad->rx = pad->ry = 0;
}

void DS4_Init(void)
{
	u32 level;

	if(registered)
		return;
	/* WPAD_Init() doesn't start Bluetooth when no Wii Remote is registered */
	if(WPAD_GetStatus() == WPAD_STATE_DISABLED)
		return;
	load_list();
	if(num_pads == 0)
		return;

	_CPU_ISR_Disable(level);
	for(int i = 0; i < num_pads; i++)
	{
		reset_pad(&pads[i]);
		/* listeners stay registered until libogc resets Bluetooth (WPAD_Init) */
		pads[i].listening = listen_on(&pads[i], SDP_PSM) && listen_on(&pads[i], HID_CTRL_PSM)
			&& listen_on(&pads[i], HID_INTR_PSM);
	}
	hci_link_key_req(link_key_requested);
	registered = true;
	_CPU_ISR_Restore(level);

	for(int i = 0; i < num_pads; i++)
		if(!pads[i].listening)
			gprintf("DS4 %d: could not listen for it (Bluetooth connection slots full)\n", i + 1);
}

void DS4_Shutdown(void)
{
	u32 level;

	if(!registered)
		return;
	_CPU_ISR_Disable(level);
	registered = false;
	hci_link_key_req(NULL);
	for(int i = 0; i < num_pads; i++)
	{
		struct ds4_pad *pad = &pads[i];
		if(pad->sdp || pad->ctrl || pad->intr)
		{
			/* drop the link; lwbt then calls channel_closed_ind for each channel */
			hci_cmd_complete(NULL);
			hci_disconnect(&pad->addr, HCI_OTHER_END_TERMINATED_CONN_ABOUT_TO_POWER_OFF);
		}
		pad->connected = pad->got_input = false;
		pad->held = pad->pressed = 0;
		pad->lx = pad->ly = pad->rx = pad->ry = 0;
	}
	_CPU_ISR_Restore(level);
	flush_log();
}

static u32 map_buttons(const u8 *in)
{
	static const u32 hat[8] = {
		WPAD_CLASSIC_BUTTON_UP, WPAD_CLASSIC_BUTTON_UP | WPAD_CLASSIC_BUTTON_RIGHT,
		WPAD_CLASSIC_BUTTON_RIGHT, WPAD_CLASSIC_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_RIGHT,
		WPAD_CLASSIC_BUTTON_DOWN, WPAD_CLASSIC_BUTTON_DOWN | WPAD_CLASSIC_BUTTON_LEFT,
		WPAD_CLASSIC_BUTTON_LEFT, WPAD_CLASSIC_BUTTON_UP | WPAD_CLASSIC_BUTTON_LEFT
	};
	u32 b = 0;

	if((in[4] & 0x0F) < 8)	/* 8 = released */
		b |= hat[in[4] & 0x0F];
	if(in[4] & 0x10) b |= WPAD_CLASSIC_BUTTON_Y;		/* square */
	if(in[4] & 0x20) b |= WPAD_CLASSIC_BUTTON_B;		/* cross */
	if(in[4] & 0x40) b |= WPAD_CLASSIC_BUTTON_A;		/* circle */
	if(in[4] & 0x80) b |= WPAD_CLASSIC_BUTTON_X;		/* triangle */
	if(in[5] & 0x01) b |= WPAD_CLASSIC_BUTTON_FULL_L;	/* L1 */
	if(in[5] & 0x02) b |= WPAD_CLASSIC_BUTTON_FULL_R;	/* R1 */
	if(in[5] & 0x04) b |= WPAD_CLASSIC_BUTTON_ZL;		/* L2 */
	if(in[5] & 0x08) b |= WPAD_CLASSIC_BUTTON_ZR;		/* R2 */
	if(in[5] & 0x10) b |= WPAD_CLASSIC_BUTTON_MINUS;	/* SHARE */
	if(in[5] & 0x20) b |= WPAD_CLASSIC_BUTTON_PLUS;		/* OPTIONS */
	if(in[6] & 0x01) b |= WPAD_CLASSIC_BUTTON_HOME;		/* PS */
	return b;
}

/* 0..255 (128 = centre) to the WUPC stick scale */
static s16 stick(u8 v, bool invert)
{
	int s = ((int)v - 128) * 8;
	return invert ? -s : s;
}

void DS4_ScanPads(void)
{
	for(int i = 0; i < num_pads; i++)
	{
		struct ds4_pad *pad = &pads[i];
		u8 in[DS4_IN_LEN];
		bool live;
		u32 level;

		_CPU_ISR_Disable(level);
		live = registered && pad->connected && pad->got_input;
		memcpy(in, pad->in, DS4_IN_LEN);
		_CPU_ISR_Restore(level);

		u32 now = live ? map_buttons(in) : 0;
		pad->pressed = now & ~pad->held;
		pad->held = now;
		pad->lx = live ? stick(in[0], false) : 0;
		pad->ly = live ? stick(in[1], true) : 0;	/* DS4 Y grows downwards */
		pad->rx = live ? stick(in[2], false) : 0;
		pad->ry = live ? stick(in[3], true) : 0;
	}
	flush_log();
}

static struct ds4_pad *pad_for(int chan)
{
	return (chan >= 0 && chan < num_pads) ? &pads[chan] : NULL;
}

u32 DS4_ButtonsDown(int chan) { struct ds4_pad *p = pad_for(chan); return p ? p->pressed : 0; }
u32 DS4_ButtonsHeld(int chan) { struct ds4_pad *p = pad_for(chan); return p ? p->held : 0; }
s16 DS4_lStickX(int chan) { struct ds4_pad *p = pad_for(chan); return p ? p->lx : 0; }
s16 DS4_lStickY(int chan) { struct ds4_pad *p = pad_for(chan); return p ? p->ly : 0; }
s16 DS4_rStickX(int chan) { struct ds4_pad *p = pad_for(chan); return p ? p->rx : 0; }
s16 DS4_rStickY(int chan) { struct ds4_pad *p = pad_for(chan); return p ? p->ry : 0; }
bool DS4_Connected(int chan) { struct ds4_pad *p = pad_for(chan); return p && p->connected; }
