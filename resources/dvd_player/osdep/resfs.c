/*
 * "res:", a small read-only device holding the player's own files (the button
 * map, the Home menu, the font). MPlayer opens them by path; served from
 * memory they need no folder on the card and no time to read.
 *
 * This file is part of WiiFlow Lite's DVD player, based on MPlayer CE.
 * GNU General Public License, version 2 or later.
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/iosupport.h>
#include <sys/stat.h>

#include "resfs.h"

extern const char res_input_conf[], res_input_conf_end[];
extern const char res_menu_conf[], res_menu_conf_end[];
extern const char res_subfont_ttf[], res_subfont_ttf_end[];

static const struct {
	const char *name, *data, *end;
} files[] = {
	{ "input.conf",  res_input_conf,  res_input_conf_end },
	{ "menu.conf",   res_menu_conf,   res_menu_conf_end },
	{ "subfont.ttf", res_subfont_ttf, res_subfont_ttf_end },
};

typedef struct {
	int file;
	off_t pos;
} res_fd;

static int find(const char *path)
{
	const char *name = strrchr(path, '/');

	if (!name)
		name = strchr(path, ':');
	name = name ? name + 1 : path;
	for (int i = 0; i < sizeof(files) / sizeof(files[0]); i++)
		if (!strcmp(name, files[i].name))
			return i;
	return -1;
}

static void fill_stat(int i, struct stat *st)
{
	memset(st, 0, sizeof(*st));
	st->st_mode = S_IFREG | 0444;
	st->st_nlink = 1;
	st->st_size = files[i].end - files[i].data;
	st->st_blksize = 4096;
}

static int res_open(struct _reent *r, void *fd, const char *path, int flags, int mode)
{
	res_fd *f = fd;

	if ((flags & O_ACCMODE) != O_RDONLY) {
		r->_errno = EROFS;
		return -1;
	}
	f->file = find(path);
	f->pos = 0;
	if (f->file < 0) {
		r->_errno = ENOENT;
		return -1;
	}
	return (int)fd;
}

static int res_close(struct _reent *r, void *fd)
{
	return 0;
}

static ssize_t res_read(struct _reent *r, void *fd, char *ptr, size_t len)
{
	res_fd *f = fd;
	off_t size = files[f->file].end - files[f->file].data;

	if (f->pos >= size)
		return 0;
	if (len > size - f->pos)
		len = size - f->pos;
	memcpy(ptr, files[f->file].data + f->pos, len);
	f->pos += len;
	return len;
}

static off_t res_seek(struct _reent *r, void *fd, off_t pos, int dir)
{
	res_fd *f = fd;

	if (dir == SEEK_CUR)
		pos += f->pos;
	else if (dir == SEEK_END)
		pos += files[f->file].end - files[f->file].data;
	if (pos < 0) {
		r->_errno = EINVAL;
		return -1;
	}
	return f->pos = pos;
}

static int res_fstat(struct _reent *r, void *fd, struct stat *st)
{
	fill_stat(((res_fd *)fd)->file, st);
	return 0;
}

static int res_stat(struct _reent *r, const char *path, struct stat *st)
{
	int i = find(path);

	if (i < 0) {
		r->_errno = ENOENT;
		return -1;
	}
	fill_stat(i, st);
	return 0;
}

static const devoptab_t res_devoptab = {
	.name = "res",
	.structSize = sizeof(res_fd),
	.open_r = res_open,
	.close_r = res_close,
	.read_r = res_read,
	.seek_r = res_seek,
	.fstat_r = res_fstat,
	.stat_r = res_stat,
	.lstat_r = res_stat,
};

int resfs_mount(void)
{
	return AddDevice(&res_devoptab) < 0 ? -1 : 0;
}
