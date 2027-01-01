#pragma once
#ifndef ES_APP_SCRAPERS_STEAMGRIDDB_API_H
#define ES_APP_SCRAPERS_STEAMGRIDDB_API_H

#include <string>
#include <vector>

#include "HttpReq.h"
#include "MetaData.h"

class FileData;

// Thin client for the SteamGridDB REST API (v2): URL building, JSON parsing and a few blocking helpers.
// It is shared by the automatic scraper (SteamGridDBScraper) and by the interactive screens, which
// let the user pick the game and the images by hand.
namespace SteamGridDB
{
	// Settings key holding the API key (SteamGridDB profile -> Preferences -> API)
	extern const char* const API_KEY_SETTING;

	// The kinds of artwork EmulationStation scrapes from SteamGridDB
	enum class AssetKind
	{
		Grid, // game cover (vertical grid)  -> <thumbnail>, "-thumb"
		Hero, // wide banner                 -> <image>,     "-image"
		FrontHero, // the same art           -> media folder of the frontend, "_hero"
		Logo, // transparent game logo       -> <marquee>,   "-marquee"
		Icon  // square game icon            -> <icon>,      "-icon"
	};

	struct Game
	{
		std::string id;
		std::string name;
		int year = 0;                    // 0 when unknown
		std::vector<std::string> types;  // stores / platforms SteamGridDB knows the game on ("steam", "gog"...)
		bool verified = false;
	};

	struct Asset
	{
		std::string id;
		std::string url;        // full size image
		std::string thumbUrl;   // small preview
		std::string author;
		int width = 0;
		int height = 0;
		int score = 0;          // upvotes - downvotes
	};

	// Every kind, in the order the interactive screens ask for them
	const std::vector<AssetKind>& getAllKinds();

	// Where each kind ends up in the gamelist (-thumb / -marquee / -icon)
	MetaDataId getMetadataId(AssetKind kind);

	// The kind of artwork SteamGridDB provides for a resource of the gamelist, if any
	bool getKind(MetaDataId id, AssetKind& kind);

	bool hasApiKey();

	// Request options with the authentication headers. Safe to call from any thread.
	HttpReqOptions requestOptions();

	std::string searchUrl(const std::string& term);
	std::string assetsUrl(AssetKind kind, const std::string& gameId);

	// Both parsers return false (and fill "error") when the payload is not a valid API answer
	bool parseGames(const std::string& json, std::vector<Game>& games, std::string& error);
	bool parseAssets(const std::string& json, std::vector<Asset>& assets, std::string& error);

	// Blocking requests: call them from a worker thread (GuiLoading), never from the UI thread.
	// An empty result with no error means "nothing found".
	bool searchGames(const std::string& term, std::vector<Game>& games, std::string& error);
	bool fetchAssets(AssetKind kind, const std::string& gameId, std::vector<Asset>& assets, std::string& error);

	// Case, accents-agnostic comparison key ("Sonic the Hedgehog" == "sonic the hedgehog!")
	std::string normalizeName(const std::string& name);

	// Moves the games whose name equals the searched one to the top (stable for the rest)
	void rankGames(std::vector<Game>& games, const std::string& searched);

	// Second line of the game list: release year and the stores/platforms that tell homonyms apart
	std::string describeGame(const Game& game);

	// Name to search for a game of the library (the clean name of the file)
	std::string getSearchTerm(FileData* game, const std::string& nameOverride);
}

#endif // ES_APP_SCRAPERS_STEAMGRIDDB_API_H
