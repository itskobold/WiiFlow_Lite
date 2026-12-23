
#include <malloc.h>
#include <string.h>
#include <ogc/system.h>
#include <ogc/machine/processor.h>

#include "mem2.hpp"
#include "mem_manager.hpp"
#include "gecko/gecko.hpp"
#include "loader/utils.h"

/* the frees record __builtin_return_address(1) for MEM2_reportBadFrees: on PowerPC every frame
   keeps its back chain, so reading the caller's caller this way is safe */
#pragma GCC diagnostic ignored "-Wframe-address"

static const u32 MEM2_PRIORITY_SIZE = 0x1000;// 4k or 4096

// Forbid the use of MEM2 through malloc by setting MALLOC_MEM2 = 0; if not 0 then malloc can use mem2
// calls to malloc, memalign, calloc, free are handled below by the wrappers which decide whether to use mem1 or mem2.
u32 MALLOC_MEM2 = 0;

// size = 6,012,672
u8 *MEM1_lo_start = (u8*)0x80004000;// 2,147,500,032
u8 *MEM1_lo_end = (u8*)0x805bff00;// just below .init (0x805C0000, Makefile.main)
u8 *MEM1_lo_list = (u8*)0x90080800;// list start = 2,416,445,440

// size = 4,194,048
u8 *MEM2_lo_start = (u8*)0x90200000;//2,418,016,256
u8 *MEM2_lo_end = (u8*)0x905fff00; //2,422,210,304
u8 *MEM2_lo_list = (u8*)0x900a0800;// list start = 2,416,576,512

// size = 47,185,664
u8 *MEM2_start = (u8*)0x90600000;// 2,422,210,560
u8 *MEM2_end = (u8*)0x932fff00;// 2,469,396,224
u8 *MEM2_list = (u8*)0x90000800;// list start = 2,415,921,152

static MemManager g_mem1lo;
static MemManager g_mem2lo;
static MemManager g_mem2gp;

extern "C"
{

extern __typeof(malloc) __real_malloc;
extern __typeof(calloc) __real_calloc;
extern __typeof(realloc) __real_realloc;
extern __typeof(memalign) __real_memalign;
extern __typeof(free) __real_free;
extern __typeof(malloc_usable_size) __real_malloc_usable_size;

/* the lists of used blocks are kept in MEM1: IOS sets MEM2 up again each time it reloads, and one
   wrong byte in a list means a block handed out twice */
static u8 *_blockList(u32 size, u8 *mem2list)
{
	u8 *list = (u8 *)__real_memalign(32, size / 128 + 32);// a byte per 128 byte block, and the end mark
	return list != NULL ? list : mem2list;
}

void MEM_init()
{
	MEM1_lo_list = _blockList((u32)(MEM1_lo_end-MEM1_lo_start), MEM1_lo_list);
	MEM2_lo_list = _blockList((u32)(MEM2_lo_end-MEM2_lo_start), MEM2_lo_list);
	MEM2_list = _blockList((u32)(MEM2_end-MEM2_start), MEM2_list);

	g_mem1lo.Init(MEM1_lo_start, MEM1_lo_list, (u32)(MEM1_lo_end-MEM1_lo_start)); //about 6mb
	g_mem1lo.ClearMem();

	g_mem2lo.Init(MEM2_lo_start, MEM2_lo_list, (u32)(MEM2_lo_end-MEM2_lo_start)); //about 4mb
	g_mem2lo.ClearMem();

	g_mem2gp.Init(MEM2_start, MEM2_list, (u32)(MEM2_end-MEM2_start)); //about 45mb
	g_mem2gp.ClearMem();
	/* a freed block waits a while before it is handed out again, so a pointer freed twice is
	   caught (and reported by MEM2_reportBadFrees) instead of freeing a block that was just
	   given to someone else - a cover texture, which then showed other covers' pixels */
	g_mem2gp.EnableQuarantine(64, 8 * 1024 * 1024);
}

/* logs the frees MEM2 refused since the last call (sd_write_log=yes puts them in wiiflow.log) */
void MEM2_reportBadFrees()
{
	static u32 reported = 0;
	static const char *const kinds[] = { "?", "double free", "already free", "not a block start" };
	u32 count = g_mem2gp.BadFreeCount();
	for( ; reported < count; ++reported)
	{
		BadFree b;
		if(!g_mem2gp.GetBadFree(reported, b))
		{
			gprintf("MEM2: refused free #%u lost\n", reported);
			continue;
		}
		gprintf("MEM2: refused free #%u of %p (%s), called from %p <- %p\n", reported, b.ptr,
			kinds[b.kind < 4 ? b.kind : 0], b.caller, b.caller2);
	}
}

void *MEM1_lo_alloc(unsigned int s)
{
	return g_mem1lo.Alloc(s);
}

void MEM1_lo_free(void *p)
{
	if(!p)
		return;
	g_mem1lo.Free(p);
}

unsigned int MEM1_lo_freesize()
{
	return g_mem1lo.FreeSize();
}

void *MEM1_lo_or_MEM2_alloc(unsigned int s)
{
	void *p = g_mem1lo.Alloc(s);
	return p != NULL ? p : MEM2_alloc(s);
}

void MEM1_lo_or_MEM2_free(void *p)
{
	if(!p)
		return;
	if((u8*)p >= MEM1_lo_start && (u8*)p < MEM1_lo_end)
		g_mem1lo.Free(p);
	else
		MEM2_free(p);
}


void *MEM1_alloc(unsigned int s)
{
	return __real_malloc(s);
}

void *MEM1_memalign(unsigned int a, unsigned int s)
{
	return __real_memalign(a, s);
}

void *MEM1_realloc(void *p, unsigned int s)
{
	return __real_realloc(p, s);
}

void MEM1_free(void *p)
{
	if(!p)
		return;
	__real_free(p);
}

unsigned int MEM1_freesize()
{
	return SYS_GetArena1Size();
}


void MEM2_lo_free(void *p)
{
	if(!p)
		return;
	g_mem2lo.Free(p);
}

void *MEM2_lo_alloc(unsigned int s)
{
	return g_mem2lo.Alloc(s);
}


void MEM2_free(void *p)
{
	if(!p)
		return;
	g_mem2gp.Free(p, __builtin_return_address(0), __builtin_return_address(1));
}

void *MEM2_alloc(unsigned int s)
{
	return g_mem2gp.Alloc(s);
}

/* Placeholder, will be needed with new memory manager */
void *MEM2_memalign(unsigned int /* alignment */, unsigned int s)
{
	return g_mem2gp.Alloc(s);
}

void *MEM2_realloc(void *p, unsigned int s)
{
	return g_mem2gp.ReAlloc(p, s);
}

unsigned int MEM2_usableSize(void *p)
{
	return g_mem2gp.MemBlockSize(p);
}

/* the largest block that can be had */
unsigned int MEM2_largestFree()
{
	return g_mem2gp.LargestFree();
}

void *MEM2_or_MEM1_alloc(unsigned int s, unsigned int spare)
{
	void *p = MEM2_alloc(s);
	if(p == NULL && MEM1_freesize() >= s + spare)
		p = MEM1_memalign(32, s);
	return p;
}

void MEM2_or_MEM1_free(void *p)
{
	if((u8*)p >= MEM2_start)
		MEM2_free(p);
	else
		MEM1_free(p);
}

unsigned int MEM2_freesize()
{
	return g_mem2gp.FreeSize();
}

// these wrap's are used when malloc, calloc, memalign, free are called in wiiflow.
// they decide based on if the size >= mem2_prio_size (4k) to use mem2 or mem1. using the __real means to use mem1 because MALLOC_MEM2 = 0.
void *__wrap_malloc(size_t size)
{
	void *p;
	if(size >= MEM2_PRIORITY_SIZE)
	{
		p = g_mem2gp.Alloc(size);
		if(p != 0) 
			return p;
		return __real_malloc(size);
	}
	p = __real_malloc(size);
	if(p != 0)
		return p;
	return g_mem2gp.Alloc(size);
}

void *__wrap_calloc(size_t n, size_t size)
{
	void *p;
	if((n * size) >= MEM2_PRIORITY_SIZE)
	{
		p = g_mem2gp.Alloc(n * size);
		if (p != 0)
		{
			memset(p, 0, n * size);
			return p;
		}
		return __real_calloc(n, size);
	}

	p = __real_calloc(n, size);
	if (p != 0) return p;

	p = g_mem2gp.Alloc(n * size);
	if (p != 0)
		memset(p, 0, n * size);
	return p;
}

void *__wrap_memalign(size_t a, size_t size)
{
	void *p;
	if(size >= MEM2_PRIORITY_SIZE)
	{
		if(a <= 32 && 32 % a == 0)
		{
			p = g_mem2gp.Alloc(size);
			if (p != 0)
				return p;
		}
		return __real_memalign(a, size);
	}
	p = __real_memalign(a, size);
	if(p != 0 || a > 32 || 32 % a != 0)
		return p;

	return g_mem2gp.Alloc(size);
}

void __wrap_free(void *p)
{
	if(!p)
		return;

	if(((u32)p & 0x10000000) != 0)
	{
		if(p >= MEM2_start)
			g_mem2gp.Free(p, __builtin_return_address(0), __builtin_return_address(1));
		else
			g_mem2lo.Free(p);
	}
	else
		MEM1_free(p);
}

void *__wrap_realloc(void *p, size_t size)
{
	void *n;
	// ptr from mem2
	if(((u32)p & 0x10000000) != 0 || (p == 0 && size > MEM2_PRIORITY_SIZE))
	{
		n = g_mem2gp.ReAlloc(p, size);
		if(n != 0 || size == 0)// size 0: ReAlloc freed p
			return n;
		/* no room in MEM2: p is still allocated, move it to MEM1 */
		n = __real_malloc(size);
		if(n == 0)
			return 0;
		if(p != 0)
		{
			memcpy(n, p, MEM2_usableSize(p) < size ? MEM2_usableSize(p) : size);
			g_mem2gp.Free(p);
		}
		return n;
	}
	// ptr from malloc
	n = __real_realloc(p, size);
	if(n != 0)
		return n;
	n = g_mem2gp.Alloc(size);
	if(n == 0)
		return 0;
	if(p != 0)
	{
		memcpy(n, p, __real_malloc_usable_size(p) < size ? __real_malloc_usable_size(p) : size);
		__real_free(p);
	}
	return n;
}

size_t __wrap_malloc_usable_size(void *p)
{
	if(((u32)p & 0x10000000) != 0)
	{
		if(p >= MEM2_start)
			return g_mem2gp.MemBlockSize(p);
		else
			return g_mem2lo.MemBlockSize(p);
	}
	return __real_malloc_usable_size(p);
}

} ///extern "C"
