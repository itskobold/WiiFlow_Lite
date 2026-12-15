/* titles.ini: a display title (plus franchise and sort parent) for each game, kept apart from
   the disc header, ROM filename or channel banner the list is built from.

     [SECTION]
     KEY = Title | Franchise | Parent

   Sections: WII, GAMECUBE, CHANNELS, HOMEBREW, and one per plugin platform (its platform.ini
   name, e.g. PS1, SUPERNES). Keys: Wii and GameCube ID6, channel ID4, ROM filename without its
   extension, homebrew app folder, <ID6>_<xml name> for a Riivolution mod and <ID6>_<app folder>
   for a game app. Keys are matched without case and accents, so a precomposed "é" in the file
   matches a decomposed one in a FAT filename. Parent is another key of the same section; the
   entry then sorts directly after it. A franchise's part before its "/" is the game's series in
   Select Series ("Donkey Kong/Donkey Kong Land" is Donkey Kong; "Other/<name>" is Other). */
#ifndef TITLEDB_HPP
#define TITLEDB_HPP

#include <map>
#include <string>

class TitleDB
{
public:
	struct Entry
	{
		std::string title;
		std::string franchise;
		std::string parent;
	};

	bool load(const char *path);
	void unload(void) { m_sections.clear(); }
	bool empty(void) const { return m_sections.empty(); }
	const Entry *find(const std::string &section, const std::string &key) const;

	/* "Title" -> key text for comparing: lower case, accents removed, a leading "the " dropped */
	static std::string sortKey(const wchar_t *title);
	static std::string sortKey(const std::string &utf8Title);
	/* lower case, accents removed: how keys are compared */
	static std::string foldKey(const std::string &utf8);

	static const char SORT_CHILD = '\x01';// between a parent's sort key and its child's

private:
	typedef std::map<std::string, Entry> KeyMap;
	std::map<std::string, KeyMap> m_sections;
};

#endif
