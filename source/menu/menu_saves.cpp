/* Every save on the saves drive (USB, [GENERAL] usb_saves, on by default), for easy backing up.

   The drive (its first partition, usb1:/) holds, in its WIIFLOW PROFILES folder (USB_PROFILES_DIR),
   a folder for each user and the Guest (menu_users.cpp), with the master copy of their:
     Wii/<ID4> <title>/        a Wii game's saves, one slot (folder) for each way it's played:
         Game/                 the game itself
         Mod - <xml>/          each Riivolution mod (Friivolution leaves the save to WiiFlow)
         App - <folder>/       each game app (Project+, CTGP-R: see menu_game_apps.cpp)
         <slot>.attr           each file's NAND owner and permissions
     GameCube/<ID4>.raw        Nintendont's memory cards, made by Nintendont itself: Slot A, and
     GameCube/<ID4>_B.raw      Slot B
     GameCube/Hacks/<ID6>.raw  a modified disc image's own cards (titles.ini gives it a parent),
     GameCube/Hacks/<ID6>_B.raw  Slot A and Slot B
     GameCube/Cards/<name>.raw the Slot B card library, chosen per game in its settings (in place
                               of the game's own Slot B card)
     Channels/<ID4> <title>/   each WiiWare/VC channel's save (its emuNAND data folder)
     <console>/saves ...       the emulators' save folders, written there by the emulators
   and beside the users, for all of them:
     Deleted/<user>/           the last users deleted (menu_users.cpp), as they were
     Deleted/titles.txt        the channels and game apps they had a save of: one that's still on an
                               emuNAND isn't from before the profiles
     nands/                    the emuNANDs: the installed channels, the Miis, and as a working copy
                               the save of whoever played each title last
     Real NAND/<ID4>.txt       whose save is on the console's NAND now, "<user>|game", "<user>|mod:<xml>"
                               or "<user>|app:<folder>" ("" = nobody's)
     Miis/                     the console's own Miis, before the emuNAND's replaced them
                               (only with [CHANNELS] emunand_miis_only=yes)
   Nothing that saves there starts without the drive. A save found on a NAND that no profile has
   (from before the profiles) is the Guest's; a user who hasn't played something starts without one.

   Where each plays from, and how it gets there:
   - A Wii game uses its save on the console's NAND. Before it (a mod, an app) starts, the save of
     what starts is put on the NAND (a slot that has none yet starts as a copy of the game's);
     afterwards the NAND's save is copied back to its slot, only the files that changed. The first
     time, the save already on the NAND becomes the game's. A game started with save emulation
     uses the SD's emuNAND instead, and isn't swapped.
   - A channel plays from the channel emuNAND (and Project+ from its own): the user's save is put
     there before it starts (only the files that differ), and copied back after. The emulators and
     Nintendont (the user's forks) save on the drive themselves, in the folder WiiFlow gives them.
   "After" is when WiiFlow starts next. Copies back still owed are listed in
   <settings>/usb_saves_pending.txt; one that couldn't be done (no drive) is done before that game
   starts again, so a save is never overwritten by an older one.
   With usb_saves off, the Wii slots are kept on the saves emuNAND on the SD instead, and nothing
   else is copied. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <dirent.h>
#include <sys/stat.h>
#include <algorithm>

#include "menu.hpp"
#include "fileOps/fileOps.h"
#include "loader/sys.h"
#include "loader/utils.h"
#include "channel/nand.hpp"

#define SAVE_OWNER_GAME		"game"
#define SAVE_MARKER_FILE	"real_nand.txt"
#define SAVE_BLOCK			0x8000
#define USB_SAVES_DEV		USB1
#define USB_REAL_NAND_DIR	"Real NAND"
#define USB_PENDING_FILE	"usb_saves_pending.txt"
#define PENDING_WII			"wii|"
#define PENDING_WII_EMU		"wiiemu|"// a game with full save emulation: its save on the saves emuNAND

/* NAND names may hold characters FAT doesn't allow: escaped as on every emuNAND (Nand::__FATify) */
static const char *const nandEsc[][2] = { { "\"", "&qt;" }, { "*", "&st;" }, { ":", "&cl;" },
	{ "<", "&lt;" }, { ">", "&gt;" }, { "?", "&qm;" }, { "|", "&vb;" } };

static string fatName(const string &nandName)
{
	string out;
	for(size_t i = 0; i < nandName.size(); ++i)
	{
		const char *esc = NULL;
		for(size_t k = 0; k < ARRAY_SIZE(nandEsc) && esc == NULL; ++k)
			if(nandName[i] == nandEsc[k][0][0])
				esc = nandEsc[k][1];
		if(esc != NULL)
			out += esc;
		else
			out += nandName[i];
	}
	return out;
}

static string nandName(const char *fat)
{
	string out;
	for(const char *c = fat; *c; ++c)
	{
		bool done = false;
		for(size_t k = 0; k < ARRAY_SIZE(nandEsc) && !done; ++k)
			if(strncmp(c, nandEsc[k][1], 4) == 0)
			{
				out += nandEsc[k][0][0];
				c += 3;
				done = true;
			}
		if(!done)
			out += *c;
	}
	return out;
}

/* The bar under the wait animation (CVideo::setWaitProgress), for the copies below: a part of it
   (from..to) for each step, filled as that step's bytes go by. Outside a step they aren't counted. */
static float barFrom = 0.f, barTo = 0.f;
static u32 barTotal = 0, barDone = 0;

static void barStep(float from, float to, u32 bytes)
{
	barFrom = from;
	barTo = to;
	barTotal = bytes;
	barDone = 0;
	m_vid.setWaitProgress(from);
}

static void barAdd(u32 bytes)
{
	if(barTotal == 0)
		return;
	barDone = bytes < barTotal - barDone ? barDone + bytes : barTotal;
	m_vid.setWaitProgress(barFrom + (barTo - barFrom) * ((float)barDone / (float)barTotal));
}

/* the bar goes; the animation stays until hideWaitMessage */
static void barEnd(void)
{
	barTotal = 0;
	m_vid.setWaitProgress(-1.f);
}

/* bytes in a NAND folder (whole clusters), and in a folder of the card or drive */
static u32 nandDirBytes(const string &path)
{
	u32 clusters = 0, inodes = 0;
	return ISFS_GetUsage(path.c_str(), &clusters, &inodes) >= 0 ? clusters * 0x4000 : 0;
}

static u32 cardDirBytes(const string &path)
{
	u32 total = 0;
	DIR *dir = opendir(path.c_str());
	if(dir == NULL)
		return 0;
	struct dirent *ent;
	while((ent = readdir(dir)) != NULL)
	{
		if(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
			continue;
		string file = path + "/" + ent->d_name;
		struct stat st;
		if(ent->d_type == DT_DIR)
			total += cardDirBytes(file);
		else if(stat(file.c_str(), &st) == 0)
			total += st.st_size;
	}
	closedir(dir);
	return total;
}

/* the entries of a NAND folder; false if it can't be read. A missing folder has none. */
static bool nandList(const string &path, vector<string> &names)
{
	names.clear();
	u32 count = 0;
	s32 ret = ISFS_ReadDir(path.c_str(), NULL, &count);
	if(ret < 0)
		return ret == -106;// ENOENT: a game never played
	if(count == 0)
		return true;
	u32 len = ALIGN32(count * (ISFS_MAXPATH + 1));
	char *buf = (char *)memalign(32, len);
	if(buf == NULL)
		return false;
	memset(buf, 0, len);
	ret = ISFS_ReadDir(path.c_str(), buf, &count);
	if(ret >= 0)
	{
		char *p = buf;
		for(u32 i = 0; i < count; ++i)
		{
			names.push_back(string(p));
			p += strlen(p) + 1;
		}
	}
	free(buf);
	return ret >= 0;
}

static bool nandIsDir(const string &path)
{
	u32 count = 0;
	return ISFS_ReadDir(path.c_str(), NULL, &count) >= 0;
}

/* a whole NAND file; NULL on error */
static u8 *nandReadFile(const string &path, u32 &size)
{
	size = 0;
	s32 fd = ISFS_Open(path.c_str(), ISFS_OPEN_READ);
	if(fd < 0)
		return NULL;
	fstats *st = (fstats *)memalign(32, ALIGN32(sizeof(fstats)));
	u8 *data = NULL;
	if(st != NULL && ISFS_GetFileStats(fd, st) >= 0)
	{
		u32 len = st->file_length;
		data = (u8 *)memalign(32, ALIGN32(len > 0 ? len : 1));
		u32 done = 0;
		while(data != NULL && done < len)
		{
			u32 n = len - done < SAVE_BLOCK ? len - done : SAVE_BLOCK;
			if(ISFS_Read(fd, data + done, n) != (s32)n)
			{
				free(data);
				data = NULL;
			}
			else
			{
				done += n;
				barAdd(n);
			}
		}
		size = len;
	}
	if(st != NULL)
		free(st);
	ISFS_Close(fd);
	return data;
}

/* the card file holds exactly these bytes? */
static bool sameFile(const string &fat, const u8 *data, u32 size)
{
	u32 have = 0;
	if(!fsop_GetFileSizeBytes(fat.c_str(), &have) || have != size)
		return false;
	u8 *old = fsop_ReadFile(fat.c_str(), &have);
	if(old == NULL)
		return size == 0;
	bool same = have == size && memcmp(old, data, size) == 0;
	free(old);
	return same;
}

/* Makes the card folder a copy of the NAND folder: writes only the files that differ, deletes
   what the NAND doesn't have. attrs gets "relpath uid gid attr op gp xp" lines. */
static bool mirrorNandToCard(const string &nand, const string &fat, const string &rel, string &attrs)
{
	vector<string> names;
	if(!nandList(nand, names) || !fsop_MakeFolder(fat.c_str()))
	{
		gprintf("Saves: can't read %s or make %s\n", nand.c_str(), fat.c_str());
		return false;
	}
	vector<string> kept;
	for(size_t i = 0; i < names.size(); ++i)
	{
		string src = nand + "/" + names[i];
		string name = fatName(names[i]);
		string dst = fat + "/" + name;
		string relName = rel.empty() ? name : rel + "/" + name;
		kept.push_back(name);
		u32 uid = 0;
		u16 gid = 0;
		u8 attr = 0, op = 3, gp = 3, xp = 3;
		if(ISFS_GetAttr(src.c_str(), &uid, &gid, &attr, &op, &gp, &xp) >= 0)
			attrs += sfmt("%s %08x %04x %u %u %u %u\n", relName.c_str(), uid, gid, attr, op, gp, xp);
		if(nandIsDir(src))
		{
			if(!mirrorNandToCard(src, dst, relName, attrs))
				return false;
			continue;
		}
		u32 size = 0;
		u8 *data = nandReadFile(src, size);
		if(data == NULL)
		{
			gprintf("Saves: can't read %s\n", src.c_str());
			return false;
		}
		bool ok = sameFile(dst, data, size) || fsop_WriteFile(dst.c_str(), data, size);
		free(data);
		if(!ok)
		{
			gprintf("Saves: can't write %s\n", dst.c_str());
			return false;
		}
	}
	/* what the NAND no longer has */
	DIR *dir = opendir(fat.c_str());
	if(dir == NULL)
		return false;
	vector<string> extra;
	struct dirent *ent;
	while((ent = readdir(dir)) != NULL)
	{
		if(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
			continue;
		bool found = false;
		for(size_t k = 0; k < kept.size() && !found; ++k)
			found = strcasecmp(kept[k].c_str(), ent->d_name) == 0;
		if(!found)
			extra.push_back(fat + "/" + ent->d_name);
	}
	closedir(dir);
	for(size_t k = 0; k < extra.size(); ++k)
	{
		if(fsop_FolderExist(extra[k].c_str()))
			fsop_deleteFolder(extra[k].c_str());
		else
			fsop_deleteFile(extra[k].c_str());
	}
	return true;
}

/* empties a NAND folder (the folder itself stays, with its owner and permissions) */
static bool clearNandDir(const string &nand)
{
	vector<string> names;
	if(!nandList(nand, names))
		return false;
	for(size_t i = 0; i < names.size(); ++i)
		if(ISFS_Delete((nand + "/" + names[i]).c_str()) < 0)
			return false;
	return true;
}

struct NandAttr { u32 uid; u16 gid; u8 attr, op, gp, xp; bool known; };

static NandAttr findAttr(const string &attrs, const string &relName)
{
	NandAttr a = { 0, 0, 0, 3, 3, 3, false };
	size_t pos = 0;
	while(pos < attrs.size())
	{
		size_t end = attrs.find('\n', pos);
		string line = attrs.substr(pos, end == string::npos ? string::npos : end - pos);
		pos = end == string::npos ? attrs.size() : end + 1;
		char n[256];
		unsigned int uid, gid, attr, op, gp, xp;
		if(sscanf(line.c_str(), "%255s %x %x %u %u %u %u", n, &uid, &gid, &attr, &op, &gp, &xp) == 7 && relName == n)
		{
			a.uid = uid; a.gid = gid; a.attr = attr; a.op = op; a.gp = gp; a.xp = xp; a.known = true;
			break;
		}
	}
	return a;
}

/* card folder -> NAND folder (which exists and is empty), recursively */
static bool copyCardToNand(const string &fat, const string &nand, const string &rel, const string &attrs)
{
	DIR *dir = opendir(fat.c_str());
	if(dir == NULL)
		return false;
	u8 *buffer = (u8 *)memalign(32, SAVE_BLOCK);
	bool ok = buffer != NULL;
	struct dirent *ent;
	while(ok && (ent = readdir(dir)) != NULL)
	{
		if(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
			continue;
		string src = fat + "/" + ent->d_name;
		string dst = nand + "/" + nandName(ent->d_name);
		string relName = rel.empty() ? string(ent->d_name) : rel + "/" + ent->d_name;
		if(dst.size() >= ISFS_MAXPATH)
		{
			ok = false;
			break;
		}
		NandAttr a = findAttr(attrs, relName);
		if(ent->d_type == DT_DIR)
			ok = ISFS_CreateDir(dst.c_str(), a.attr, 3, 3, 3) >= 0 && copyCardToNand(src, dst, relName, attrs);
		else
		{
			/* readable and writable by all at first: the game opens it even if its owner can't be set */
			FILE *f = fopen(src.c_str(), "rb");
			s32 fd = -1;
			if(f != NULL && ISFS_CreateFile(dst.c_str(), a.attr, 3, 3, 3) >= 0)
				fd = ISFS_Open(dst.c_str(), ISFS_OPEN_RW);
			if(f == NULL || fd < 0)
				ok = false;
			size_t n;
			while(ok && (n = fread(buffer, 1, SAVE_BLOCK, f)) > 0)
			{
				if(ISFS_Write(fd, buffer, n) != (s32)n)
					ok = false;
				barAdd(n);
			}
			if(ok && ferror(f))
				ok = false;
			if(fd >= 0)
				ISFS_Close(fd);
			if(f != NULL)
				fclose(f);
		}
		/* the owner and permissions it had */
		if(ok && a.known)
			ISFS_SetAttr(dst.c_str(), a.uid, a.gid, a.attr, a.op, a.gp, a.xp);
		if(!ok)
			gprintf("Saves: can't put %s on the NAND\n", dst.c_str());
	}
	closedir(dir);
	if(buffer != NULL)
		free(buffer);
	return ok;
}

static bool copyCardFile(const string &from, const string &to)
{
	u32 size = 0;
	u8 *data = fsop_ReadFile(from.c_str(), &size);
	bool ok = (data != NULL || size == 0) && fsop_WriteFile(to.c_str(), data, size);
	if(data != NULL)
		free(data);
	return ok;
}

/* card folder -> card folder, a plain copy */
static bool copyCardDir(const string &from, const string &to)
{
	if(!fsop_MakeFolder(to.c_str()))
		return false;
	DIR *dir = opendir(from.c_str());
	if(dir == NULL)
		return false;
	bool ok = true;
	struct dirent *ent;
	while(ok && (ent = readdir(dir)) != NULL)
	{
		if(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
			continue;
		string src = from + "/" + ent->d_name, dst = to + "/" + ent->d_name;
		if(ent->d_type == DT_DIR)
			ok = copyCardDir(src, dst);
		else
			ok = copyCardFile(src, dst);
	}
	closedir(dir);
	return ok;
}

static string readText(const string &path)
{
	u32 size = 0;
	u8 *m = fsop_ReadFile(path.c_str(), &size);
	if(m == NULL)
		return string();
	string s((const char *)m, size);
	free(m);
	while(!s.empty() && strchr("\r\n \t", s[s.size() - 1]) != NULL)
		s.erase(s.size() - 1);
	return s;
}

static bool writeText(const string &path, const string &s)
{
	string line = s + "\n";
	return fsop_WriteFile(path.c_str(), line.c_str(), line.size());
}

static u32 titleLow(const char *id)
{
	return ((u32)(u8)id[0] << 24) | ((u32)(u8)id[1] << 16) | ((u32)(u8)id[2] << 8) | (u32)(u8)id[3];
}


static bool sameCardFile(const string &a, const string &b)
{
	struct stat sa, sb;
	if(stat(a.c_str(), &sa) != 0 || stat(b.c_str(), &sb) != 0 || sa.st_size != sb.st_size)
		return false;
	u32 sizeA = 0, sizeB = 0;
	u8 *da = fsop_ReadFile(a.c_str(), &sizeA);
	u8 *db = fsop_ReadFile(b.c_str(), &sizeB);
	bool same = sizeA == sizeB && (sizeA == 0 || (da != NULL && db != NULL && memcmp(da, db, sizeA) == 0));
	if(da != NULL)
		free(da);
	if(db != NULL)
		free(db);
	return same;
}

/* card folder -> card folder: to becomes a copy of from, writing only the files that differ */
static bool mirrorCardDir(const string &from, const string &to)
{
	if(!fsop_MakeFolder(to.c_str()))
		return false;
	vector<string> names;
	DIR *dir = opendir(from.c_str());
	if(dir == NULL)
		return false;
	bool ok = true;
	struct dirent *ent;
	while((ent = readdir(dir)) != NULL)
	{
		if(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
			continue;
		/* macOS's ._ files (AppleDouble metadata from copies made on a Mac) are no NAND data: never copied, and
		   the copy's own are removed below. Names up to 12 characters are visible to games through the cIOS. */
		if(strncmp(ent->d_name, "._", 2) == 0)
			continue;
		names.push_back(ent->d_name);
		string src = from + "/" + ent->d_name, dst = to + "/" + ent->d_name;
		if(ent->d_type == DT_DIR)
		{
			if(!fsop_FolderExist(dst.c_str()) && fsop_FileExist(dst.c_str()))
				fsop_deleteFile(dst.c_str());
			ok = mirrorCardDir(src, dst) && ok;
		}
		else
		{
			if(!sameCardFile(src, dst))
			{
				if(fsop_FolderExist(dst.c_str()))
					fsop_deleteFolder(dst.c_str());
				ok = copyCardFile(src, dst) && ok;
			}
			struct stat st;
			if(barTotal != 0 && stat(src.c_str(), &st) == 0)
				barAdd(st.st_size);
		}
	}
	closedir(dir);
	/* what's no longer there */
	vector<string> extra;
	dir = opendir(to.c_str());
	if(dir == NULL)
		return false;
	while((ent = readdir(dir)) != NULL)
		if(strcmp(ent->d_name, ".") != 0 && strcmp(ent->d_name, "..") != 0
				&& std::find(names.begin(), names.end(), string(ent->d_name)) == names.end())
			extra.push_back(to + "/" + ent->d_name);
	closedir(dir);
	for(size_t i = 0; i < extra.size(); ++i)
	{
		if(fsop_FolderExist(extra[i].c_str()))
			fsop_deleteFolder(extra[i].c_str());
		else
			fsop_deleteFile(extra[i].c_str());
	}
	return ok;
}

/* "game" -> Game, "app:<folder>" -> App - <folder>, "mod:<xml>" -> Mod - <xml> */
static string slotName(const string &owner)
{
	string s;
	if(owner == SAVE_OWNER_GAME)
		return "Game";
	else if(owner.compare(0, 4, "app:") == 0)
		s = "App - " + owner.substr(4);
	else if(owner.compare(0, 4, "mod:") == 0)
		s = "Mod - " + owner.substr(4);
	else
		s = "Other - " + owner;
	for(size_t i = 0; i < s.size(); ++i)
		if(strchr("\\/:*?\"<>|", s[i]) != NULL)
			s[i] = '_';
	return s;
}

/* whose saves are used: the logged in user's, the Guest's with nobody logged in */
static string savesUser = USERS_GUEST;

static string profilesRoot(void)
{
	return sfmt("%s:/" USB_PROFILES_DIR, DeviceName[USB_SAVES_DEV]);
}

static string userRoot(const string &user)
{
	return profilesRoot() + "/" + user;
}

static string usbRoot(void)
{
	return userRoot(savesUser);
}

/* a user's folders, as every profile has them */
static bool makeUserFolders(const string &user)
{
	static const char *dirs[] = { "Channels", "Game Boy/cheats", "Game Boy/saves", "GameCube/Cards", "GameCube/Hacks",
		"Genesis/saves", "N64/saves", "NES/cheats", "NES/saves", "PS1/saves", "PS1/savestates", "SNES/cheats", "SNES/saves", "Wii" };
	bool ok = true;
	for(size_t i = 0; i < ARRAY_SIZE(dirs); ++i)
		ok = fsop_MakeFolder((userRoot(user) + "/" + dirs[i]).c_str()) && ok;
	return ok;
}

void CMenu::_setSavesUser(const string &user)
{
	savesUser = user;
	if(_usbSavesOn() && !makeUserFolders(user))
		gprintf("Saves: %s's folders can't be made\n", user.c_str());
}

const string &CMenu::_savesUser(void)
{
	return savesUser;
}

/* the user's folder as Nintendont and the emulators take it, without the drive */
string CMenu::_savesPath(void)
{
	return "/" USB_PROFILES_DIR "/" + savesUser;
}

/* the game's title folder on an emuNAND (as nandTitleDir) */
static string emuTitleDir(const string &root, const char *id4)
{
	string dir4 = root + sfmt("/title/00010004/%08x", titleLow(id4));
	if(fsop_FolderExist(dir4.c_str()))
		return dir4;
	return root + sfmt("/title/00010000/%08x", titleLow(id4));
}

/* The drive's folder of a game: the one in base starting with its ID, else (title given) a new
   "<ID4> <title>". "" if there's none and no title. */
static string usbTitleDir(const string &base, const char *id4, const wchar_t *title)
{
	DIR *dir = opendir(base.c_str());
	if(dir != NULL)
	{
		struct dirent *ent;
		string found;
		while(found.empty() && (ent = readdir(dir)) != NULL)
			if(ent->d_type == DT_DIR && strncasecmp(ent->d_name, id4, 4) == 0
					&& (ent->d_name[4] == '\0' || ent->d_name[4] == ' '))
				found = ent->d_name;
		closedir(dir);
		if(!found.empty())
			return base + "/" + found;
	}
	if(title == NULL)
		return string();
	string name;
	for(int i = 0; i < 64 && title[i] != 0 && name.size() < 48; ++i)
	{
		wchar_t c = title[i];
		if(c >= 0x20 && c < 0x7F && strchr("\\/:*?\"<>|", (char)c) == NULL)
			name += (char)c;
	}
	while(!name.empty() && (name[name.size() - 1] == ' ' || name[name.size() - 1] == '.'))
		name.erase(name.size() - 1);
	return base + "/" + string(id4, 4) + (name.empty() ? "" : " " + name);
}

/* the game's title folder on the NAND: 00010004 (games with a channel part, e.g. Mario Kart
   Wii) if it's there, else 00010000 */
static string nandTitleDir(const char *id4)
{
	string dir4 = sfmt("/title/00010004/%08x", titleLow(id4));
	if(nandIsDir(dir4))
		return dir4;
	return sfmt("/title/00010000/%08x", titleLow(id4));
}

static vector<string> readPending(const string &file)
{
	return stringToVector(readText(file), '\n');
}

static void writePending(const string &file, const vector<string> &lines)
{
	vector<string> keep;
	for(size_t i = 0; i < lines.size(); ++i)
		if(!lines[i].empty() && std::find(keep.begin(), keep.end(), lines[i]) == keep.end())
			keep.push_back(lines[i]);
	if(keep.empty())
	{
		fsop_deleteFile(file.c_str());
		return;
	}
	string s;
	for(size_t i = 0; i < keep.size(); ++i)
		s += keep[i] + "\n";
	fsop_WriteFile(file.c_str(), s.c_str(), s.size());
}

bool CMenu::_usbSavesOn(void)
{
	return !isWiiVC && m_cfg.getBool("GENERAL", "usb_saves", true);
}

/* at start: mount the drive if WiiFlow didn't (sd_only); a flash drive is quick to answer */
void CMenu::_mountUsbSaves(void)
{
	if(!_usbSavesOn() || DeviceHandle.IsInserted(USB_SAVES_DEV))
		return;
	DeviceHandle.SetMountUSB(true);
	DeviceHandle.MountAllUSB(4);
}

/* a marker's "<user>|<owner>" */
static void splitMarker(const string &text, string &user, string &owner)
{
	const size_t bar = text.find('|');
	user = bar == string::npos ? string(USERS_GUEST) : text.substr(0, bar);
	owner = bar == string::npos ? text : text.substr(bar + 1);
}

/* --- a user renamed or deleted (menu_users.cpp) --- */

/* A folder's files to another place. The folders are made there and not moved: libfat leaves a moved
   folder's ".." where it was. Can go on where it was interrupted.
   all: a file that can't be moved doesn't stop the others. */
static bool moveTree(const string &from, const string &to, bool all = false)
{
	if(!fsop_MakeFolder(to.c_str()))
		return false;
	DIR *dir = opendir(from.c_str());
	if(dir == NULL)
		return false;
	vector<string> dirs, files;
	struct dirent *ent;
	while((ent = readdir(dir)) != NULL)
		if(strcmp(ent->d_name, ".") != 0 && strcmp(ent->d_name, "..") != 0)
			(ent->d_type == DT_DIR ? dirs : files).push_back(ent->d_name);
	closedir(dir);
	bool ok = true;
	for(size_t i = 0; i < files.size() && (ok || all); ++i)
		ok = rename((from + "/" + files[i]).c_str(), (to + "/" + files[i]).c_str()) == 0 && ok;
	for(size_t i = 0; i < dirs.size() && (ok || all); ++i)
		ok = moveTree(from + "/" + dirs[i], to + "/" + dirs[i], all) && ok;
	return ok && rmdir(from.c_str()) == 0;
}

/* The saves noted as from's (on the NAND, and copies back still owed) are to's now; to "": nobody's */
static void reassignSaves(const string &pendingFile, const string &from, const string &to)
{
	const string markers = profilesRoot() + "/" USB_REAL_NAND_DIR;
	vector<string> names;
	DIR *dir = opendir(markers.c_str());
	if(dir != NULL)
	{
		struct dirent *ent;
		while((ent = readdir(dir)) != NULL)
			if(ent->d_type != DT_DIR && ent->d_name[0] != '.')
				names.push_back(ent->d_name);
		closedir(dir);
	}
	string user, owner;
	for(size_t i = 0; i < names.size(); ++i)
	{
		splitMarker(readText(markers + "/" + names[i]), user, owner);
		if(user == from && !owner.empty())
			writeText(markers + "/" + names[i], to.empty() ? string() : to + "|" + owner);
	}
	const vector<string> pending = readPending(pendingFile);
	const string root = userRoot(from) + "/";
	vector<string> left;
	bool changed = false;
	for(size_t i = 0; i < pending.size(); ++i)
	{
		string line = pending[i];
		const size_t bar = line.rfind('|');// what's after it: the user, or their folder
		if(bar != string::npos)
		{
			const string what = line.substr(bar + 1);
			const bool emu = line.compare(0, strlen(PENDING_WII_EMU), PENDING_WII_EMU) == 0;
			if(emu ? what == from : what.compare(0, root.size(), root) == 0)
			{
				changed = true;
				if(to.empty())
					continue;
				line = line.substr(0, bar + 1) + (emu ? to : userRoot(to) + "/" + what.substr(root.size()));
			}
		}
		left.push_back(line);
	}
	if(changed)
		writePending(pendingFile, left);
}

/* a deleted user's titles that are used on an emuNAND, to USB_TITLES_FILE (see anyProfileHas) */
#define USB_TITLES_FILE		USERS_DELETED "/titles.txt"
static string titleLine(const char *base, const char *id4, const string &sub)
{
	return string(base) + "|" + upperCase(string(id4, 4)) + "|" + sub;
}

static vector<string> subFolders(const string &path)
{
	vector<string> names;
	DIR *dir = opendir(path.c_str());
	if(dir == NULL)
		return names;
	struct dirent *ent;
	while((ent = readdir(dir)) != NULL)
		if(ent->d_type == DT_DIR && ent->d_name[0] != '.')
			names.push_back(ent->d_name);
	closedir(dir);
	return names;
}

static void noteTitles(const string &user)
{
	const string file = profilesRoot() + "/" USB_TITLES_FILE;
	vector<string> lines = readPending(file);
	const vector<string> channels = subFolders(userRoot(user) + "/Channels"), games = subFolders(userRoot(user) + "/Wii");
	for(size_t i = 0; i < channels.size(); ++i)
		if(channels[i].size() >= 4)
			lines.push_back(titleLine("/Channels", channels[i].c_str(), ""));
	for(size_t i = 0; i < games.size(); ++i)
	{
		const vector<string> slots = subFolders(userRoot(user) + "/Wii/" + games[i]);
		for(size_t s = 0; s < slots.size(); ++s)
			if(games[i].size() >= 4 && slots[s].compare(0, 4, "App ") == 0)
				lines.push_back(titleLine("/Wii", games[i].c_str(), "/" + slots[s]));
	}
	if(!lines.empty())
		writePending(file, lines);
}

/* A user's folder, and all that's noted of them, to another name, or USERS_DELETED/<name>. It can be
   done again if it was interrupted. false: it's all where it was */
bool CMenu::_moveSaves(const string &from, const string &to)
{
	const string src = userRoot(from), dst = userRoot(to), between = dst + "~";
	const bool deleted = to.compare(0, strlen(USERS_DELETED "/"), USERS_DELETED "/") == 0;
	bool ok = true;
	if(deleted)
	{
		if(fsop_FolderExist(src.c_str()) && !moveTree(src, dst))
		{
			moveTree(dst, src, true);// what was moved, back
			return false;
		}
		noteTitles(to);
	}
	else if(upperCase(from) == upperCase(to))// for FAT the same name: by way of another
	{
		if(fsop_FolderExist(src.c_str()))
			ok = rename(src.c_str(), between.c_str()) == 0;
		if(ok && rename(between.c_str(), dst.c_str()) != 0)
		{
			rename(between.c_str(), src.c_str());
			ok = false;
		}
	}
	else if(fsop_FolderExist(src.c_str()))
		ok = rename(src.c_str(), dst.c_str()) == 0;
	if(ok)
		reassignSaves(m_settingsDir + "/" USB_PENDING_FILE, from, to);
	gprintf("Saves: %s -> %s %s\n", from.c_str(), to.c_str(), ok ? "moved" : "FAILED");
	return ok;
}

/* a deleted user (USERS_DELETED/<name>) for good */
void CMenu::_dropDeleted(const string &user)
{
	const size_t n = strlen(USERS_DELETED "/");
	if(user.size() <= n || user.compare(0, n, USERS_DELETED "/") != 0 || user.find("..") != string::npos || user.find('/', n) != string::npos)
		return;
	reassignSaves(m_settingsDir + "/" USB_PENDING_FILE, user, "");
	if(fsop_FolderExist(userRoot(user).c_str()))
		fsop_deleteFolder(userRoot(user).c_str());
	gprintf("Saves: %s removed\n", user.c_str());
}

/* the drive is there (mounting it if it was plugged in since), with its folders */
bool CMenu::_usbSavesReady(void)
{
	if(!DeviceHandle.IsInserted(USB_SAVES_DEV))
	{
		DeviceHandle.SetMountUSB(true);
		DeviceHandle.MountAllUSB(4);
	}
	if(!DeviceHandle.IsInserted(USB_SAVES_DEV))
		return false;
	return makeUserFolders(savesUser);
}

/* A Wii game's saves folder: on the drive (title given: made if new), or with usb_saves off on
   the saves emuNAND. "" if it can't be used. */
string CMenu::_saveTitleDir(const char *id4, const wchar_t *title)
{
	if(_usbSavesOn())
	{
		if(!DeviceHandle.IsInserted(USB_SAVES_DEV))
			return string();
		return usbTitleDir(usbRoot() + "/Wii", id4, title);
	}
	int part = m_cfg.getInt(WII_DOMAIN, "savepartition", 0);
	if(part < 0 || part >= MAXDEVICES || !DeviceHandle.IsInserted(part))
		return string();
	return sfmt("%s:%s%s", DeviceName[part],
		_nandPath(SAVES_NAND, m_cfg.getString(WII_DOMAIN, "current_save_emunand", "default")).c_str(), nandTitleDir(id4).c_str());
}

/* the saves emuNAND and the channels emuNAND (the master), "" if not usable */
string CMenu::_savesNandRoot(void)
{
	int part = m_cfg.getInt(WII_DOMAIN, "savepartition", 0);
	if(part < 0 || part >= MAXDEVICES || !DeviceHandle.IsInserted(part))
		return string();
	return sfmt("%s:%s", DeviceName[part], _nandPath(SAVES_NAND, m_cfg.getString(WII_DOMAIN, "current_save_emunand", "default")).c_str());
}

string CMenu::_channelsNandRoot(void)
{
	int part = m_cfg.getInt(CHANNEL_DOMAIN, "partition", 1);
	if(part < 0 || part >= MAXDEVICES || !DeviceHandle.IsInserted(part))
		return string();
	return sfmt("%s:%s", DeviceName[part], _nandPath(EMU_NAND, m_cfg.getString(CHANNEL_DOMAIN, "current_emunand", "default")).c_str());
}

/* a played game's save on the saves emuNAND back to its slot ("Game") in dir */
static bool emuSaveToSlot(const string &root, const string &dir, const char *id4)
{
	if(root.empty() || dir.empty())
		return false;
	string data = emuTitleDir(root, id4) + "/data";
	if(!fsop_FolderExist(data.c_str()))
		return true;// it has no save
	bool ok = mirrorCardDir(data, dir + "/" + slotName(SAVE_OWNER_GAME));
	gprintf("Saves: %.4s: emuNAND save copied to %s %s\n", id4, dir.c_str(), ok ? "" : "FAILED");
	return ok;
}

/* where it says whose save of this game is on the NAND */
static string nandMarker(bool usb, const string &dir, const char *id4)
{
	return usb ? profilesRoot() + "/" USB_REAL_NAND_DIR "/" + string(id4, 4) + ".txt" : dir + "/" SAVE_MARKER_FILE;
}

/* The save on the NAND back to its slot (only the files that changed), on the drive in the folder of
   the user it belongs to, else in dir. title names a new folder. false if it couldn't be copied. */
static bool saveFromNand(bool usb, string dir, const char *id4, const wchar_t *title)
{
	const string marker = nandMarker(usb, dir, id4);
	const bool known = fsop_FileExist(marker.c_str());
	const string nandData = nandTitleDir(id4) + "/data";
	string user, owner;
	if(known)
	{
		owner = readText(marker);
		if(owner.empty())
			return true;// none: the NAND holds nobody's save
		if(usb)
			splitMarker(string(owner), user, owner);
	}
	if(usb)
	{
		if(!known)
		{
			vector<string> names;
			if(!nandList(nandData, names))
				return false;
			if(names.empty())
				return true;// never played
			user = USERS_GUEST;// from before the profiles
		}
		dir = usbTitleDir(userRoot(user) + "/Wii", id4, title);
		if(!fsop_MakeFolder((profilesRoot() + "/" USB_REAL_NAND_DIR).c_str()))
			return false;
	}
	if(dir.empty() || !fsop_MakeFolder(dir.c_str()))
		return false;
	if(!known)// the first time the save on the NAND is the game's; if that's there already, it's kept beside it
		owner = fsop_FolderExist((dir + "/" + slotName(SAVE_OWNER_GAME)).c_str()) ? "nand_backup" : SAVE_OWNER_GAME;
	string slot = slotName(owner);
	string attrs;
	if(!mirrorNandToCard(nandData, dir + "/" + slot, "", attrs))
		return false;
	string attrFile = dir + "/" + slot + ".attr";
	if(readText(attrFile) + "\n" != attrs && !attrs.empty())
		fsop_WriteFile(attrFile.c_str(), attrs.c_str(), attrs.size());
	if(!known && !writeText(marker, usb ? user + "|" + owner : owner))
		return false;
	gprintf("Saves: %.4s: NAND save (%s) copied to %s\n", id4, owner.c_str(), dir.c_str());
	return true;
}

/* one copy back, "<SD folder>|<drive folder>": true if done (or nothing to do) */
static bool folderToUsb(const string &line)
{
	size_t bar = line.find('|');
	if(bar == string::npos)
		return true;
	string sd = line.substr(0, bar), usb = line.substr(bar + 1);
	if(usb.compare(0, profilesRoot().size(), profilesRoot()) != 0 || !DeviceHandle.IsInserted(USB_SAVES_DEV))
		return false;
	if(!fsop_FolderExist(sd.c_str()))
		return true;// it has no save
	bool ok = mirrorCardDir(sd, usb);
	gprintf("Saves: %s -> %s %s\n", sd.c_str(), usb.c_str(), ok ? "copied" : "FAILED");
	return ok;
}

/* a "wiiemu|<ID4>|<user>" line's save back to that user's slot */
static bool emuLineToSlot(const string &root, const string &line)
{
	const string rest = line.substr(strlen(PENDING_WII_EMU)), id4 = rest.substr(0, 4);
	const string user = rest.size() > 5 && rest[4] == '|' ? rest.substr(5) : string(USERS_GUEST);
	return emuSaveToSlot(root, usbTitleDir(userRoot(user) + "/Wii", id4.c_str(), NULL), id4.c_str());
}

/* at start: the saves played since back to their master copies */
void CMenu::_savesToUsb(void)
{
	string file = m_settingsDir + "/" USB_PENDING_FILE;
	vector<string> pending = readPending(file), left;
	if(pending.empty())
		return;
	for(size_t i = 0; i < pending.size(); ++i)
	{
		const string &line = pending[i];
		const float from = (float)i / pending.size(), to = (float)(i + 1) / pending.size();
		bool done;
		if(line.compare(0, strlen(PENDING_WII_EMU), PENDING_WII_EMU) == 0)
		{
			string id4 = line.substr(strlen(PENDING_WII_EMU), 4);
			if(id4.size() == 4)
				barStep(from, to, cardDirBytes(emuTitleDir(_savesNandRoot(), id4.c_str()) + "/data"));
			done = id4.size() != 4 || (DeviceHandle.IsInserted(USB_SAVES_DEV) && emuLineToSlot(_savesNandRoot(), line));
		}
		else if(line.compare(0, strlen(PENDING_WII), PENDING_WII) == 0)
		{
			string id4 = line.substr(strlen(PENDING_WII));
			if(id4.size() == 4)
				barStep(from, to, nandDirBytes(nandTitleDir(id4.c_str()) + "/data"));
			const bool usb = _usbSavesOn();
			done = id4.size() != 4 || ((!usb || DeviceHandle.IsInserted(USB_SAVES_DEV))
				&& saveFromNand(usb, usb ? string() : _saveTitleDir(id4.c_str(), NULL), id4.c_str(), NULL));
		}
		else
			done = folderToUsb(line);
		if(!done)
			left.push_back(line);
	}
	barEnd();
	writePending(file, left);
}

/* --- the emuNAND's Miis for everything ([CHANNELS] emunand_miis_only) --- */

/* the console's Miis: every title reads this file, on the emuNAND only under full emulation */
#define MII_DB_SIZE		779968
#define MII_DB_CRC_POS	0x1F1DE	// CRC-16 (XMODEM) of all before it

static bool miiDbValid(const u8 *db, u32 size)
{
	if(db == NULL || size != MII_DB_SIZE || memcmp(db, "RNOD", 4) != 0)
		return false;
	u16 crc = 0;
	for(u32 i = 0; i < MII_DB_CRC_POS; ++i)
	{
		crc ^= db[i] << 8;
		for(int b = 0; b < 8; ++b)
			crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
	}
	return crc == ((db[MII_DB_CRC_POS] << 8) | db[MII_DB_CRC_POS + 1]);
}

/* Writes db over the NAND's Mii file: only the blocks that differ from old (NULL: the file is
   made new). The file is written in place, so it keeps its owner and permissions. */
static bool writeMiiDb(const u8 *db, const u8 *old)
{
	u8 *buffer = (u8 *)memalign(32, SAVE_BLOCK);
	if(buffer == NULL)
		return false;
	if(old == NULL)
	{
		/* these fail if they're there already */
		ISFS_CreateDir("/shared2/menu", 0, 3, 3, 3);
		ISFS_CreateDir("/shared2/menu/FaceLib", 0, 3, 3, 3);
		ISFS_CreateFile(MIIPATH, 0, 3, 3, 3);
	}
	s32 fd = ISFS_Open(MIIPATH, ISFS_OPEN_RW);
	bool ok = fd >= 0;
	for(u32 pos = 0; ok && pos < MII_DB_SIZE; pos += SAVE_BLOCK)
	{
		u32 n = MII_DB_SIZE - pos < SAVE_BLOCK ? MII_DB_SIZE - pos : SAVE_BLOCK;
		barAdd(n);
		if(old != NULL && memcmp(db + pos, old + pos, n) == 0)
			continue;
		memcpy(buffer, db + pos, n);
		ok = ISFS_Seek(fd, pos, SEEK_SET) == (s32)pos && ISFS_Write(fd, buffer, n) == (s32)n;
	}
	if(fd >= 0 && ISFS_Close(fd) < 0)
		ok = false;
	free(buffer);
	return ok;
}

/* Makes the NAND's Miis those of the emuNAND file. What the NAND had is kept in backupDir first:
   real_nand_first.dat (the first time) and real_nand_last.dat (the last one replaced). Nothing is
   written if they're the same, or if the emuNAND's file is missing or damaged. */
static void emuMiisToNand(const string &emuFile, const string &backupDir)
{
	u32 emuSize = 0, realSize = 0, backSize = 0;
	u8 *emu = fsop_ReadFile(emuFile.c_str(), &emuSize);
	if(!miiDbValid(emu, emuSize))
	{
		gprintf("Miis: %s is %s: the NAND's are left alone\n", emuFile.c_str(), emu == NULL ? "missing" : "damaged");
		free(emu);
		return;
	}
	s32 fd = ISFS_Open(MIIPATH, ISFS_OPEN_READ);
	if(fd >= 0)
		ISFS_Close(fd);
	u8 *real = fd >= 0 ? nandReadFile(MIIPATH, realSize) : NULL;
	/* a file that can't be read, or isn't the size it always is, isn't touched */
	if(fd >= 0 ? (real == NULL || realSize != MII_DB_SIZE) : fd != -106)
		gprintf("Miis: the NAND's can't be read (%d, %u bytes): left alone\n", fd, realSize);
	else if(real != NULL && memcmp(real, emu, MII_DB_SIZE) == 0)
		gprintf("Miis: the NAND has the emuNAND's\n");
	else
	{
		bool kept = true;
		barStep(0.f, 1.f, 0);
		if(real != NULL)
		{
			string first = backupDir + "/real_nand_first.dat";
			kept = fsop_MakeFolder(backupDir.c_str())
				&& (fsop_FileExist(first.c_str()) || fsop_WriteFile(first.c_str(), real, realSize))
				&& fsop_WriteFile((backupDir + "/real_nand_last.dat").c_str(), real, realSize);
		}
		if(!kept)
			gprintf("Miis: the NAND's can't be backed up to %s: left alone\n", backupDir.c_str());
		else
		{
			bool ok = false;
			for(int t = 0; t < 2 && !ok; ++t)
			{
				barStep(0.f, 1.f, 2 * MII_DB_SIZE);// written, then read back
				/* the second time, every block */
				bool wrote = t == 0 ? writeMiiDb(emu, real) : writeMiiDb(emu, NULL);
				u8 *back = nandReadFile(MIIPATH, backSize);
				ok = wrote && back != NULL && backSize == MII_DB_SIZE && memcmp(back, emu, MII_DB_SIZE) == 0;
				free(back);
			}
			gprintf("Miis: the emuNAND's put on the NAND: %s\n", ok ? "yes" : "FAILED");
		}
		barEnd();
	}
	free(real);
	free(emu);
}

/* at start, which is after anything that could have changed them on the emuNAND */
void CMenu::_miisToNand(void)
{
	if(!m_cfg.getBool(CHANNEL_DOMAIN, "emunand_miis_only", false) || NandHandle.EmulationEnabled())
		return;
	string root = _channelsNandRoot();
	if(root.empty())
	{
		gprintf("Miis: the emuNAND's drive isn't there: the NAND's are left alone\n");
		return;
	}
	emuMiisToNand(root + MIIPATH, _usbSavesOn() ? profilesRoot() + "/Miis" : m_settingsDir + "/miis");
}

static void addPending(const string &file, const string &line)
{
	vector<string> pending = readPending(file);
	pending.push_back(line);
	writePending(file, pending);
}

/* Puts the save of the Wii game (mod, app) about to start on the NAND. false (and an error
   shown) if it can't: don't start it then. */
bool CMenu::_prepareSave(const dir_discHdr *hdr)
{
	if(hdr == NULL || hdr->type != TYPE_WII_GAME)
		return true;
	if(!_gameAppCodes(_gameApp(hdr)).empty())
		return true;// it has its own saves emuNAND: the NAND's save isn't touched
	const bool usb = _usbSavesOn();
	/* the copies below can take a while: the wait animation, with a bar (an _error takes it away) */
	_showWaitMessage();
	if(usb && !_usbSavesReady())
	{
		_error(_t("errsave3", L"The saves drive (USB) wasn't found, so this didn't start. Plug it in and try again."));
		return false;
	}
	const GameAppEntry *app = _gameApp(hdr);
	const RiivModEntry *mod = app == NULL ? _riivMod(hdr) : NULL;
	string owner = SAVE_OWNER_GAME;
	if(app != NULL)
		owner = "app:" + app->folder;
	else if(mod != NULL)
	{
		string xml = mod->xml;
		size_t dot = xml.rfind('.');
		owner = "mod:" + (dot != string::npos && dot > 0 ? xml.substr(0, dot) : xml);
	}
	string id4 = upperCase(string(hdr->id, 4));
	gprintf("Saves: %s: preparing (saves drive %s)\n", id4.c_str(), usb ? "USB" : "SD");
	string dir = _saveTitleDir(id4.c_str(), hdr->title);
	string marker = nandMarker(usb, dir, id4.c_str());
	const string fullOwner = usb ? savesUser + "|" + owner : owner;
	const wstringEx where = usb ? _t("errsave6", L"the saves drive (USB)") : _t("errsave7", L"the SD card");

	/* 1. the slots up to date with the save on the NAND (also a copy back still owed): the whole
	   bar if that's all there is to do, or the first third */
	const bool swap = dir.empty() || readText(marker) != fullOwner;
	barStep(0.f, swap ? .33f : 1.f, nandDirBytes(nandTitleDir(id4.c_str()) + "/data"));
	if(dir.empty() || !saveFromNand(usb, dir, id4.c_str(), hdr->title) || !fsop_MakeFolder(dir.c_str()))
	{
		_error(wfmt(_fmt("errsave1", L"Couldn't copy the game's save from the NAND to %ls, so it was not started."), where.c_str()));
		return false;
	}
	string pendingFile = m_settingsDir + "/" USB_PENDING_FILE;
	string current = readText(marker);
	barEnd();

	gprintf("Saves: %s: NAND save checked (marker \"%s\")\n", id4.c_str(), current.c_str());
	/* the game itself with save emulation: it uses the emuNAND's save, not the NAND's */
	bool emulated = false;
	if(app == NULL && mod == NULL)
	{
		Config gcfg2;
		gcfg2.load(fmt("%s/" GAME_SETTINGS2_FILENAME, m_settingsDir.c_str()));
		u32 mode = gcfg2.has(hdr->id, "emulate_save") ? gcfg2.getUInt(hdr->id, "emulate_save", 0) : 0;
		emulated = mode == 0 ? m_cfg.getInt(WII_DOMAIN, "save_emulation", 0) > 0 : mode > 1;
		gcfg2.unload();
	}
	if(emulated)
	{
		writeText(marker, "");// the NAND's copy (already in its slot) is nobody's now
		if(!usb)
			return true;// the slots are on the saves emuNAND itself
		wstringEx err;
		string root = _savesNandRoot();
		const string anyone = PENDING_WII_EMU + id4, line = anyone + "|" + savesUser;
		if(root.empty())
			err = wfmt(_fmt("errsave2", L"Couldn't put this game's save on the NAND, so it was not started. The saves are kept on %ls."), where.c_str());
		else
		{
			/* last time's copy back first, or that save would be lost */
			vector<string> pending = readPending(pendingFile);
			vector<string>::iterator it = pending.begin();
			while(it != pending.end() && it->compare(0, anyone.size(), anyone) != 0)// whoever it was
				++it;
			if(it != pending.end())
			{
				if(emuLineToSlot(root, *it))
				{
					pending.erase(it);
					writePending(pendingFile, pending);
				}
				else
					err = wfmt(_fmt("errsave1", L"Couldn't copy the game's save from the NAND to %ls, so it was not started."), where.c_str());
			}
			if(err.empty())
			{
				string data = emuTitleDir(root, id4.c_str()) + "/data";
				string slot = dir + "/" + slotName(SAVE_OWNER_GAME);
				bool ok;
				if(fsop_FolderExist(slot.c_str()))
				{
					barStep(.33f, 1.f, cardDirBytes(slot));
					ok = mirrorCardDir(slot, data);
					barEnd();
				}
				else
				{
					if(fsop_FolderExist(data.c_str()))
						fsop_deleteFolder(data.c_str());
					ok = fsop_MakeFolder(data.c_str());// no save yet
				}
				if(!ok)
					err = wfmt(_fmt("errsave2", L"Couldn't put this game's save on the NAND, so it was not started. The saves are kept on %ls."), where.c_str());
			}
		}
		if(!err.empty())
		{
			_error(err);
			return false;
		}
		addPending(pendingFile, line);
		gprintf("Saves: %s: game's save put on the saves emuNAND\n", id4.c_str());
		return true;
	}
	if(current == fullOwner)
	{
		addPending(pendingFile, PENDING_WII + id4);
		return true;
	}

	/* 2. the save to put on the NAND: one of its own, or (new) a copy of the game's */
	string slot = dir + "/" + slotName(owner);
	if(!fsop_FolderExist(slot.c_str()))
	{
		string gameSlot = dir + "/" + slotName(SAVE_OWNER_GAME);
		bool ok = fsop_FolderExist(gameSlot.c_str()) ? copyCardDir(gameSlot, slot) : fsop_MakeFolder(slot.c_str());
		string gameAttr = gameSlot + ".attr";
		if(ok && fsop_FileExist(gameAttr.c_str()))
			ok = copyCardFile(gameAttr, slot + ".attr");
		if(!ok)
		{
			_error(wfmt(_fmt("errsave2", L"Couldn't put this game's save on the NAND, so it was not started. The saves are kept on %ls."), where.c_str()));
			return false;
		}
	}
	u32 attrSize = 0;
	u8 *attrData = fsop_ReadFile((slot + ".attr").c_str(), &attrSize);
	string attrs = attrData != NULL ? string((const char *)attrData, attrSize) : string();
	if(attrData != NULL)
		free(attrData);

	/* 3. onto the NAND. Meanwhile the NAND's save is nobody's, so a failure can't be copied back
	   over a good save in its slot. */
	if(!writeText(marker, ""))
	{
		_error(wfmt(_fmt("errsave2", L"Couldn't put this game's save on the NAND, so it was not started. The saves are kept on %ls."), where.c_str()));
		return false;
	}
	string titleDir = nandTitleDir(id4.c_str());
	string nandData = titleDir + "/data";
	barStep(.33f, 1.f, cardDirBytes(slot));
	/* nothing to put there and nothing there: left to the game, which makes its folders itself */
	bool ok = (!nandIsDir(nandData) && cardDirBytes(slot) == 0) || ((nandIsDir(titleDir) || ISFS_CreateDir(titleDir.c_str(), 0, 3, 3, 3) >= 0)
		&& (nandIsDir(nandData) || ISFS_CreateDir(nandData.c_str(), 0, 3, 3, 3) >= 0)
		&& clearNandDir(nandData) && copyCardToNand(slot, nandData, "", attrs));
	if(!ok)
	{
		/* put back the save that was there */
		if(!current.empty())
		{
			string user, was = current;
			if(usb)
				splitMarker(current, user, was);
			string back = (usb ? usbTitleDir(userRoot(user) + "/Wii", id4.c_str(), hdr->title) : dir) + "/" + slotName(was);
			u8 *bd = fsop_ReadFile((back + ".attr").c_str(), &attrSize);
			string battrs = bd != NULL ? string((const char *)bd, attrSize) : string();
			if(bd != NULL)
				free(bd);
			if(clearNandDir(nandData) && copyCardToNand(back, nandData, "", battrs))
				writeText(marker, current);
		}
		_error(wfmt(_fmt("errsave2", L"Couldn't put this game's save on the NAND, so it was not started. The saves are kept on %ls."), where.c_str()));
		return false;
	}
	barEnd();
	writeText(marker, fullOwner);
	addPending(pendingFile, PENDING_WII + id4);
	gprintf("Saves: %s: %s's save put on the NAND\n", id4.c_str(), fullOwner.c_str());
	return true;
}

/* the emuNAND data folder of a WiiWare/VC channel started from the emuNAND, "" for anything else */
string CMenu::_channelSaveDir(const dir_discHdr *hdr)
{
	if(hdr == NULL || hdr->type != TYPE_EMUCHANNEL || hdr->settings[0] != 0x00010001)
		return string();
	u64 tid = TITLE_ID(hdr->settings[0], hdr->settings[1]);
	if(tid == HBC_OHBC || tid == HBC_LULZ || tid == HBC_108 || tid == HBC_JODI || tid == HBC_HAXX)
		return string();// started from the real NAND (menu_game_boot.cpp)
	int part = m_cfg.getInt(CHANNEL_DOMAIN, "partition", 1);
	if(part < 0 || part >= MAXDEVICES || !DeviceHandle.IsInserted(part))
		return string();
	return sfmt("%s:%s/title/%08x/%08x/data", DeviceName[part],
		_nandPath(EMU_NAND, m_cfg.getString(CHANNEL_DOMAIN, "current_emunand", "default")).c_str(), hdr->settings[0], hdr->settings[1]);
}

/* The emulator plugins (magic) that save on the drive, by themselves (the user's forks, when
   started with a game): they need it there. */
static const u32 emulatorSaves[] = {
	0x53454761,		// Genesis Plus GX: Genesis/saves
	0x4E4F3634,		// Not64: N64/saves
	0x534e4553,		// Snes9x GX: SNES/saves and cheats
	0x46434555,		// FCE Ultra GX: NES/saves and cheats
	0x56424188,		// VBA GX (GBA): Game Boy/saves and cheats
	0x56424178,		// VBA GX (GB/GBC)
	0x57323434,		// WiiSXRX: PS1/saves and savestates
};

/* the argument that gives them the user's folder (wfctl.h in the emulators), "" for other plugins */
string CMenu::_savesArg(u32 magic)
{
	for(size_t i = 0; i < ARRAY_SIZE(emulatorSaves) && _usbSavesOn(); ++i)
		if(emulatorSaves[i] == magic)
			return "WFSAVES:" + _savesPath();
	return string();
}

/* Does any profile have this title's folder, or did a deleted one? base: "/Wii" or "/Channels", sub: the slot in it, or "" */
static bool anyProfileHas(const char *base, const char *id4, const string &sub)
{
	bool found = false;
	DIR *dir = opendir(profilesRoot().c_str());
	if(dir == NULL)
		return true;// can't tell: nothing is taken for the Guest's
	const vector<string> deleted = readPending(profilesRoot() + "/" USB_TITLES_FILE);
	found = std::find(deleted.begin(), deleted.end(), titleLine(base, id4, sub)) != deleted.end();
	struct dirent *ent;
	while(!found && (ent = readdir(dir)) != NULL)
	{
		if(ent->d_type != DT_DIR || ent->d_name[0] == '.')
			continue;
		const string title = usbTitleDir(userRoot(ent->d_name) + base, id4, NULL);
		found = !title.empty() && fsop_FolderExist((title + sub).c_str());
	}
	closedir(dir);
	return found;
}

/* A title's data folder on an emuNAND (nand), about to be used by the user, whose master copy is in
   their folder (anyProfileHas): a copy back still owed (whoever's) first, then the user's save, or none.
   0 = done, 1 = the copy back failed, 2 = the copy failed. */
static int folderFromUsb(const string &pendingFile, const string &nand, const char *base, const dir_discHdr *hdr, const string &sub)
{
	const string usb = usbTitleDir(usbRoot() + base, hdr->id, hdr->title) + sub;
	vector<string> pending = readPending(pendingFile);
	for(size_t i = 0; i < pending.size();)
	{
		if(pending[i].compare(0, nand.size() + 1, nand + "|") != 0)
			++i;
		else if(!folderToUsb(pending[i]))
			return 1;// it would be lost
		else
			pending.erase(pending.begin() + i);
	}
	bool ok = true;
	if(!fsop_FolderExist(usb.c_str()))
	{
		/* a save that's on the emuNAND but in no profile is from before them */
		if(cardDirBytes(nand) > 0 && !anyProfileHas(base, hdr->id, sub))
			ok = mirrorCardDir(nand, usbTitleDir(userRoot(USERS_GUEST) + base, hdr->id, hdr->title) + sub);
		ok = ok && fsop_MakeFolder(usb.c_str());
	}
	ok = ok && mirrorCardDir(usb, nand);
	if(ok)
		pending.push_back(nand + "|" + usb);
	writePending(pendingFile, pending);
	return ok ? 0 : 2;
}

/* before a GameCube game, channel or emulator starts: the saves drive for what saves there, a
   channel's or emulator's saves from it. false (and an error shown): don't start it. */
bool CMenu::_prepareUsbSaves(const dir_discHdr *hdr)
{
	if(hdr == NULL || !_usbSavesOn())
		return true;
	bool needed = false;
	string nand;// a title's data folder on its emuNAND
	if(hdr->type == TYPE_GC_GAME)
	{
		m_gcfg2.load(fmt("%s/" GAME_SETTINGS2_FILENAME, m_settingsDir.c_str()));
		u8 loader = min(m_gcfg2.getUInt(hdr->id, "gc_loader", 0), ARRAY_SIZE(CMenu::_GCLoader) - 1u);
		loader = (loader == 0) ? min(m_cfg.getUInt(GC_DOMAIN, "default_loader", 1), ARRAY_SIZE(CMenu::_GlobalGCLoaders) - 1u) : loader - 1;
		u8 emuMC = min(m_gcfg2.getUInt(hdr->id, "emu_memcard", 0), ARRAY_SIZE(CMenu::_NinEmuCard) - 1u);
		emuMC = (emuMC == 0) ? m_cfg.getUInt(GC_DOMAIN, "emu_memcard", 1) : emuMC - 1;
		needed = loader == NINTENDONT && (emuMC > 0 || IsOnWiiU());
	}
	else if(hdr->type == TYPE_PLUGIN)
	{
		for(size_t i = 0; i < ARRAY_SIZE(emulatorSaves); ++i)
			needed |= hdr->settings[0] == emulatorSaves[i];
	}
	else
	{
		const GameAppEntry *app = _gameApp(hdr);
		if(hdr->type == TYPE_WII_GAME && !_gameAppCodes(app).empty())// a game app on an emuNAND of its own (Project+)
		{
			const int part = m_cfg.getInt(WII_DOMAIN, "savepartition", 0);
			if(part >= 0 && part < MAXDEVICES && DeviceHandle.IsInserted(part))
				nand = emuTitleDir(sfmt("%s:%s", DeviceName[part], _nandPath(SAVES_NAND, _gameAppNand(hdr)).c_str()), hdr->id) + "/data";
			needed = true;
		}
		else
		{
			nand = _channelSaveDir(hdr);
			needed = !nand.empty();
		}
	}
	if(!needed)
		return true;
	if(!_usbSavesReady())
	{
		_error(_t("errsave3", L"The saves drive (USB) wasn't found, so this didn't start. Plug it in and try again."));
		return false;
	}
	if(nand.empty())
		return true;
	const bool app = hdr->type == TYPE_WII_GAME;
	const int ret = folderFromUsb(m_settingsDir + "/" USB_PENDING_FILE, nand, app ? "/Wii" : "/Channels", hdr,
		app ? "/" + slotName("app:" + _gameApp(hdr)->folder) : string());
	if(ret == 1)
		_error(_t("errsave4", L"The last saves couldn't be copied to the saves drive (USB), so this didn't start."));
	else if(ret == 2)
		_error(_t("errsave5", L"The saves couldn't be copied from the saves drive (USB), so this didn't start."));
	return ret == 0;
}

/* the Slot B cards in the drive's library (names, without .raw) */
vector<string> CMenu::_slotBCards(void)
{
	vector<string> cards;
	if(!DeviceHandle.IsInserted(USB_SAVES_DEV))
		return cards;
	DIR *dir = opendir((usbRoot() + "/GameCube/Cards").c_str());
	if(dir == NULL)
		return cards;
	struct dirent *ent;
	while((ent = readdir(dir)) != NULL)
	{
		size_t len = strlen(ent->d_name);
		if(ent->d_type != DT_DIR && len > 4 && len - 4 < 48 && strcasecmp(ent->d_name + len - 4, ".raw") == 0
				&& ent->d_name[0] != '.')
			cards.push_back(string(ent->d_name, len - 4));
	}
	closedir(dir);
	std::sort(cards.begin(), cards.end());
	return cards;
}
