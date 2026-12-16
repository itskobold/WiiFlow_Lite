/***************************************************************************
 * Copyright (C) 2010
 * by r-win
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
 * Banner Handling Class
 *
 * for wiiflow 2010
 ***************************************************************************/

#include <ogcsys.h>
#include <string.h>
#include <stdio.h>
#include <ogc/conf.h>
#include <ogc/isfs.h>
#include <malloc.h>
#include "memory/mem2.hpp"
#include "banner.h"
#include "MD5.h"
#include "nand.hpp"
#include "gecko/gecko.hpp"
#include "loader/fs.h"
#include "loader/sys.h"
#include "unzip/U8Archive.h"

#define IMET_OFFSET			0x40
#define IMET_SIGNATURE		0x494d4554

Banner CurrentBanner;

Banner::Banner()
{
	opening = NULL;
	opening_size = 0;
	allocated = false;
	custom = false;
	imet = NULL;
}

void Banner::SetBanner(u8 *bnr, u32 bnr_size, bool custom, bool alloc)
{
	ClearBanner();
	if(bnr == NULL || bnr_size == 0)
		return;

	opening = bnr;
	opening_size = bnr_size;
	allocated = alloc;
	this->custom = custom;
	if(bnr_size < sizeof(IMET) + IMET_OFFSET)// too short to hold the header where it is looked for
	{
		gprintf("Banner too short (%u bytes), not valid\n", bnr_size);
		return;
	}
	imet = (IMET *)opening;
	if(imet->sig != IMET_SIGNATURE)
		imet = (IMET *) (opening + IMET_OFFSET);

	if(imet->sig == IMET_SIGNATURE)
	{
		DCFlushRange(opening, opening_size);
		unsigned char md5[16];
		unsigned char imetmd5[16];

		memcpy(imetmd5, imet->md5, 16);
		memset(imet->md5, 0, 16);
		MD5(md5, (unsigned char*)(imet), sizeof(IMET));
		memcpy(imet->md5, imetmd5, 16);

		if(memcmp(imetmd5, md5, 16) == 0 || custom)
			this->imet = imet;
		else
		{
			imet = NULL;
			gprintf("Invalid md5, banner not valid\n");
		}
	}
	else
	{
		imet = NULL;
		gprintf("Invalid signature found, banner not valid\n");
	}
}

void Banner::ClearBanner()
{
	if(allocated == true && opening != NULL)
		free(opening);
	opening = NULL;
	opening_size = 0;
	allocated = false;
	custom = false;
	imet = NULL;
}

bool Banner::IsValid()
{
	return imet != NULL;
}

u16 *Banner::GetName(int language)
{
	if (imet == NULL) return NULL;
	
	if (imet->name_japanese[language*IMET_MAX_NAME_LEN] == 0) // Requested language is not found
	{
		if (imet->name_english[0] == 0) // And the channel name is not available in english
		{
			return NULL;
		}
		language = CONF_LANG_ENGLISH;
	}
	
	if (language >= 0)
	{
		return &imet->name_japanese[language * IMET_MAX_NAME_LEN]; // Return a pointer to the start of the channel name
	}
	return NULL;
}

bool Banner::GetName(u8 *name, int language)
{
	if (imet == NULL) return false;

	u16 *channelname = GetName(language);
	if (channelname)
	{
		memcpy(name, channelname, IMET_MAX_NAME_LEN * sizeof(u16));
		return true;
	}
	return false;
}

bool Banner::GetName(wchar_t *name, int language)
{
	if (imet == NULL) return false;

	u16 *channelname = GetName(language);
	if(channelname)
	{
		for(int i = 0; i < IMET_MAX_NAME_LEN; i++)
			name[i] = channelname[i];
		return true;
	}
	return false;
}

/* A file from the banner's archive (banner.bin, icon.bin, sound.bin), checked first: it must lie
   inside the banner as read, and the MD5 in its IMD5 header must match it. The header's own MD5
   (SetBanner) says nothing about the rest, and a banner cut off or read wrong used to show and
   play as it was. */
u8 *Banner::GetFile(const char *name, u32 *size)
{
	*size = 0;
	if(imet == NULL)
		return NULL;
	const u8 *bnrArc = (const u8 *)(((u8 *) imet) + sizeof(IMET));
	const u8 *bnrEnd = opening + opening_size;
	if(bnrArc + 0x20 > bnrEnd)
		return NULL;
	const u8* curfile = u8_get_file(bnrArc, name, size);
	if(curfile == NULL || *size == 0)
		return NULL;
	if(curfile < bnrArc || *size > (u32)(bnrEnd - curfile))
	{
		gprintf("Banner %s lies past the end of the banner, not used\n", name);
		*size = 0;
		return NULL;
	}
	if(*size >= 0x20 && memcmp(curfile, "IMD5", 4) == 0 && !custom)
	{
		const u32 dataSize = *(const u32 *)(curfile + 4);
		unsigned char md5[16];
		if(dataSize > *size - 0x20 || (MD5(md5, (unsigned char *)curfile + 0x20, dataSize), memcmp(md5, curfile + 0x10, 16) != 0))
		{
			gprintf("Banner %s damaged (MD5), not used\n", name);
			*size = 0;
			return NULL;
		}
	}

	//I like to have stuff in a separate memory region
	u8 *file = (u8*)MEM2_lo_alloc(*size);
	if(file == NULL)
		return NULL;

	memcpy(file, curfile, (*size));
	return file;
}

void Banner::GetBanner(char *appname, bool imetOnly)
{
	u8 *buf = NULL;
	u32 size = 0;
	s32 len = imetOnly ? sizeof(IMET) + IMET_OFFSET : -1;
	if(NANDemuView)
		buf = NandHandle.GetEmuFile(appname, &size, len);
	else
		buf = ISFS_GetFile(appname, &size, len);
	if(size == 0)
	{
		if(buf != NULL)
			MEM2_free(buf);
		return;
	}
	SetBanner(buf, size, false, true);
}
