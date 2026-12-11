/* See riivmods.hpp. A small tag scanner rather than a full XML parser: Riivolution XMLs only
   need element names and attributes, and libxml2 (which Friivolution uses) is not in WiiFlow. */
#include <stdlib.h>
#include <string.h>
#include "riivmods.hpp"

using std::string;
using std::vector;

namespace riiv
{

namespace
{

struct Attr
{
	string name;
	string value;
};

struct Tag
{
	string name;
	vector<Attr> attrs;
	bool end;   // </name>
	bool empty; // <name/>

	string get(const char *attr) const
	{
		for(size_t i = 0; i < attrs.size(); ++i)
			if(attrs[i].name == attr)
				return attrs[i].value;
		return string();
	}
};

static void appendUtf8(string &out, unsigned long cp)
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
	else if(cp < 0x110000)
	{
		out += (char)(0xF0 | (cp >> 18));
		out += (char)(0x80 | ((cp >> 12) & 0x3F));
		out += (char)(0x80 | ((cp >> 6) & 0x3F));
		out += (char)(0x80 | (cp & 0x3F));
	}
}

static string decodeEntities(const string &in)
{
	string out;
	out.reserve(in.size());
	for(size_t i = 0; i < in.size(); ++i)
	{
		if(in[i] != '&')
		{
			out += in[i];
			continue;
		}
		size_t semi = in.find(';', i);
		if(semi == string::npos || semi - i > 10)
		{
			out += in[i];
			continue;
		}
		string ent = in.substr(i + 1, semi - i - 1);
		if(ent == "amp") out += '&';
		else if(ent == "lt") out += '<';
		else if(ent == "gt") out += '>';
		else if(ent == "quot") out += '"';
		else if(ent == "apos") out += '\'';
		else if(ent.size() > 1 && ent[0] == '#')
		{
			unsigned long cp = (ent[1] == 'x' || ent[1] == 'X') ? strtoul(ent.c_str() + 2, NULL, 16)
				: strtoul(ent.c_str() + 1, NULL, 10);
			appendUtf8(out, cp);
		}
		else
		{
			out += in[i];
			continue;
		}
		i = semi;
	}
	return out;
}

static bool isSpace(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool isNameChar(char c)
{
	return !isSpace(c) && c != '>' && c != '/' && c != '=' && c != '<' && c != '"' && c != '\'';
}

/* The next element tag at or after pos; skips text, comments, CDATA, <?...?> and <!...>. */
class Scanner
{
public:
	Scanner(const char *xml, size_t len) : m_xml(xml), m_len(len), m_pos(0)
	{
		if(len >= 3 && (unsigned char)xml[0] == 0xEF && (unsigned char)xml[1] == 0xBB && (unsigned char)xml[2] == 0xBF)
			m_pos = 3;
	}

	bool next(Tag &tag)
	{
		while(true)
		{
			const char *lt = find("<", m_pos);
			if(lt == NULL)
				return false;
			m_pos = lt - m_xml;
			if(startsWith("<!--"))
			{
				if(!skipPast("-->"))
					return false;
				continue;
			}
			if(startsWith("<![CDATA["))
			{
				if(!skipPast("]]>"))
					return false;
				continue;
			}
			if(startsWith("<?"))
			{
				if(!skipPast("?>"))
					return false;
				continue;
			}
			if(startsWith("<!"))
			{
				if(!skipPast(">"))
					return false;
				continue;
			}
			return parseTag(tag);
		}
	}

private:
	const char *m_xml;
	size_t m_len;
	size_t m_pos;

	const char *find(const char *what, size_t from) const
	{
		size_t n = strlen(what);
		for(size_t i = from; i + n <= m_len; ++i)
			if(memcmp(m_xml + i, what, n) == 0)
				return m_xml + i;
		return NULL;
	}

	bool startsWith(const char *what) const
	{
		size_t n = strlen(what);
		return m_pos + n <= m_len && memcmp(m_xml + m_pos, what, n) == 0;
	}

	bool skipPast(const char *what)
	{
		const char *p = find(what, m_pos);
		if(p == NULL)
			return false;
		m_pos = (p - m_xml) + strlen(what);
		return true;
	}

	void skipSpace()
	{
		while(m_pos < m_len && isSpace(m_xml[m_pos]))
			++m_pos;
	}

	string readName()
	{
		size_t start = m_pos;
		while(m_pos < m_len && isNameChar(m_xml[m_pos]))
			++m_pos;
		return string(m_xml + start, m_pos - start);
	}

	bool parseTag(Tag &tag)
	{
		tag = Tag();
		++m_pos; // '<'
		tag.end = m_pos < m_len && m_xml[m_pos] == '/';
		if(tag.end)
			++m_pos;
		tag.name = readName();
		if(tag.name.empty())
			return false;
		while(true)
		{
			skipSpace();
			if(m_pos >= m_len)
				return false;
			char c = m_xml[m_pos];
			if(c == '>')
			{
				++m_pos;
				return true;
			}
			if(c == '/')
			{
				if(m_pos + 1 < m_len && m_xml[m_pos + 1] == '>')
				{
					tag.empty = true;
					m_pos += 2;
					return true;
				}
				return false;
			}
			Attr attr;
			attr.name = readName();
			if(attr.name.empty())
				return false;
			skipSpace();
			if(m_pos >= m_len || m_xml[m_pos] != '=')
				return false; // XML attributes always have values
			++m_pos;
			skipSpace();
			if(m_pos >= m_len || (m_xml[m_pos] != '"' && m_xml[m_pos] != '\''))
				return false;
			char quote = m_xml[m_pos++];
			size_t start = m_pos;
			while(m_pos < m_len && m_xml[m_pos] != quote)
				++m_pos;
			if(m_pos >= m_len)
				return false;
			attr.value = decodeEntities(string(m_xml + start, m_pos - start));
			++m_pos;
			tag.attrs.push_back(attr);
		}
	}
};

/* Friivolution's ELEMENT_INT: decimal, or hex after "0x". */
static long long elementInt(const string &s)
{
	if(s.compare(0, 2, "0x") == 0)
		return strtoll(s.c_str() + 2, NULL, 16);
	return strtoll(s.c_str(), NULL, 10);
}

struct Option
{
	string name;
	string id;
};

struct Section
{
	string name;
	string id;
	vector<Option> options;
};

struct Macro
{
	string name;
	string id;
};

} // namespace

bool Parse(const char *xml, size_t len, Mod &out)
{
	out = Mod();
	Scanner scanner(xml, len);
	Tag tag;

	/* <wiidisc version="1"> */
	bool found = false;
	while(!found && scanner.next(tag))
		found = !tag.end && tag.name == "wiidisc" && !tag.get("version").empty() && elementInt(tag.get("version")) == 1;
	if(!found)
		return false;
	if(tag.empty)
		return true; // nothing in it, but a valid file

	enum { DISC, ID, OPTIONS, SECTION, OPTION, MACRO } state = DISC;
	vector<Section> sections;
	vector<Macro> macros;
	bool clean = false;
	while(!clean && scanner.next(tag))
	{
		switch(state)
		{
			case DISC:
				if(tag.end && tag.name == "wiidisc")
					clean = true;
				else if(!tag.end && tag.name == "id")
				{
					IdRule rule;
					rule.game = tag.get("game");
					rule.developer = tag.get("developer");
					string disc = tag.get("disc"), version = tag.get("version");
					rule.disc = disc.empty() ? -1 : (int)(unsigned char)elementInt(disc);
					rule.version = version.empty() ? -1 : (int)(unsigned char)elementInt(version);
					out.ids.push_back(rule);
					if(!tag.empty)
						state = ID;
				}
				else if(!tag.end && tag.name == "options" && !tag.empty)
					state = OPTIONS;
				break;
			case ID:
				if(tag.end && tag.name == "id")
					state = DISC;
				else if(!tag.end && tag.name == "region")
				{
					/* any <region> means the disc's region must be listed; one without a type
					   matches nothing (a NUL stands for it) */
					string type = tag.get("type");
					out.ids.back().regions += type.empty() ? '\0' : type[0];
				}
				break;
			case OPTIONS:
				if(tag.end && tag.name == "options")
					state = DISC;
				else if(!tag.end && tag.name == "macro")
				{
					Macro macro;
					macro.name = tag.get("name");
					macro.id = tag.get("id");
					macros.push_back(macro);
					if(!tag.empty)
						state = MACRO;
				}
				else if(!tag.end && tag.name == "section")
				{
					Section section;
					section.name = tag.get("name");
					section.id = tag.get("id");
					if(section.id.empty())
						section.id = section.name;
					sections.push_back(section);
					if(!tag.empty)
						state = SECTION;
				}
				break;
			case SECTION:
				if(tag.end && tag.name == "section")
					state = OPTIONS;
				else if(!tag.end && tag.name == "option")
				{
					Option option;
					option.name = tag.get("name");
					option.id = tag.get("id");
					if(option.id.empty())
						option.id = sections.back().id + option.name;
					sections.back().options.push_back(option);
					if(!tag.empty)
						state = OPTION;
				}
				break;
			case OPTION:
				if(tag.end && tag.name == "option")
					state = SECTION;
				break;
			case MACRO:
				if(tag.end && tag.name == "macro")
					state = OPTIONS;
				break;
		}
	}
	if(!clean)
		return false; // Friivolution drops a file without its closing </wiidisc>

	/* CombineDiscs for one disc: sections merged by ID, macros expanded, options merged by ID */
	vector<Section> combined;
	for(size_t s = 0; s < sections.size(); ++s)
	{
		Section *dst = NULL;
		for(size_t c = 0; c < combined.size() && dst == NULL; ++c)
			if(combined[c].id == sections[s].id)
				dst = &combined[c];
		if(dst == NULL)
		{
			Section copy;
			copy.name = sections[s].name;
			copy.id = sections[s].id;
			combined.push_back(copy);
			dst = &combined.back();
		}
		for(size_t o = 0; o < sections[s].options.size(); ++o)
		{
			const Option &option = sections[s].options[o];
			vector<Option> add;
			for(size_t m = 0; m < macros.size(); ++m)
			{
				if(option.id == macros[m].id)
				{
					Option expanded;
					expanded.name = macros[m].name;
					expanded.id = option.id + macros[m].name;
					add.push_back(expanded);
				}
			}
			if(add.empty())
				add.push_back(option);
			for(size_t a = 0; a < add.size(); ++a)
			{
				bool exists = false;
				for(size_t e = 0; e < dst->options.size() && !exists; ++e)
					exists = dst->options[e].id == add[a].id;
				if(!exists)
					dst->options.push_back(add[a]);
			}
		}
	}
	for(size_t c = 0; c < combined.size(); ++c)
		for(size_t o = 0; o < combined[c].options.size(); ++o)
			out.options.push_back(combined[c].options[o].name);
	if(!combined.empty())
		out.title = combined[0].name;
	return true;
}

bool Matches(const Mod &mod, const unsigned char hdr[8])
{
	for(size_t i = 0; i < mod.ids.size(); ++i)
	{
		const IdRule &rule = mod.ids[i];
		if(!rule.game.empty() && (rule.game.size() > 8 || memcmp(hdr, rule.game.data(), rule.game.size()) != 0))
			return false;
		if(!rule.developer.empty() && (rule.developer.size() > 4 || memcmp(hdr + 4, rule.developer.data(), rule.developer.size()) != 0))
			return false;
		if(rule.disc >= 0 && rule.disc != hdr[6])
			return false;
		if(rule.version >= 0 && rule.version != hdr[7])
			return false;
		if(!rule.regions.empty() && rule.regions.find((char)hdr[3]) == string::npos)
			return false;
	}
	return true;
}

bool Listable(const Mod &mod)
{
	if(mod.options.empty())
		return false;
	for(size_t i = 0; i < mod.ids.size(); ++i)
		if(!mod.ids[i].game.empty())
			return true;
	return false; // would load for every disc: not a mod of any one game
}

bool MayMatchId(const Mod &mod, const char *id6)
{
	unsigned char hdr[8];
	memset(hdr, 0, sizeof(hdr));
	strncpy((char *)hdr, id6, 6);
	for(size_t i = 0; i < mod.ids.size(); ++i)
	{
		const IdRule &rule = mod.ids[i];
		if(!rule.game.empty() && (memcmp(hdr, rule.game.data(), rule.game.size() < 6 ? rule.game.size() : 6) != 0))
			return false;
		if(!rule.developer.empty() && (memcmp(hdr + 4, rule.developer.data(), rule.developer.size() < 2 ? rule.developer.size() : 2) != 0))
			return false;
		if(!rule.regions.empty() && rule.regions.find((char)hdr[3]) == string::npos)
			return false;
	}
	return true;
}

} // namespace riiv
