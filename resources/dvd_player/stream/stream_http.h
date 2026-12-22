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

#ifndef MPLAYER_STREAM_HTTP_H
#define MPLAYER_STREAM_HTTP_H

#include <gctypes.h>

/* server: address[:port]; wide: the TV setting; entry: the one to start with, from 0 */
void http_stream_setup(const char *server, bool wide, int entry);
void http_stream_step(int dir);
void http_stream_cancel(void);
int http_stream_count(void);
int http_stream_current(void);
const char *http_stream_name(void);
u32 http_stream_received(void);

#endif /* MPLAYER_STREAM_HTTP_H */
