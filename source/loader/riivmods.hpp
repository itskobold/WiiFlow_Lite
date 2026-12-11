/* Riivolution mod XMLs, read just far enough to list them next to the games they patch.
   No Wii dependencies, so it can be tested on a computer.

   The rules copy Friivolution's (launcher/source/riivolution_config.cpp, ParseXML and
   CombineDiscs), so that a mod is listed exactly when Friivolution would load it for that
   disc, and option numbers mean the same thing on both sides. */
#ifndef RIIVMODS_HPP
#define RIIVMODS_HPP

#include <string>
#include <vector>

namespace riiv
{
	/* One <id> element: every attribute that is present must match the disc. */
	struct IdRule
	{
		std::string game;      // compared with the start of the disc ID
		std::string developer; // compared with the disc ID from its 5th character
		int disc;              // -1 = any
		int version;           // -1 = any
		std::string regions;   // <region type=...> letters; empty = any
	};

	struct Mod
	{
		std::vector<IdRule> ids;
		std::string title;                 // name of the first section
		std::vector<std::string> options;  // option names, numbered as Friivolution's option pages number them
	};

	/* False when Friivolution would not load the file (no <wiidisc version="1">). */
	bool Parse(const char *xml, size_t len, Mod &out);

	/* hdr: the first 8 bytes of the disc header (ID6, disc number, version). */
	bool Matches(const Mod &mod, const unsigned char hdr[8]);

	/* Worth listing next to a game: tied to a game ID, and something to switch on. */
	bool Listable(const Mod &mod);

	/* Could the mod match this ID6 at all (before reading the header for disc/version)? */
	bool MayMatchId(const Mod &mod, const char *id6);
}

#endif
