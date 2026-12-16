#include "scrapers/LibretroThumbnailsApi.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <mutex>
#include <set>

#include "FileData.h"
#include "HttpReq.h"
#include "Paths.h"
#include "scrapers/SteamGridDBApi.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

namespace Libretro
{
	namespace
	{
		const char* const THUMBNAILS_URL = "https://thumbnails.libretro.com";
		const char* const DATABASE_URL = "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat";

		// What was downloaded is used for a month: the collections grow slowly
		const time_t CACHE_LIFETIME = 30 * 24 * 3600;

		// The systems of ES (the names of Batocera) and what libretro calls them
		const SystemInfo SYSTEMS[] =
		{
			{ "nes",           "Nintendo - Nintendo Entertainment System", "no-intro" },
			{ "fds",           "Nintendo - Family Computer Disk System", "no-intro" },
			{ "snes",          "Nintendo - Super Nintendo Entertainment System", "no-intro" },
			{ "sfc",           "Nintendo - Super Nintendo Entertainment System", "no-intro" },
			{ "satellaview",   "Nintendo - Satellaview", "no-intro" },
			{ "sufami",        "Nintendo - Sufami Turbo", "no-intro" },
			{ "n64",           "Nintendo - Nintendo 64", "no-intro" },
			{ "n64dd",         "Nintendo - Nintendo 64DD", "no-intro" },
			{ "gb",            "Nintendo - Game Boy", "no-intro" },
			{ "gbc",           "Nintendo - Game Boy Color", "no-intro" },
			{ "gba",           "Nintendo - Game Boy Advance", "no-intro" },
			{ "nds",           "Nintendo - Nintendo DS", "no-intro" },
			{ "3ds",           "Nintendo - Nintendo 3DS", "no-intro" },
			{ "virtualboy",    "Nintendo - Virtual Boy", "no-intro" },
			{ "pokemini",      "Nintendo - Pokemon Mini", "no-intro" },
			{ "gamecube",      "Nintendo - GameCube", "redump" },
			{ "wii",           "Nintendo - Wii", "redump" },

			{ "mastersystem",  "Sega - Master System - Mark III", "no-intro" },
			{ "megadrive",     "Sega - Mega Drive - Genesis", "no-intro" },
			{ "genesis",       "Sega - Mega Drive - Genesis", "no-intro" },
			{ "gamegear",      "Sega - Game Gear", "no-intro" },
			{ "sega32x",       "Sega - 32X", "no-intro" },
			{ "sg1000",        "Sega - SG-1000", "no-intro" },
			{ "segacd",        "Sega - Mega-CD - Sega CD", "redump" },
			{ "saturn",        "Sega - Saturn", "redump" },
			{ "dreamcast",     "Sega - Dreamcast", "redump" },

			{ "psx",           "Sony - PlayStation", "redump" },
			{ "ps2",           "Sony - PlayStation 2", "redump" },
			{ "psp",           "Sony - PlayStation Portable", "no-intro" },
			{ "psvita",        "Sony - PlayStation Vita", "no-intro" },

			{ "pcengine",      "NEC - PC Engine - TurboGrafx 16", "no-intro" },
			{ "supergrafx",    "NEC - PC Engine SuperGrafx", "no-intro" },
			{ "pcenginecd",    "NEC - PC Engine CD - TurboGrafx-CD", "redump" },
			{ "pcfx",          "NEC - PC-FX", "redump" },

			{ "atari2600",     "Atari - 2600", "no-intro" },
			{ "atari5200",     "Atari - 5200", "no-intro" },
			{ "atari7800",     "Atari - 7800", "no-intro" },
			{ "atari800",      "Atari - 8-bit Family", "no-intro" },
			{ "atarist",       "Atari - ST", "no-intro" },
			{ "jaguar",        "Atari - Jaguar", "no-intro" },
			{ "lynx",          "Atari - Lynx", "no-intro" },

			{ "wswan",         "Bandai - WonderSwan", "no-intro" },
			{ "wswanc",        "Bandai - WonderSwan Color", "no-intro" },
			{ "ngp",           "SNK - Neo Geo Pocket", "no-intro" },
			{ "ngpc",          "SNK - Neo Geo Pocket Color", "no-intro" },
			{ "neogeocd",      "SNK - Neo Geo CD", "redump" },

			{ "colecovision",  "Coleco - ColecoVision", "no-intro" },
			{ "intellivision", "Mattel - Intellivision", "no-intro" },
			{ "vectrex",       "GCE - Vectrex", "no-intro" },
			{ "channelf",      "Fairchild - Channel F", "no-intro" },
			{ "odyssey2",      "Magnavox - Odyssey2", "no-intro" },
			{ "supervision",   "Watara - Supervision", "no-intro" },

			{ "c64",           "Commodore - 64", "no-intro" },
			{ "vic20",         "Commodore - VIC-20", "no-intro" },
			{ "amiga500",      "Commodore - Amiga", "no-intro" },
			{ "amiga1200",     "Commodore - Amiga", "no-intro" },
			{ "msx1",          "Microsoft - MSX", "no-intro" },
			{ "msx2",          "Microsoft - MSX2", "no-intro" },
			{ "x68000",        "Sharp - X68000", "no-intro" },
			{ "zxspectrum",    "Sinclair - ZX Spectrum +3", "no-intro" },

			{ "3do",           "The 3DO Company - 3DO", "redump" },
			{ "cdi",           "Philips - CD-i", "redump" },
			{ "xbox",          "Microsoft - Xbox", "redump" },
			{ "xbox360",       "Microsoft - Xbox 360", "redump" }
		};

		// What the names of the collection say apart from the game: a picture of a game that is not the usual one
		bool isSpecialTag(const std::string& tag)
		{
			static const std::set<std::string> special =
			{
				"beta", "proto", "demo", "sample", "unl", "pirate", "kiosk", "promo", "alt", "bootleg", "hack", "program", "test program"
			};

			if (special.count(tag) != 0)
				return true;

			// "Beta 2", "Proto 1", "Demo 3"
			const size_t space = tag.find(' ');
			return space != std::string::npos && special.count(tag.substr(0, space)) != 0;
		}

		// A better region wins when everything else is equal: the one that has most of the pictures and the name most known
		int regionBonus(const std::string& tag)
		{
			if (tag == "world") return 30;
			if (tag == "usa") return 25;
			if (tag == "europe") return 20;
			if (tag == "japan") return 10;
			return 0;
		}

		// How well a picture of the collection fits what was asked for (more is better)
		int score(const ParsedName& wanted, const Entry& entry)
		{
			int value = 0;
			int shared = 0;

			for (const std::string& tag : entry.parsed.tags)
			{
				const bool asked = std::find(wanted.tags.begin(), wanted.tags.end(), tag) != wanted.tags.end();

				if (asked)
				{
					shared++;
					value += 100;
				}
				else
				{
					// a version that nobody asked for (a beta, a prototype) is the last choice
					if (isSpecialTag(tag))
						value -= 300;
					else if (tag.compare(0, 3, "rev") == 0 || tag.compare(0, 1, "v") == 0)
						value -= 15;
					else if (tag.size() != 2 && regionBonus(tag) == 0)
						value -= 10; // (a language is two letters; what else says something that was not asked)
				}

				value += regionBonus(tag);
			}

			// (the version that has fewer words goes first when all else is equal)
			return value - (int) entry.name.size() / 8;
		}

		int matchedTags(const ParsedName& wanted, const Entry& entry)
		{
			int shared = 0;
			for (const std::string& tag : entry.parsed.tags)
				if (std::find(wanted.tags.begin(), wanted.tags.end(), tag) != wanted.tags.end())
					shared++;

			return shared;
		}

		std::string cacheFolder()
		{
			return Paths::getUserEmulationStationPath() + "/cache/libretro";
		}

		std::string cacheFile(const SystemInfo& system, const std::string& what)
		{
			return cacheFolder() + "/" + Utils::String::replace(system.name, " ", "_") + "." + what + ".txt";
		}

		// The first line of a cache file is the moment it was written
		bool readCache(const std::string& path, std::vector<std::string>& lines)
		{
			if (!Utils::FileSystem::exists(path))
				return false;

			const std::string text = Utils::FileSystem::readAllText(path);
			if (text.empty())
				return false;

			size_t start = 0;
			bool first = true;
			while (start < text.size())
			{
				size_t end = text.find('\n', start);
				if (end == std::string::npos)
					end = text.size();

				std::string line = text.substr(start, end - start);
				if (!line.empty() && line.back() == '\r')
					line.pop_back();

				start = end + 1;

				if (first)
				{
					first = false;
					const time_t written = (time_t) atoll(line.c_str());
					if (time(nullptr) - written > CACHE_LIFETIME)
						return false;

					continue;
				}

				if (!line.empty())
					lines.push_back(line);
			}

			return true;
		}

		void writeCache(const std::string& path, const std::vector<std::string>& lines)
		{
			Utils::FileSystem::createDirectory(cacheFolder());

			std::string text = std::to_string((long long) time(nullptr)) + "\n";
			for (const std::string& line : lines)
				text += line + "\n";

			Utils::FileSystem::writeAllText(path, text);
		}

		std::mutex sMutex;
		std::map<std::string, std::shared_ptr<const Index>> sIndexes;
		std::map<std::string, std::shared_ptr<const HashTable>> sHashes;

		std::string indexKey(const SystemInfo& system, Kind kind)
		{
			return std::string(system.name) + "/" + getFolder(kind);
		}

		std::string urlDecode(const std::string& text)
		{
			std::string result;
			for (size_t i = 0; i < text.size(); i++)
			{
				if (text[i] == '%' && i + 2 < text.size() + 0 && std::isxdigit((unsigned char) text[i + 1]) && std::isxdigit((unsigned char) text[i + 2]))
				{
					result.push_back((char) std::stoi(text.substr(i + 1, 2), nullptr, 16));
					i += 2;
				}
				else
					result.push_back(text[i]);
			}

			return result;
		}

		// The characters of a page that are written as entities
		std::string htmlDecode(const std::string& text)
		{
			std::string result = Utils::String::replace(text, "&amp;", "&");
			result = Utils::String::replace(result, "&#39;", "'");
			result = Utils::String::replace(result, "&quot;", "\"");
			return result;
		}

		bool endsWithNoCase(const std::string& text, const std::string& suffix)
		{
			return text.size() >= suffix.size() && Utils::String::toLower(text.substr(text.size() - suffix.size())) == suffix;
		}
	}

	// -----------------------------------------------------------------------------------------------------------------

	const std::vector<Kind>& getAllKinds()
	{
		static const std::vector<Kind> kinds = { Kind::Boxart, Kind::Snap, Kind::Title, Kind::Logo };
		return kinds;
	}

	const char* getFolder(Kind kind)
	{
		switch (kind)
		{
		case Kind::Snap: return "Named_Snaps";
		case Kind::Logo: return "Named_Logos";
		case Kind::Title: return "Named_Titles";
		default: return "Named_Boxarts";
		}
	}

	MetaDataId getMetadataId(Kind kind)
	{
		switch (kind)
		{
		case Kind::Snap: return MetaDataId::Image;
		case Kind::Logo: return MetaDataId::Marquee;
		case Kind::Title: return MetaDataId::TitleShot;
		default: return MetaDataId::Thumbnail;
		}
	}

	bool getKind(MetaDataId id, Kind& kind)
	{
		for (Kind candidate : getAllKinds())
			if (getMetadataId(candidate) == id)
			{
				kind = candidate;
				return true;
			}

		return false;
	}

	const SystemInfo* findSystem(const std::string& systemName)
	{
		for (const SystemInfo& info : SYSTEMS)
			if (systemName == info.system)
				return &info;

		return nullptr;
	}

	std::string sanitizeName(const std::string& name)
	{
		std::string result = name;
		for (char& c : result)
			if (std::string("&*/:`<>?\\|\"").find(c) != std::string::npos)
				c = '_';

		return result;
	}

	ParsedName parseName(const std::string& name)
	{
		ParsedName parsed;
		std::string title;

		// the title is what is outside of (...) and [...]; each item of a (...) is a tag
		int depth = 0;
		char open = 0;
		std::string group;

		for (char c : name)
		{
			if (depth == 0 && (c == '(' || c == '['))
			{
				depth = 1;
				open = c;
				group.clear();
			}
			else if (depth > 0 && c == open)
			{
				depth++;
				group.push_back(c);
			}
			else if (depth > 0 && c == (open == '(' ? ')' : ']'))
			{
				depth--;
				if (depth == 0)
				{
					if (open == '(')
					{
						size_t start = 0;
						while (start <= group.size())
						{
							size_t end = group.find(',', start);
							if (end == std::string::npos)
								end = group.size();

							std::string tag = Utils::String::toLower(group.substr(start, end - start));
							while (!tag.empty() && tag.front() == ' ')
								tag.erase(tag.begin());
							while (!tag.empty() && tag.back() == ' ')
								tag.pop_back();

							if (!tag.empty())
								parsed.tags.push_back(tag);

							start = end + 1;
						}
					}
				}
				else
					group.push_back(c);
			}
			else if (depth > 0)
				group.push_back(c);
			else
				title.push_back(c);
		}

		// "Legend of Zelda, The - A Link to the Past" is "The Legend of Zelda - A Link to the Past": the article goes
		std::string lower = Utils::String::toLower(title);
		static const char* const articles[] = { "the", "a", "an" };
		for (const char* article : articles)
		{
			const std::string tail = std::string(", ") + article;
			size_t at = lower.find(tail);
			while (at != std::string::npos)
			{
				const size_t after = at + tail.size();
				if (after == lower.size() || lower.compare(after, 3, " - ") == 0 || lower[after] == ':')
				{
					lower.erase(at, tail.size());
					break;
				}

				at = lower.find(tail, at + 1);
			}

			const std::string head = std::string(article) + " ";
			if (lower.compare(0, head.size(), head) == 0)
				lower.erase(0, head.size());
		}

		parsed.key = SteamGridDB::normalizeName(lower);
		return parsed;
	}

	// -----------------------------------------------------------------------------------------------------------------

	Index::Index(const std::vector<std::string>& names)
	{
		mEntries.reserve(names.size());

		for (const std::string& name : names)
		{
			Entry entry;
			entry.name = name;
			entry.parsed = parseName(name);

			mByName[name] = mEntries.size();
			mByKey.insert(std::make_pair(entry.parsed.key, mEntries.size()));
			mEntries.push_back(std::move(entry));
		}
	}

	std::string Index::find(const std::string& wanted, bool& decided) const
	{
		decided = false;
		if (wanted.empty())
			return "";

		// the exact name
		auto exact = mByName.find(sanitizeName(wanted));
		if (exact != mByName.end())
		{
			decided = true;
			return mEntries[exact->second].name;
		}

		// the same game, as the collection names it
		const ParsedName parsed = parseName(wanted);
		if (parsed.key.empty())
			return "";

		auto range = mByKey.equal_range(parsed.key);

		int best = -100000, second = -100000;
		const Entry* chosen = nullptr;
		int candidates = 0;

		for (auto it = range.first; it != range.second; ++it)
		{
			const Entry& entry = mEntries[it->second];
			const int value = score(parsed, entry);
			candidates++;

			if (chosen == nullptr || value > best || (value == best && entry.name < chosen->name))
			{
				second = best;
				best = value;
				chosen = &entry;
			}
			else if (value > second)
				second = value;
		}

		if (chosen == nullptr)
			return "";

		// Only one possible picture, or one that says the same regions and languages as the game, is not a guess
		decided = candidates == 1 || (matchedTags(parsed, *chosen) > 0 && best > second);
		return chosen->name;
	}

	// -----------------------------------------------------------------------------------------------------------------

	std::vector<std::string> parseListing(const std::string& html)
	{
		std::vector<std::string> names;

		size_t at = 0;
		while ((at = html.find("href=\"", at)) != std::string::npos)
		{
			at += 6;
			const size_t end = html.find('"', at);
			if (end == std::string::npos)
				break;

			std::string href = html.substr(at, end - at);
			at = end;

			if (href.empty() || href[0] == '?' || href[0] == '/' || href.find('/') != std::string::npos || !endsWithNoCase(href, ".png"))
				continue;

			href.resize(href.size() - 4);
			names.push_back(htmlDecode(urlDecode(href)));
		}

		return names;
	}

	HashTable parseDatabase(const std::string& dat)
	{
		HashTable table;

		std::string game;
		size_t start = 0;

		while (start < dat.size())
		{
			size_t end = dat.find('\n', start);
			if (end == std::string::npos)
				end = dat.size();

			std::string line = dat.substr(start, end - start);
			start = end + 1;

			size_t first = line.find_first_not_of(" \t\r");
			if (first == std::string::npos)
				continue;

			line = line.substr(first);

			if (line.compare(0, 6, "game (") == 0)
			{
				game.clear();
				continue;
			}

			// the name of the game is the first one of its block; the ones of the ROMs are on lines of "rom ("
			if (game.empty() && line.compare(0, 6, "name \"") == 0)
			{
				const size_t close = line.rfind('"');
				if (close > 6)
					game = line.substr(6, close - 6);

				continue;
			}

			if (!game.empty() && line.compare(0, 5, "rom (") == 0)
			{
				const size_t crc = line.find(" crc ");
				if (crc != std::string::npos && crc + 5 + 8 <= line.size())
				{
					const std::string hash = Utils::String::toUpper(line.substr(crc + 5, 8));
					if (table.count(hash) == 0)
						table[hash] = game;
				}
			}
		}

		return table;
	}

	// -----------------------------------------------------------------------------------------------------------------

	std::string getListingUrl(const SystemInfo& system, Kind kind)
	{
		return std::string(THUMBNAILS_URL) + "/" + HttpReq::urlEncode(system.name) + "/" + getFolder(kind) + "/";
	}

	std::string getPictureUrl(const SystemInfo& system, Kind kind, const std::string& name)
	{
		return getListingUrl(system, kind) + HttpReq::urlEncode(sanitizeName(name)) + ".png";
	}

	std::string getDatabaseUrl(const SystemInfo& system)
	{
		return std::string(DATABASE_URL) + "/" + system.database + "/" + HttpReq::urlEncode(system.name) + ".dat";
	}

	std::shared_ptr<const Index> getIndex(const SystemInfo& system, Kind kind)
	{
		const std::string key = indexKey(system, kind);

		std::lock_guard<std::mutex> lock(sMutex);

		auto found = sIndexes.find(key);
		if (found != sIndexes.end())
			return found->second;

		std::vector<std::string> names;
		if (!readCache(cacheFile(system, getFolder(kind)), names))
			return nullptr;

		auto index = std::make_shared<const Index>(names);
		sIndexes[key] = index;
		return index;
	}

	void setIndex(const SystemInfo& system, Kind kind, const std::vector<std::string>& names)
	{
		std::lock_guard<std::mutex> lock(sMutex);

		sIndexes[indexKey(system, kind)] = std::make_shared<const Index>(names);

		// (a page with nothing is not kept: it is an error of the server rather than a collection without pictures)
		if (!names.empty())
			writeCache(cacheFile(system, getFolder(kind)), names);
	}

	std::shared_ptr<const HashTable> getHashes(const SystemInfo& system)
	{
		const std::string key = system.name;

		std::lock_guard<std::mutex> lock(sMutex);

		auto found = sHashes.find(key);
		if (found != sHashes.end())
			return found->second;

		std::vector<std::string> lines;
		if (!readCache(cacheFile(system, "hashes"), lines))
			return nullptr;

		auto table = std::make_shared<HashTable>();
		for (const std::string& line : lines)
		{
			const size_t tab = line.find('\t');
			if (tab != std::string::npos)
				(*table)[line.substr(0, tab)] = line.substr(tab + 1);
		}

		sHashes[key] = table;
		return table;
	}

	void setHashes(const SystemInfo& system, const HashTable& hashes)
	{
		std::lock_guard<std::mutex> lock(sMutex);

		sHashes[system.name] = std::make_shared<const HashTable>(hashes);

		if (!hashes.empty())
		{
			std::vector<std::string> lines;
			for (const auto& item : hashes)
				lines.push_back(item.first + "\t" + item.second);

			writeCache(cacheFile(system, "hashes"), lines);
		}
	}

	std::string getHash(FileData* game)
	{
		game->checkCrc32();
		return Utils::String::toUpper(game->getSourceFileData()->getMetadata(MetaDataId::Crc32));
	}
}
