# Bluetooth and Wii Remotes

`source/lwbt`, `source/wiiuse` and `source/bte` are libogc's Bluetooth stack (lwbt), Wii Remote library
(wiiuse, WPAD) and their headers, from libogc commit 635e9e02 (2026-12-05). They replace the `libbte` and
`libwiiuse` of libogc 2.4.0, which WiiFlow is otherwise built with: that version can't pair a controller, so
the red SYNC buttons did nothing. libogc's licence is at the top of `source/wiiuse/wpad.c`.

What WiiFlow changed is marked "WiiFlow":

- `l2cap.c`: three NULL pointer crashes fixed (a paired DualShock 4 caused one).
- `l2cap.c`, `physbusif.c`: a packet that comes in several pieces is put together (its first piece was freed
  too early), and signals are checked against their length before they are read.
- `bte.c`, `io_wii.c`: a report longer than a Wii Remote's (a DualShock 4 that fakemote doesn't know) and a
  handshake nobody waits for are ignored. Both crashed.
- `bte.c`: the search for a controller ends after about 30 seconds; `bte_registerdeviceasync` for libwupc;
  a connection is freed once, when it has closed (freed twice, they ran out after 14).
- `io_wii.c`: `wiiuse_register`, which libwupc wraps for the Wii U Pro Controller; a connection that
  fails half way gives its player slot back.
- `hci.c`, `l2cap.c`, `bte.c`, `io_wii.c`, `wpad.c`: a link that ends before its controller is fully connected
  is cleaned up. It kept its player slot, and that controller was turned away until WiiFlow restarted.
- `wpad.c`: never writes SYSCONF. WiiFlow saves a new pairing itself (`CMenu::_savePairings`). Holding SYNC
  doesn't unpair anything. Two player slot fixes.
- `wpad.h`: `WPAD_MAX_WIIMOTES` stays 5.
