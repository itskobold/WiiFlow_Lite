/*////////////////////////////////////////////////////////////////////////////////////////

fsop contains coomprensive set of function for file and folder handling

en exposed s_fsop fsop structure can be used by callback to update operation status

////////////////////////////////////////////////////////////////////////////////////////*/

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <ogcsys.h>
#include <ogc/lwp_watchdog.h>
#include <malloc.h>
#include <sys/statvfs.h>
#include <sys/stat.h>

#include "fileOps/fileOps.h"
#include "gecko/gecko.hpp"
#include "loader/utils.h"

#define SET(a, b) a = b; DCFlushRange(&a, sizeof(a));
#define STACKSIZE 8192

static u8 *buff = NULL;
static FILE *fs = NULL, *ft = NULL;
static u32 block = 32768;
static u32 blockIdx = 0;
static u32 blockInfo[2] = {0,0};
static u32 blockReady = 0;
static s32 stopThread;
static u64 folderSize = 0;
u64 FolderProgressBytes;

// return false if the file doesn't exist
bool fsop_GetFileSizeBytes(const char *path, u32 *filesize)	// for me stats st_size report always 0 :(
{
	FILE *f;
	size_t size = 0;

	f = fopen(path, "rb");
	if(!f)
	{
		if(filesize)
			*filesize = size;
		return false;
	}

	//Get file size
	fseek(f, 0, SEEK_END);
	size = ftell(f);
	if(filesize)
		*filesize = size;
	fclose(f);

	return true;
}

/*
Recursive fsop_GetFolderBytes
*/
u64 fsop_GetFolderBytes(const char *source)
{
	DIR *pdir;
	struct dirent *pent;
	char newSource[1024];
	u64 bytes = 0;

	pdir = opendir(source);
	if(pdir == NULL)
		return 0;

	while((pent = readdir(pdir)) != NULL) 
	{
		// Skip it
		if(pent->d_name[0] == '.')
			continue;
		snprintf(newSource, sizeof(newSource), "%s/%s", source, pent->d_name);
		// If it is a folder... recurse...
		if(fsop_FolderExist(newSource))
			bytes += fsop_GetFolderBytes(newSource);
		else	// It is a file !
		{
			u32 s = 0;
			fsop_GetFileSizeBytes(newSource, &s);
			bytes += s;
		}
	}
	closedir(pdir);

	return bytes;
}

u32 fsop_GetFolderKb(const char *source)
{
	u32 ret = (u32)round((double)fsop_GetFolderBytes (source) / 1000.0);

	return ret;
}

u32 fsop_GetFreeSpaceKb(const char *path) // Return free kb on the device passed
{
	struct statvfs s;

	statvfs(path, &s);

	u32 ret = (u32)round(((double)s.f_bfree / 1000.0) * s.f_bsize);

	return ret ;
}

static void *thread_CopyFileReader()
{
	u32 rb;
	stopThread = 0;
	DCFlushRange(&stopThread, sizeof(stopThread));
	do
	{
		SET(rb, fread(&buff[blockIdx*block], 1, block, fs));
		SET(blockInfo[blockIdx], rb);
		SET(blockReady, 1);

		while(blockReady && !stopThread)
			usleep(1);
	}
	while(stopThread == 0);

	stopThread = -1;
	DCFlushRange(&stopThread, sizeof(stopThread));

	return 0;
}

bool fsop_CopyFile(const char *source, const char *target, progress_callback_t spinner, void *spinner_data)
{
	//gprintf("Creating file: %s\n", target);
	int err = 0;

	u32 size;
	u32 rb, wb;

	fs = fopen(source, "rb");
	if(!fs)
		return false;

	ft = fopen(target, "wb");
	if(!ft)
	{
		fclose(fs);
		return false;
	}

	//Get file size
	fseek(fs, 0, SEEK_END);
	size = ftell(fs);

	if (size == 0)
	{
		fclose(fs);
		fclose(ft);
		return true;
	}

	// Return to beginning....
	fseek(fs, 0, SEEK_SET);

	u8 *threadStack = NULL;
	lwp_t hthread = LWP_THREAD_NULL;

	buff = malloc(block * 2);
	if(buff == NULL)
	{
		fclose(fs);
		fclose(ft);
		unlink(target);
		return false;
	}

	blockIdx = 0;
	blockReady = 0;
	blockInfo[0] = 0;
	blockInfo[1] = 0;
	u32 bytes = 0;

	threadStack = malloc(STACKSIZE);
	if(threadStack == NULL)
	{
		free(buff);
		fclose(fs);
		fclose(ft);
		unlink(target);
		return false;
	}

	if(LWP_CreateThread(&hthread, thread_CopyFileReader, NULL, threadStack, STACKSIZE, 30) < 0)
	{
		/* without the reader thread the wait below would never end */
		free(threadStack);
		free(buff);
		fclose(fs);
		fclose(ft);
		unlink(target);
		return false;
	}

	while(stopThread != 0)
		usleep(5);

	u32 bi;
	do
	{
		while(!blockReady)
			usleep(1); // Let's wait for incoming block from the thread

		bi = blockIdx;

		// let's th thread to read the next buff
		SET(blockIdx, 1 - blockIdx);
		SET(blockReady, 0);

		rb = blockInfo[bi];
		// write current block
		wb = fwrite(&buff[bi*block], 1, rb, ft);

		if(wb != rb || rb == 0)
			err = 1;

		bytes += rb;
		if(spinner)
		{
			FolderProgressBytes += rb;
			spinner(FolderProgressBytes, folderSize, spinner_data);
		}
	}
	while(bytes < size && err == 0);

	stopThread = 1;
	DCFlushRange(&stopThread, sizeof(stopThread));

	while(stopThread != -1)
		usleep(5);

	LWP_JoinThread(hthread, NULL);
	free(threadStack);

	stopThread = 1;
	DCFlushRange(&stopThread, sizeof(stopThread));

	fclose(fs);
	fclose(ft);
	free(buff);

	if(err)
	{
		unlink(target);
		return false;
	}

	return true;
}

/*
Recursive copyfolder
*/
static bool doCopyFolder(const char *source, const char *target, progress_callback_t spinner, void *spinner_data)
{
	DIR *pdir;
	struct dirent *pent;
	char newSource[1024], newTarget[1024];
	bool ret = true;

	// If target folder doesn't exist, create it !
	fsop_MakeFolder(target);

	pdir = opendir(source);
	if(pdir == NULL)
		return false;

	while((pent = readdir(pdir)) != NULL && ret == true) 
	{
		// Skip it
		if(pent->d_name[0] == '.')
			continue;
		snprintf(newSource, sizeof(newSource), "%s/%s", source, pent->d_name);
		snprintf(newTarget, sizeof(newTarget), "%s/%s", target, pent->d_name);

		// If it is a folder... recurse...
		if(fsop_FolderExist(newSource))
			ret = doCopyFolder(newSource, newTarget, spinner, spinner_data);
		else	// It is a file !
			ret = fsop_CopyFile(newSource, newTarget, spinner, spinner_data);
	}

	closedir(pdir);

	return ret;
}

bool fsop_CopyFolder(const char *source, const char *target, progress_callback_t spinner, void *spinner_data)
{
	gprintf("DML game USB->SD job started!\n");

	FolderProgressBytes = 0;
	folderSize = fsop_GetFolderBytes(source);
	return doCopyFolder(source, target, spinner, spinner_data);
}

void fsop_deleteFolder(const char *source)
{
	DIR *pdir;
	struct dirent *pent;
	char newSource[1024];
	char **names = NULL;
	u32 count = 0, cap = 0, i;

	if(source == NULL || source[0] == '\0')
		return;
	pdir = opendir(source);
	if(pdir == NULL)
		return;

	/* List the entries first, then delete them. Reopening the folder after every
	   deletion looped forever on an entry that couldn't be deleted. */
	while((pent = readdir(pdir)) != NULL)
	{
		if(strcmp(pent->d_name, ".") == 0 || strcmp(pent->d_name, "..") == 0)
			continue;
		if(count == cap)
		{
			u32 newcap = cap ? cap * 2 : 32;
			char **tmp = (char **)realloc(names, newcap * sizeof(char *));
			if(tmp == NULL)
				break;
			names = tmp;
			cap = newcap;
		}
		names[count] = strdup(pent->d_name);
		if(names[count] == NULL)
			break;
		count++;
	}
	closedir(pdir);

	/* delete all subfolders and files in the folder (hidden ones too, e.g. macOS "._" files,
	   or the folder itself can't be removed) */
	for(i = 0; i < count; i++)
	{
		int len = snprintf(newSource, sizeof(newSource), "%s/%s", source, names[i]);
		free(names[i]);
		if(len < 0 || len >= (int)sizeof(newSource))
			continue;// path doesn't fit: never act on a truncated path
		if(fsop_FolderExist(newSource))
			fsop_deleteFolder(newSource);
		else
			fsop_deleteFile(newSource);
	}
	free(names);
	/* now actually delete the folder */
	gprintf("Deleting directory: %s\n", source);
	rmdir(source);
}

bool fsop_FileExist(const char *fn)
{
	FILE * f;
	f = fopen(fn, "rb");
	if(f)
	{
		fclose(f);
		return true;
	}
	return false;
}

bool fsop_ReadFileLoc(const char *path, const u32 size, void *loc)
{
	FILE *f = fopen(path, "rb");
	if(f == NULL)
		return false;
	bool ok = (fread(loc, size, 1, f) == 1);
	fclose(f);
	return ok;
}

u8 *fsop_ReadFile(const char *path, u32 *size)
{
	*size = 0;
	u32 filesize = 0;
	u8 *mem = NULL;
	fsop_GetFileSizeBytes(path, &filesize);
	if(filesize > 0)
	{
		mem = (u8*)MEM2_alloc(filesize);
		if(mem != NULL)
		{
			//gprintf("Reading file: %s\n", path);
			if(!fsop_ReadFileLoc(path, filesize, mem))
			{
				MEM2_free(mem);
				return NULL;
			}
			*size = filesize;
		}
	}
	return mem;
}

/* Writes a whole file: to path.tmp first, read back and compared, then put in place of the old
   file. It used to write path directly and not check: on a full card that left a cut-off file
   (a cached banner, say) that was then loaded as if it were whole. Now a failed write leaves the
   old file as it was and returns false. */
bool fsop_WriteFile(const char *path, const void *mem, const u32 size)
{
	if(mem == NULL || size == 0)
		return false;

	char tmp[MAX_FAT_PATH + 8];
	if(snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp))
		return false;
	FILE *f = fopen(tmp, "wb");
	if(f == NULL)
		return false;
	//gprintf("Writing file: %s\n", path);
	bool ok = fwrite(mem, size, 1, f) == 1;
	ok = (fclose(f) == 0) && ok;
	if(ok)
	{
		/* read it back in pieces: what is on the card must be what was meant */
		ok = false;
		u8 *check = (u8*)MEM2_alloc(64 * 1024);
		f = fopen(tmp, "rb");
		if(check != NULL && f != NULL)
		{
			u32 done = 0;
			while(done < size)
			{
				u32 n = size - done < 64 * 1024 ? size - done : 64 * 1024;
				if(fread(check, 1, n, f) != n || memcmp(check, (const u8*)mem + done, n) != 0)
					break;
				done += n;
			}
			ok = done == size && fgetc(f) == EOF;
		}
		if(f != NULL)
			fclose(f);
		if(check != NULL)
			MEM2_free(check);
	}
	if(!ok)
	{
		remove(tmp);
		gprintf("Write failed: %s\n", path);
		return false;
	}
	remove(path);
	if(rename(tmp, path) != 0)
	{
		gprintf("Write failed: %s is left as %s\n", path, tmp);// keep it: the old file is gone
		return false;
	}
	return true;
}

void fsop_deleteFile(const char *source)
{
	if(!fsop_FileExist(source))
		return;
	remove(source);
}

bool fsop_FolderExist(const char *path)
{
	DIR *dir;
	dir = opendir(path);
	if(dir)
	{
		closedir(dir);
		return true;
	}
	return false;
}

/*void fsop_MakeFolder(const char *path)
{
	if(fsop_FolderExist(path))
		return;
	//gprintf("Folder path to create: %s\n", path);
	mkdir(path, S_IREAD | S_IWRITE);
}*/

bool fsop_MakeFolder(const char *fullpath)
{
	if(!fullpath)
		return false;

	bool result  = false;

	if(fullpath[0] == '\0')
		return false;

	char dirnoslash[strlen(fullpath)+1];
	strcpy(dirnoslash, fullpath);

	int pos = strlen(dirnoslash)-1;
	while(pos > 0 && dirnoslash[pos] == '/')
	{
		dirnoslash[pos] = '\0';
		pos--;
	}

	if(fsop_FolderExist(dirnoslash))
	{
		return true;
	}
	else
	{
		char parentpath[strlen(dirnoslash)+2];
		strcpy(parentpath, dirnoslash);
		char * ptr = strrchr(parentpath, '/');

		if(!ptr)
		{
			//!Device root directory (must be with '/')
			strcat(parentpath, "/");
			struct stat filestat;
			if (stat(parentpath, &filestat) == 0)
				return true;

			return false;
		}

		ptr++;
		ptr[0] = '\0';

		result = fsop_MakeFolder(parentpath);
	}

	if(!result)
		return false;

	if (mkdir(dirnoslash, 0777) == -1)
	{
		return false;
	}

	return true;
}

