#pragma once
#ifndef ES_APP_SCRAPERS_STEAMGRIDDB_SCRAPER_H
#define ES_APP_SCRAPERS_STEAMGRIDDB_SCRAPER_H

#include "scrapers/Scraper.h"
#include "scrapers/SteamGridDBApi.h"

// Media-only scraper: banners, covers, icons and logos from SteamGridDB.
//
// It never provides text metadata. This class is the automatic path, used by the multi-game scrape: the
// best matching game is picked and so is its best rated picture of every kind the scrape plan takes from
// SteamGridDB. The single-game scrape lets the user choose the game and the pictures instead (see ManualScrape).
class SteamGridDBScraper : public Scraper
{
public:
	void generateRequests(const ScraperSearchParams& params,
		std::queue<std::unique_ptr<ScraperRequest>>& requests,
		std::vector<ScraperSearchResult>& results) override;

	bool isSupportedPlatform(SystemData* system) override;
	const std::set<ScraperMediaSource>& getSupportedMedias() override;

	bool providesMetadata() override { return false; }

	// Fails (negative value) when there is no API key
	int getThreadCount(std::string& result) override;
};

// Step 1 of the automatic path: finds the game
class SteamGridDBSearchRequest : public ScraperHttpRequest
{
public:
	SteamGridDBSearchRequest(std::queue<std::unique_ptr<ScraperRequest>>& requestsWrite, std::vector<ScraperSearchResult>& resultsWrite,
		const std::string& searchTerm, const std::set<MetaDataId>& wanted, HttpReqOptions options = SteamGridDB::requestOptions());

protected:
	bool process(const std::string& response, std::vector<ScraperSearchResult>& results) override;

private:
	std::queue<std::unique_ptr<ScraperRequest>>* mRequestQueue;
	std::string mSearchTerm;
	std::set<MetaDataId> mWanted; // resources the scrape plan takes from SteamGridDB (empty: all)
};

// Step 2 of the automatic path: the pictures of the game (one request per wanted kind, chained)
class SteamGridDBAssetsRequest : public ScraperHttpRequest
{
public:
	// "kinds" must not be empty
	SteamGridDBAssetsRequest(std::vector<ScraperSearchResult>& resultsWrite, const SteamGridDB::Game& game,
		const std::vector<SteamGridDB::AssetKind>& kinds, bool severalGames, HttpReqOptions options = SteamGridDB::requestOptions());

protected:
	bool process(const std::string& response, std::vector<ScraperSearchResult>& results) override;

private:
	static std::string getDependencyId(SteamGridDB::AssetKind kind);

	SteamGridDB::Game mGame;
	std::vector<SteamGridDB::AssetKind> mKinds;
	bool mSeveralGames; // the search found others: the one of the pictures was a guess
};

#endif // ES_APP_SCRAPERS_STEAMGRIDDB_SCRAPER_H
