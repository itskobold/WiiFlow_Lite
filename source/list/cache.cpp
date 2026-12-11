#include "cache.hpp"
#include "types.h"

CCache::CCache(vector<dir_discHdr> &list, string path, CMode mode)
{
	filename = path;
	//gprintf("Opening DB: %s\n", filename.c_str());

	cache = fopen(filename.c_str(), io[mode]);
	if(!cache) return;

	switch(mode)
	{
		case LOAD:
			LoadAll(list);
			break;
		case SAVE:
			SaveAll(list);
			break;
		default:
			return;
	}
}

CCache::~CCache()
{
	//gprintf("Closing DB: %s\n", filename.c_str());
	if(cache) fclose(cache);
	cache = NULL;
}

void CCache::SaveAll(vector<dir_discHdr> list)
{
	//gprintf("Updating DB: %s\n", filename.c_str());
	if(!cache || list.empty()) return;
	fwrite((void *)&list[0], 1, list.size() * sizeof(dir_discHdr), cache);
}

void CCache::LoadAll(vector<dir_discHdr> &list)
{
	if(!cache) return;

	//gprintf("Loading DB: %s\n", filename.c_str());

	dir_discHdr tmp;
	fseek(cache, 0, SEEK_END);
	u64 fileSize = ftell(cache);
	fseek(cache, 0, SEEK_SET);

	/* The file is a bare array of entries (kept that way so other WiiFlow builds can still
	   read it). A size that isn't a whole number of entries means a truncated file or a
	   different layout: load nothing, and the caller deletes and rebuilds the cache. */
	if(fileSize == 0 || fileSize % sizeof(dir_discHdr) != 0)
		return;
	u32 count = (u32)(fileSize / sizeof(dir_discHdr));
	size_t first = list.size();
	
	list.reserve(count + list.size());
	for(u32 i = 0; i < count; i++)
	{
		//gprintf("Fetching Item number %u in DB: %s\n", index, filename.c_str());
		fseek(cache, i * sizeof(dir_discHdr), SEEK_SET);
		if(fread((void *)&tmp, 1, sizeof(dir_discHdr), cache) != sizeof(dir_discHdr) || tmp.type >= TYPE_END)
		{
			list.resize(first);// unreadable or not a cache entry: drop this file's entries
			return;
		}
		/* never trust the strings to be terminated */
		tmp.id[sizeof(tmp.id) - 1] = '\0';
		tmp.path[sizeof(tmp.path) - 1] = '\0';
		tmp.title[(sizeof(tmp.title) / sizeof(tmp.title[0])) - 1] = L'\0';
		//gprintf("Path %s\n", tmp.path);
		list.push_back(tmp);
	}
}
