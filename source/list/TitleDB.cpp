#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "TitleDB.hpp"

using std::string;

#define TITLEDB_MAX_SIZE	(512 * 1024)

/* ASCII for U+00C0..U+00FF, "" where the character has no plain letter form */
static const char *const latin1Fold[64] = {
	"a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
	"d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "ss",
	"a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
	"d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "y",
};

static void appendUtf8(string &out, unsigned int cp)
{
	if(cp < 0x80)
		out += (char)cp;
	else if(cp < 0x800)
	{
		out += (char)(0xC0 | (cp >> 6));
		out += (char)(0x80 | (cp & 0x3F));
	}
	else if(cp < 0x10000)
	{
		out += (char)(0xE0 | (cp >> 12));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
	else
	{
		out += (char)(0xF0 | (cp >> 18));
		out += (char)(0x80 | ((cp >> 12) & 0x3F));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
}

/* one code point, folded: lower case, accents and combining marks removed */
static void appendFolded(string &out, unsigned int cp)
{
	if(cp >= 0x300 && cp <= 0x36F)
		return;// combining accent (decomposed "é" is "e" + U+0301)
	if(cp >= 'A' && cp <= 'Z')
		out += (char)(cp + ('a' - 'A'));
	else if(cp >= 0xC0 && cp <= 0xFF && latin1Fold[cp - 0xC0][0] != '\0')
		out += latin1Fold[cp - 0xC0];
	else if(cp == 0x14C || cp == 0x14D)
		out += 'o';// Ō ō
	else if(cp == 0x2122 || cp == 0xAE)
		return;// ™ ®
	else
		appendUtf8(out, cp);
}

/* UTF-8 to code points; a byte that isn't valid UTF-8 is taken as Latin-1 */
static void decodeUtf8(const string &in, std::vector<unsigned int> &out)
{
	for(size_t i = 0; i < in.size();)
	{
		unsigned char c = in[i];
		unsigned int cp;
		int extra;
		if(c < 0x80) { cp = c; extra = 0; }
		else if((c & 0xE0) == 0xC0) { cp = c & 0x1F; extra = 1; }
		else if((c & 0xF0) == 0xE0) { cp = c & 0x0F; extra = 2; }
		else if((c & 0xF8) == 0xF0) { cp = c & 0x07; extra = 3; }
		else { cp = c; extra = 0; }
		bool ok = i + extra < in.size();
		for(int k = 1; k <= extra && ok; ++k)
		{
			unsigned char cc = in[i + k];
			ok = (cc & 0xC0) == 0x80;
			cp = (cp << 6) | (cc & 0x3F);
		}
		if(!ok)
		{
			cp = c;
			extra = 0;
		}
		out.push_back(cp);
		i += extra + 1;
	}
}

static string foldCodePoints(const std::vector<unsigned int> &cps)
{
	string out;
	out.reserve(cps.size() + 8);
	for(size_t i = 0; i < cps.size(); ++i)
		appendFolded(out, cps[i]);
	return out;
}

static string trim(const string &s)
{
	size_t b = s.find_first_not_of(" \t\r\n");
	if(b == string::npos)
		return string();
	size_t e = s.find_last_not_of(" \t\r\n");
	return s.substr(b, e - b + 1);
}

static string dropLeadingThe(const string &folded)
{
	string s = trim(folded);
	if(s.size() > 4 && s.compare(0, 4, "the ") == 0)
		return trim(s.substr(4));
	return s;
}

/* a word of i, v and x only that is a Roman numeral from 1 to 39, else 0 */
static int romanValue(const string &w)
{
	if(w.empty() || w.find_first_not_of("ivx") != string::npos)
		return 0;
	static const char *const ones[10] = {"", "i", "ii", "iii", "iv", "v", "vi", "vii", "viii", "ix"};
	for(int v = 1; v < 40; ++v)
	{
		string r(v / 10, 'x');
		r += ones[v % 10];
		if(r == w)
			return v;
	}
	return 0;
}

/* Sorting order for a folded title: words only, so punctuation doesn't decide the order
   ("Mario Kart: Double Dash!!" before "Mario Kart Wii"); every number padded, so 2 comes
   before 10; and a Roman numeral after the first word counts as its number (Final Fantasy
   VII = 7, after Final Fantasy VI and before Final Fantasy X). */
static string naturalKey(const string &folded)
{
	string out, word;
	bool firstWord = true;
	for(size_t i = 0; i <= folded.size(); ++i)
	{
		unsigned char c = i < folded.size() ? folded[i] : ' ';
		if(c == '\'' && !word.empty() && i + 1 < folded.size() && isalnum((unsigned char)folded[i + 1]))
			continue;// "mario's" is one word
		if((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80)
		{
			word += (char)c;
			continue;
		}
		if(word.empty())
			continue;
		int roman = firstWord ? 0 : romanValue(word);
		if(roman > 0)
		{
			char num[16];
			snprintf(num, sizeof(num), "%08d", roman);
			word = num;
		}
		else
		{
			/* every run of digits to 8 digits */
			string padded;
			for(size_t k = 0; k < word.size();)
			{
				if(isdigit((unsigned char)word[k]))
				{
					size_t e = k;
					while(e < word.size() && isdigit((unsigned char)word[e]))
						++e;
					if(e - k < 8)
						padded.append(8 - (e - k), '0');
					padded.append(word, k, e - k);
					k = e;
				}
				else
					padded += word[k++];
			}
			word = padded;
		}
		if(!out.empty())
			out += ' ';
		out += word;
		word.clear();
		firstWord = false;
	}
	return out;
}

string TitleDB::foldKey(const string &utf8)
{
	std::vector<unsigned int> cps;
	decodeUtf8(trim(utf8), cps);
	return foldCodePoints(cps);
}

string TitleDB::sortKey(const string &utf8Title)
{
	return naturalKey(dropLeadingThe(foldKey(utf8Title)));
}

string TitleDB::sortKey(const wchar_t *title)
{
	std::vector<unsigned int> cps;
	for(; title != NULL && *title != 0; ++title)
		cps.push_back((unsigned int)*title);
	return naturalKey(dropLeadingThe(foldCodePoints(cps)));
}

bool TitleDB::load(const char *path)
{
	m_sections.clear();
	FILE *fp = fopen(path, "rb");
	if(fp == NULL)
		return false;
	fseek(fp, 0, SEEK_END);
	long size = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	if(size <= 0 || size > TITLEDB_MAX_SIZE)
	{
		fclose(fp);
		return false;
	}
	string text((size_t)size, '\0');
	bool ok = fread(&text[0], 1, (size_t)size, fp) == (size_t)size;
	fclose(fp);
	if(!ok)
		return false;
	if(text.compare(0, 3, "\xEF\xBB\xBF") == 0)
		text.erase(0, 3);// UTF-8 BOM

	string section;
	size_t pos = 0;
	while(pos < text.size())
	{
		size_t end = text.find('\n', pos);
		if(end == string::npos)
			end = text.size();
		string line = trim(text.substr(pos, end - pos));
		pos = end + 1;
		if(line.empty() || line[0] == '#' || line[0] == ';')
			continue;
		if(line[0] == '[')
		{
			size_t close = line.find(']');
			section.clear();
			if(close != string::npos && close > 1)
				for(size_t i = 1; i < close; ++i)
					section += (char)toupper((unsigned char)line[i]);
			section = trim(section);
			continue;
		}
		size_t eq = line.find('=');
		if(section.empty() || eq == string::npos || eq == 0)
			continue;
		string key = foldKey(line.substr(0, eq));
		string value = line.substr(eq + 1);
		Entry entry;
		size_t bar1 = value.find('|');
		entry.title = trim(value.substr(0, bar1));
		if(bar1 != string::npos)
		{
			size_t bar2 = value.find('|', bar1 + 1);
			entry.franchise = trim(value.substr(bar1 + 1, bar2 == string::npos ? string::npos : bar2 - bar1 - 1));
			if(bar2 != string::npos)
				entry.parent = trim(value.substr(bar2 + 1));
		}
		if(key.empty() || entry.title.empty())
			continue;
		m_sections[section][key] = entry;
	}
	return !m_sections.empty();
}

const TitleDB::Entry *TitleDB::find(const string &section, const string &key) const
{
	std::map<string, KeyMap>::const_iterator s = m_sections.find(section);
	if(s == m_sections.end())
		return NULL;
	KeyMap::const_iterator k = s->second.find(foldKey(key));
	return k == s->second.end() ? NULL : &k->second;
}
