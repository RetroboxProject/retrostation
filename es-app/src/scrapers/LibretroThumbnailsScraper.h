#pragma once
#ifndef ES_APP_SCRAPERS_LIBRETRO_THUMBNAILS_SCRAPER_H
#define ES_APP_SCRAPERS_LIBRETRO_THUMBNAILS_SCRAPER_H

#include "scrapers/LibretroThumbnailsApi.h"
#include "scrapers/Scraper.h"

#include <memory>
#include <set>

// Media-only scraper: the screenshot, the front of the box, the logo and the title screen of a game from the
// libretro-thumbnails collection. There is no account and no limit of requests.
//
// The game is found by its name (that of its file, then the one of the gamelist) against what the collection has
// for its system. When the name leaves doubts (several regions or versions, and nothing in the name chooses one),
// the CRC of the game is looked up in the databases of libretro to know which exact game it is.
class LibretroThumbnailsScraper : public Scraper
{
public:
	void generateRequests(const ScraperSearchParams& params,
		std::queue<std::unique_ptr<ScraperRequest>>& requests,
		std::vector<ScraperSearchResult>& results) override;

	bool isSupportedPlatform(SystemData* system) override;
	const std::set<ScraperMediaSource>& getSupportedMedias() override;

	bool providesMetadata() override { return false; }
	int getThreadCount(std::string& result) override { return 2; }
};

namespace LibretroScrape
{
	// What a search is about
	struct Job
	{
		const Libretro::SystemInfo* system;
		FileData* game;
		std::vector<std::string> names;       // the names to look for, the best first
		std::vector<Libretro::Kind> kinds;    // the pictures wanted
		std::set<MetaDataId> owned;           // the resources the scrape plan takes from here (empty: all)
	};

	typedef std::queue<std::unique_ptr<ScraperRequest>> Queue;

	// Step 1: the pages that list what the collection has for the system (only those that are not known yet)
	class IndexRequest : public ScraperHttpRequest
	{
	public:
		IndexRequest(Queue& queue, std::vector<ScraperSearchResult>& results, const Job& job, const std::vector<Libretro::Kind>& missing);

	protected:
		bool process(const std::string& response, std::vector<ScraperSearchResult>& results) override;

	private:
		Queue* mQueue;
		Job mJob;
		std::vector<Libretro::Kind> mMissing;
	};

	// Step 2: the games of the databases of libretro, with their CRC (only when the names did not decide)
	class DatabaseRequest : public ScraperHttpRequest
	{
	public:
		DatabaseRequest(Queue& queue, std::vector<ScraperSearchResult>& results, const Job& job);

	protected:
		bool process(const std::string& response, std::vector<ScraperSearchResult>& results) override;

	private:
		Queue* mQueue;
		Job mJob;
	};

	// The match itself: no network, it uses what the others left in the caches
	class MatchRequest : public ScraperRequest
	{
	public:
		MatchRequest(Queue& queue, std::vector<ScraperSearchResult>& results, const Job& job, bool hashesKnown);

		void update() override;

	private:
		Queue* mQueue;
		Job mJob;
		bool mHashesKnown; // the databases were already asked for (they may not have the game)
	};
}

#endif // ES_APP_SCRAPERS_LIBRETRO_THUMBNAILS_SCRAPER_H
