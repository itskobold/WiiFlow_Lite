/****************************************************************************
 * Copyright (C) 2013 FIX94
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 ****************************************************************************/
#include <string.h>
#include <algorithm>
#include "mem_manager.hpp"
#include "gecko/gecko.hpp"
#include "loader/utils.h"

static const u32 MEM_BLOCK_SIZE = 0x80;// 128

MemManager::MemManager()
{
	startAddr = NULL;
	memList = NULL;
	memListEnd = NULL;
	memSize = 0;
	qMaxEntries = 0;
	qMaxBlocks = 0;
	qHead = 0;
	qCount = 0;
	qBlocks = 0;
	badFreeCount = 0;
	LWP_MutexInit(&memMutex, 0);
}

MemManager::~MemManager()
{
	LWP_MutexDestroy(memMutex);
}

void MemManager::Init(u8 *start, u8 *list, u32 size)
{
	LWP_MutexLock(memMutex);
	//gprintf("Init %x %i\n", memList, memSize);

	startAddr = start;
	memList = list;
	memSize = ALIGN(MEM_BLOCK_SIZE, size) / MEM_BLOCK_SIZE;
	memListEnd = list + memSize;
	memset(memList, MEM_FREE , memSize);
	memset(memListEnd, MEM_END, 1); //thats the +1
	qHead = 0;
	qCount = 0;
	qBlocks = 0;

	LWP_MutexUnlock(memMutex);
}

void MemManager::EnableQuarantine(u32 maxEntries, u32 maxBytes)
{
	LWP_MutexLock(memMutex);
	_releaseAll();
	qMaxEntries = std::min(maxEntries, (u32)QUARANTINE_SLOTS);
	qMaxBlocks = maxBytes / MEM_BLOCK_SIZE;
	LWP_MutexUnlock(memMutex);
}

void MemManager::ClearMem()
{
	LWP_MutexLock(memMutex);
	//gprintf("ClearMem %x %i\n", startAddr, memSize * MEM_BLOCK_SIZE);

	u32 MemFull = memSize * MEM_BLOCK_SIZE;
	memset(startAddr, 0, MemFull);

	LWP_MutexUnlock(memMutex);
}

/* first fit; the caller holds memMutex */
void *MemManager::_alloc(u32 size)
{
	vu8 *tmp_block;
	u32 blocksFree;
	for(vu8 *block = memList; block < memListEnd; block++)
	{
		for( ; *block & (ALLOC_USED | ALLOC_END | MEM_QUARANTINE); block++) ;
		blocksFree = 0;
		for(tmp_block = block; *tmp_block == MEM_FREE; tmp_block++)
		{
			blocksFree++;
			if(blocksFree == size)
			{
				u8 *addr = (u8*)block;
				memset(addr, ALLOC_USED, blocksFree - 1); //start blocks
				memset(addr + blocksFree - 1, ALLOC_END, 1); //end block
				void *ptr = (void*)(startAddr + ((addr - memList)*MEM_BLOCK_SIZE));
				//gprintf("Alloc %x mem, %i blocks\n", ptr, blocksFree);
				return ptr;
			}
		}
		block = tmp_block;
	}
	return NULL;
}

void *MemManager::Alloc(u32 size)
{
	size = ALIGN(MEM_BLOCK_SIZE, size) / MEM_BLOCK_SIZE;
	if(size == 0 || size > memSize)
		return NULL;

	LWP_MutexLock(memMutex);
	void *ptr = _alloc(size);
	if(ptr == NULL && qCount > 0)
	{
		/* out of room: give the quarantined blocks back and try again */
		_releaseAll();
		ptr = _alloc(size);
	}
	LWP_MutexUnlock(memMutex);
	return ptr;
}

void MemManager::_releaseOldest()
{
	memset(memList + qFirst[qHead], MEM_FREE, qLength[qHead]);
	qBlocks -= qLength[qHead];
	qHead = (qHead + 1) % QUARANTINE_SLOTS;
	qCount--;
}

void MemManager::_releaseAll()
{
	while(qCount > 0)
		_releaseOldest();
}

void MemManager::_badFree(void *mem, void *caller, void *caller2, u8 kind)
{
	BadFree &b = badFrees[badFreeCount % BADFREE_SLOTS];
	b.ptr = mem;
	b.caller = caller;
	b.caller2 = caller2;
	b.kind = kind;
	badFreeCount++;
}

void MemManager::Free(void *mem, void *caller, void *caller2)
{
	vu8 *blockUsed = memList+(((u8*)mem-startAddr) / MEM_BLOCK_SIZE);
	if(blockUsed < memList || blockUsed >= memListEnd)
		return;

	LWP_MutexLock(memMutex);

	//gprintf("Free %x mem, %x block\n", mem, blockUsed);

	/* only the first block of an allocation may be freed. Anything else is a pointer freed
	   twice or into the middle of a block: freeing it would release memory that something
	   else owns now (a cover texture, say), which would then be handed out again */
	u8 state = *blockUsed;
	if(state != ALLOC_USED && state != ALLOC_END)
	{
		_badFree(mem, caller, caller2, state == MEM_QUARANTINE ? BADFREE_QUARANTINED : BADFREE_FREE);
		LWP_MutexUnlock(memMutex);
		return;
	}
	if(blockUsed > memList && blockUsed[-1] == ALLOC_USED)
	{
		_badFree(mem, caller, caller2, BADFREE_INSIDE);
		LWP_MutexUnlock(memMutex);
		return;
	}

	u32 size = 0;
	vu8 *tmp_block = blockUsed;
	for( ; *tmp_block == ALLOC_USED; tmp_block++)
		size++;
	if(*tmp_block == ALLOC_END)
		size++;

	u8 *addr = (u8*)blockUsed;
	if(qMaxEntries > 0 && size <= qMaxBlocks)
	{
		while(qCount > 0 && (qCount >= qMaxEntries || qBlocks + size > qMaxBlocks))
			_releaseOldest();
		u32 slot = (qHead + qCount) % QUARANTINE_SLOTS;
		qFirst[slot] = addr - memList;
		qLength[slot] = size;
		qCount++;
		qBlocks += size;
		memset(addr, MEM_QUARANTINE, size);
	}
	else
		memset(addr, MEM_FREE, size);

	LWP_MutexUnlock(memMutex);
}

u32 MemManager::BadFreeCount()
{
	LWP_MutexLock(memMutex);
	u32 n = badFreeCount;
	LWP_MutexUnlock(memMutex);
	return n;
}

bool MemManager::GetBadFree(u32 n, BadFree &out)
{
	LWP_MutexLock(memMutex);
	bool ok = n < badFreeCount && badFreeCount - n <= BADFREE_SLOTS;
	if(ok)
		out = badFrees[n % BADFREE_SLOTS];
	LWP_MutexUnlock(memMutex);
	return ok;
}

u32 MemManager::MemBlockSize(void *mem)
{
	vu8 *blockUsed = memList+(((u8*)mem-startAddr) / MEM_BLOCK_SIZE);
	if(blockUsed < memList || blockUsed >= memListEnd || *blockUsed == 0)
		return 0;

	LWP_MutexLock(memMutex);

	u32 size = 0;
	for( ; *blockUsed == ALLOC_USED; blockUsed++)
		size++;
	if(*blockUsed == ALLOC_END)
		size++;
	size *= MEM_BLOCK_SIZE;

	LWP_MutexUnlock(memMutex);

	return size;
}

/* free and quarantined memory: the quarantine is given back as soon as an allocation needs it */
u32 MemManager::FreeSize()
{
	LWP_MutexLock(memMutex);

	u32 free = 0;
	for(vu8 *block = memList; block < memListEnd; block++)
	{
		for( ; *block == MEM_FREE || *block == MEM_QUARANTINE; block++)
			free++;
	}
	free *= MEM_BLOCK_SIZE;

	LWP_MutexUnlock(memMutex);

	return free;
}

u32 MemManager::LargestFree()
{
	LWP_MutexLock(memMutex);

	u32 largest = 0, length = 0;
	for(vu8 *block = memList; block < memListEnd; block++)
	{
		length = *block == MEM_FREE || *block == MEM_QUARANTINE ? length + 1 : 0;
		if(length > largest)
			largest = length;
	}

	LWP_MutexUnlock(memMutex);

	return largest * MEM_BLOCK_SIZE;
}

/* like realloc(): if there is no room for the new size, NULL is returned and mem is left as it
   was (it used to be freed, and every caller then freed it a second time) */
void *MemManager::ReAlloc(void *mem, u32 size)
{
	if(mem == NULL)
		return Alloc(size);
	if(size == 0)
	{
		Free(mem);
		return NULL;
	}

	//gprintf("Realloc %x, %i\n", mem, size);
	void *new_m = Alloc(size);
	if(new_m == NULL)
		return NULL;
	const u32 copysize = std::min(MemBlockSize(mem), size);

	LWP_MutexLock(memMutex);
	memcpy(new_m, mem, copysize);
	LWP_MutexUnlock(memMutex);

	Free(mem);

	return new_m;
}
