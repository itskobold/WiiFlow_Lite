/****************************************************************************
 * Copyright (C) 2009
 * by Dimok
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any
 * damages arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any
 * purpose, including commercial applications, and to alter it and
 * redistribute it freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you
 * must not claim that you wrote the original software. If you use
 * this software in a product, an acknowledgment in the product
 * documentation would be appreciated but is not required.
 *
 * 2. Altered source versions must be plainly marked as such, and
 * must not be misrepresented as being the original software.
 *
 * 3. This notice may not be removed or altered from any source
 * distribution.
 *
 * ZipFile.cpp
 *
 * ZipFile Class
 * for Wii-FileXplorer 2009
 *
 * STILL UNCOMPLETE AND UNDER CONSTRUCTION
 ***************************************************************************/
#include <ogcsys.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ZipFile.h"
#include "fileOps/fileOps.h"
#include "memory/mem2.hpp"
#include "gecko/gecko.hpp"

ZipFile::ZipFile(const char *filepath)
{
	File = unzOpen(filepath);
	if(File)
		this->LoadList();
}

ZipFile::~ZipFile()
{
	unzClose(File);
}

bool ZipFile::LoadList()
{
	return true;
}

char filename[256];
const char *ZipFile::GetFileName()
{
	memset(filename, 0, sizeof(filename));

	if(unzGoToFirstFile(File) == UNZ_OK)
	{
		if(unzGetCurrentFileInfo(File, &cur_file_info, filename, sizeof(filename), NULL, 0, NULL, 0) != UNZ_OK)
			filename[0] = '\0';
	}
	
	return filename;
}

/* Zip entry names are untrusted (the zip may come from the network). Reject any
 * name that could resolve outside the destination folder: absolute paths, device
 * prefixes such as "sd:/", backslashes, and ".." path components. */
static bool IsSafeEntryName(const char *name)
{
	if(name[0] == '\0' || name[0] == '/')
		return false;
	if(strchr(name, ':') != NULL || strchr(name, '\\') != NULL)
		return false;
	const char *p = name;
	while(true)
	{
		const char *end = strchr(p, '/');
		size_t len = end ? (size_t)(end - p) : strlen(p);
		if(len == 2 && p[0] == '.' && p[1] == '.')
			return false;
		if(end == NULL)
			break;
		p = end + 1;
	}
	return true;
}

/* returns false if any entry was skipped or failed to extract completely */
bool ZipFile::ExtractAll(const char *dest)
{
	if(!File)
		return false;

	bool Stop = false;
	bool AllOk = true;

	const u32 blocksize = 1024 * 50;
	u8 *buffer = (u8*)MEM2_memalign(32, blocksize);
	if(buffer == NULL)
		return false;

	char writepath[1024];
	char filename[256];
	memset(filename, 0, sizeof(filename));

	int ret = unzGoToFirstFile(File);
	if(ret != UNZ_OK)
		Stop = true;

	while(!Stop)
	{
		if(unzGetCurrentFileInfo(File, &cur_file_info, filename, sizeof(filename), NULL, 0, NULL, 0) != UNZ_OK)
		{
			AllOk = false;
			break;
		}

		size_t namelen = strlen(filename);
		if(namelen > 0 && filename[namelen - 1] != '/')
		{
			int pathlen = snprintf(writepath, sizeof(writepath), "%s/%s", dest, filename);
			if(!IsSafeEntryName(filename) || pathlen < 0 || pathlen >= (int)sizeof(writepath))
			{
				gprintf("ZipFile: skipping unsafe or too long entry '%s'\n", filename);
				AllOk = false;
			}
			else if(unzOpenCurrentFile(File) != UNZ_OK)
				AllOk = false;
			else
			{
				u32 uncompressed_size = cur_file_info.uncompressed_size;

				char *pointer = strrchr(writepath, '/');
				int position = pointer - writepath + 2;
				char temppath[strlen(writepath)];
				snprintf(temppath, position, "%s", writepath);
				fsop_MakeFolder(temppath);

				u32 done = 0;
				FILE *pfile = fopen(writepath, "wb");
				if(pfile != NULL)
				{
					while(done < uncompressed_size)
					{
						u32 toread = uncompressed_size - done;
						if(toread > blocksize)
							toread = blocksize;
						ret = unzReadCurrentFile(File, buffer, toread);
						if(ret <= 0)// error or unexpected end of data
							break;
						if(fwrite(buffer, 1, ret, pfile) != (size_t)ret)
							break;
						done += ret;
					}
					fclose(pfile);
				}
				/* unzCloseCurrentFile also checks the CRC once the whole entry was read */
				bool complete = (pfile != NULL && done == uncompressed_size);
				if(unzCloseCurrentFile(File) != UNZ_OK)
					complete = false;
				if(!complete)
				{
					gprintf("ZipFile: failed to extract '%s'\n", filename);
					if(pfile != NULL)
						remove(writepath);// don't leave a truncated or corrupt file behind
					AllOk = false;
				}
			}
		}
		if(unzGoToNextFile(File) != UNZ_OK)
			Stop = true;
	}
	MEM2_free(buffer);
	buffer = NULL;

	return AllOk;
}
