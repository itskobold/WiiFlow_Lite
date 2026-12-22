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
#ifndef _MEM_MANAGER_HPP_
#define _MEM_MANAGER_HPP_

#include <ogcsys.h>
#include <ogc/mutex.h>

enum mem_states
{
	MEM_FREE = (1<<0),//1
	ALLOC_USED = (1<<1),//2
	ALLOC_END = (1<<2),//4
	MEM_END = (1<<3),//8
	MEM_QUARANTINE = (1<<4),//16 freed, not handed out again yet (see EnableQuarantine)
};

/* a free() the manager refused: the pointer was already freed, or points inside a block */
struct BadFree
{
	void *ptr;
	void *caller;// return address into the function that called free
	void *caller2;// and into its caller
	u8 kind;// BADFREE_*
};

enum bad_free_kinds
{
	BADFREE_QUARANTINED = 1,// freed a moment ago: a double free
	BADFREE_FREE = 2,// already free
	BADFREE_INSIDE = 3,// not the start of a block
};

class MemManager {
public:
	MemManager();
	~MemManager();
	void Init(u8 *start, u8 *list, u32 size);
	void ClearMem();
	void *Alloc(u32 size);
	void Free(void *mem, void *caller = NULL, void *caller2 = NULL);
	u32 MemBlockSize(void *mem);
	u32 FreeSize();
	u32 LargestFree();
	void *ReAlloc(void *mem, u32 size);
	/* Freed blocks wait in a queue (up to maxEntries blocks and maxBytes) before they can be
	   allocated again, so that a second free of the same pointer finds them still marked and is
	   refused, instead of freeing whatever was allocated there in the meantime. */
	void EnableQuarantine(u32 maxEntries, u32 maxBytes);
	/* number of refused frees so far, and the one numbered n (false if it was overwritten) */
	u32 BadFreeCount();
	bool GetBadFree(u32 n, BadFree &out);
private:
	void *_alloc(u32 blocks);
	void _releaseOldest();
	void _releaseAll();
	void _badFree(void *mem, void *caller, void *caller2, u8 kind);
	mutex_t memMutex;
	u8 *startAddr;
	u8 *memList;
	u8 *memListEnd;
	u32 memSize;
	enum { QUARANTINE_SLOTS = 128, BADFREE_SLOTS = 16 };
	u32 qMaxEntries;
	u32 qMaxBlocks;
	u32 qFirst[QUARANTINE_SLOTS];// first block of each queued free
	u32 qLength[QUARANTINE_SLOTS];// its length in blocks
	u32 qHead;
	u32 qCount;
	u32 qBlocks;
	BadFree badFrees[BADFREE_SLOTS];
	u32 badFreeCount;
};

#endif
