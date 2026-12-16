#pragma once
#ifndef ES_APP_SCRAPERS_LIBRETRO_THUMBNAILS_API_H
#define ES_APP_SCRAPERS_LIBRETRO_THUMBNAILS_API_H

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "MetaData.h"

class FileData;

// The libretro-thumbnails collection (https://thumbnails.libretro.com): one folder per system, named after the
// No-Intro / Redump set it covers, with the pictures of every game named exactly as the game is in that set.
//
// A game is looked up by its name and, when the name does not decide it, by the hash of its file (the databases of
// libretro tell which game a hash is). This namespace holds what does not need the network or the scraper
// machinery: the systems, the names, the matching and the caches. LibretroThumbnailsScraper does the requests.
namespace Libretro
{
	// The pictures of a game that the collection has
	enum class Kind
	{
		Snap,   // Named_Snaps:   a screenshot of the game      -> <image>
		Boxart, // Named_Boxarts: the front of the box          -> <thumbnail>
		Logo,   // Named_Logos:   the logo of the game          -> <marquee>
		Title   // Named_Titles:  the title screen              -> <titleshot>
	};

	const std::vector<Kind>& getAllKinds();

	// The folder of a kind, and the resource of the gamelist it fills
	const char* getFolder(Kind kind);
	MetaDataId getMetadataId(Kind kind);
	bool getKind(MetaDataId id, Kind& kind);

	// A system of ES and the set of libretro that covers it
	struct SystemInfo
	{
		const char* system;    // name of the system in ES
		const char* name;      // "Sega - Mega Drive - Genesis"
		const char* database;  // where its database is, under libretro-database/metadat: "no-intro" or "redump"
	};

	// Null when the collection has nothing for the system
	const SystemInfo* findSystem(const std::string& systemName);

	// The name of a picture in the collection: the name of the game with what the file systems do not accept changed to "_"
	std::string sanitizeName(const std::string& name);

	// What the name of a game is made of: the title and what the parentheses say (regions, languages, revisions...)
	struct ParsedName
	{
		std::string key;                // the title, compared without case, accents, signs or the article ("The Legend of Zelda" == "Legend of Zelda, The")
		std::vector<std::string> tags;  // each item of each (...), in lower case
	};

	ParsedName parseName(const std::string& name);

	// One picture of the collection
	struct Entry
	{
		std::string name;  // without the extension
		ParsedName parsed;
	};

	// The pictures of a kind of one system
	class Index
	{
	public:
		explicit Index(const std::vector<std::string>& names);

		bool empty() const { return mEntries.empty(); }
		size_t size() const { return mEntries.size(); }

		// The name of the picture that matches best a game called "wanted"; empty when none does.
		// "decided" tells whether the name alone settles it (an exact name, or only one candidate, or one that
		// is clearly better); when it is false the hash of the game should be asked.
		std::string find(const std::string& wanted, bool& decided) const;

		const std::vector<Entry>& entries() const { return mEntries; }

	private:
		std::vector<Entry> mEntries;
		std::multimap<std::string, size_t> mByKey; // title key -> entries
		std::map<std::string, size_t> mByName;
	};

	// The databases of libretro: which game a CRC32 is
	typedef std::map<std::string, std::string> HashTable; // CRC (upper case) -> name

	// Both are tolerant: what they can not read is skipped
	std::vector<std::string> parseListing(const std::string& html);   // the names of the .png files in an index page
	HashTable parseDatabase(const std::string& dat);

	// Where the requests go
	std::string getListingUrl(const SystemInfo& system, Kind kind);
	std::string getPictureUrl(const SystemInfo& system, Kind kind, const std::string& name);
	std::string getDatabaseUrl(const SystemInfo& system);

	// What was downloaded, kept in memory and on disk (a month): so a scrape of many games asks only once.
	// All of them are safe to call from any thread. Null when it is not known (yet).
	std::shared_ptr<const Index> getIndex(const SystemInfo& system, Kind kind);
	void setIndex(const SystemInfo& system, Kind kind, const std::vector<std::string>& names);

	std::shared_ptr<const HashTable> getHashes(const SystemInfo& system);
	void setHashes(const SystemInfo& system, const HashTable& hashes);

	// The CRC of the file of a game, as the databases write it (empty when it can not be known)
	std::string getHash(FileData* game);
}

#endif // ES_APP_SCRAPERS_LIBRETRO_THUMBNAILS_API_H
