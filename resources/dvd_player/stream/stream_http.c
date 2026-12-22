/*
 * This file is part of MPlayer CE.
 *
 * MPlayer CE is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * MPlayer CE is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with MPlayer CE; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

/*
 * WiiFlow's streams: MPEG program streams over plain HTTP from the computer
 * running tools/stream_server. "stream://" plays the current entry of the
 * server's list; the server's answer says how many there are and which one it is.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <network.h>
#include <ogc/lwp_watchdog.h>

#include "config.h"
#include "mp_msg.h"
#include "stream.h"
#include "libmpdemux/demuxer.h"
#include "osdep/log_console.h"
#include "stream_http.h"

#define CONNECT_TIMEOUT_MS	8000
#define HEADER_TIMEOUT_MS	45000	/* the server has to find and start the stream */
#define DATA_TIMEOUT_MS		15000
#define READ_CHUNK		(16 * 1024)
#define SOCKET_BUFFER		(64 * 1024)

/* a plain number: libogc's network.h and newlib's fcntl.h disagree on O_NONBLOCK */
#define IOS_NONBLOCK 4

static char server_host[64];
static u16 server_port = 8480;
static bool server_wide;

static volatile int current = 0;	/* the entry wanted */
static volatile int count = 1;
static volatile bool cancelled = false;
static volatile u32 received = 0;
static char name[96];

void http_stream_setup(const char *server, bool wide, int entry)
{
	const char *colon = strchr(server, ':');
	size_t len = colon ? (size_t)(colon - server) : strlen(server);

	if (len >= sizeof(server_host))
		len = sizeof(server_host) - 1;
	memcpy(server_host, server, len);
	server_host[len] = 0;
	if (colon && atoi(colon + 1) > 0)
		server_port = atoi(colon + 1);
	server_wide = wide;
	current = entry > 0 ? entry : 0;
}

int http_stream_count(void) { return count; }
int http_stream_current(void) { return current; }
const char *http_stream_name(void) { return name; }
u32 http_stream_received(void) { return received; }

void http_stream_step(int dir)
{
	if (count > 1)
		current = (current + dir + count) % count;
}

/* Ends a wait for the network at once: another entry, or leaving. */
void http_stream_cancel(void)
{
	cancelled = true;
}

static u32 ms_since(u64 start)
{
	return ticks_to_millisecs(gettime() - start);
}

/* In the player's own thread a wait looks at the buttons as well. */
static bool interrupted(bool buttons, int ms)
{
	if (buttons)
		return stream_check_interrupt(ms) || cancelled;
	usleep(ms * 1000);
	return cancelled;
}

static int open_socket(void)
{
	struct sockaddr_in addr;
	u64 start = gettime();
	int size = SOCKET_BUFFER;
	s32 sock, ret;

	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_len = 8;
	addr.sin_port = htons(server_port);
	if (!inet_aton(server_host, &addr.sin_addr)) {
		struct hostent *host = net_gethostbyname(server_host);

		if (!host || !host->h_addr_list || !host->h_addr_list[0])
			return -1;
		memcpy(&addr.sin_addr, host->h_addr_list[0], sizeof(addr.sin_addr));
	}

	sock = net_socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
	if (sock < 0)
		return -1;
	ret = net_setsockopt(sock, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size));
	if (ret < 0)
		log_console_file_printf("[stream] receive buffer not set (%d)\n", ret);
	net_fcntl(sock, F_SETFL, IOS_NONBLOCK);

	while (ms_since(start) < CONNECT_TIMEOUT_MS) {
		ret = net_connect(sock, (struct sockaddr *)&addr, sizeof(addr));
		if (ret >= 0 || ret == -EISCONN)
			return sock;
		if (ret != -EINPROGRESS && ret != -EALREADY) {
			log_console_file_printf("[stream] connect: %d\n", ret);
			break;
		}
		if (interrupted(true, 20))
			break;
	}
	net_close(sock);
	return -1;
}

/* >0: bytes read, 0: the server closed the stream, <0: error, timeout or cancelled */
static int receive(int sock, void *buf, int len, u32 timeout, bool buttons)
{
	u64 start = gettime();

	while (!cancelled) {
		s32 ret = net_recv(sock, buf, len, 0);

		if (ret != -EAGAIN)
			return ret;
		if (ms_since(start) > timeout)
			return -ETIMEDOUT;
		if (interrupted(buttons, buttons ? 20 : 2))
			break;
	}
	return -EINTR;
}

/* The value of a header line, copied into out. */
static bool header_value(const char *headers, const char *key, char *out, size_t size)
{
	const char *p = strstr(headers, key);
	size_t len;

	if (!p)
		return false;
	p += strlen(key);
	len = strcspn(p, "\r\n");
	if (len >= size)
		len = size - 1;
	memcpy(out, p, len);
	out[len] = 0;
	return true;
}

static int request(int sock)
{
	static char buf[1024];
	char value[16];
	int len, got = 0;

	len = snprintf(buf, sizeof(buf), "GET /stream/%d?wide=%d HTTP/1.0\r\nHost: %s\r\n\r\n",
		current, server_wide ? 1 : 0, server_host);
	if (net_send(sock, buf, len, 0) != len)
		return -1;

	/* a byte at a time: what follows the headers is the stream */
	buf[0] = 0;
	while (got < (int)sizeof(buf) - 1) {
		if (receive(sock, buf + got, 1, HEADER_TIMEOUT_MS, true) != 1)
			return -1;
		buf[++got] = 0;
		if (got >= 4 && !memcmp(buf + got - 4, "\r\n\r\n", 4))
			break;
	}
	if (strncmp(buf, "HTTP/1.", 7) || atoi(buf + 9) != 200) {
		buf[strcspn(buf, "\r\n")] = 0;
		log_console_file_printf("[stream] the server answered: %s\n", buf);
		return -1;
	}
	if (header_value(buf, "X-Stream-Count: ", value, sizeof(value)) && atoi(value) > 0)
		count = atoi(value);
	if (header_value(buf, "X-Stream-Index: ", value, sizeof(value)))
		current = atoi(value);
	header_value(buf, "X-Stream-Name: ", name, sizeof(name));
	return 0;
}

static int fill_buffer(stream_t *s, char *buffer, int max_len)
{
	int ret = receive(s->fd, buffer, max_len > READ_CHUNK ? READ_CHUNK : max_len,
		DATA_TIMEOUT_MS, false);

	if (ret > 0) {
		received += ret;
		return ret;
	}
	if (!cancelled)
		log_console_file_printf("[stream] ended (%d)\n", ret);
	errno = 0;	/* no retry in stream_read_internal */
	return -1;
}

static void close_s(stream_t *s)
{
	if (s->fd >= 0)
		net_close(s->fd);
	s->fd = -1;
}

static int open_s(stream_t *stream, int mode, void *opts, int *file_format)
{
	u64 start = gettime();
	int sock;

	if (mode != STREAM_READ)
		return STREAM_UNSUPPORTED;
	cancelled = false;
	sock = open_socket();
	if (sock >= 0 && request(sock) < 0) {
		net_close(sock);
		sock = -1;
	}
	log_console_file_printf("[stream] entry %d of %d: %s after %u ms\n", current + 1, count,
		sock >= 0 ? "open" : "not open", (unsigned)ms_since(start));
	if (sock < 0)
		return STREAM_ERROR;

	stream->fd = sock;
	stream->type = STREAMTYPE_STREAM;
	stream->fill_buffer = fill_buffer;
	stream->close = close_s;
	stream->read_chunk = READ_CHUNK;
	*file_format = DEMUXER_TYPE_MPEG_PS;
	return STREAM_OK;
}

const stream_info_t stream_info_http = {
	"WiiFlow stream",
	"stream",
	"WiiFlow",
	"",
	open_s,
	{ "stream", NULL },
	NULL,
	0
};
