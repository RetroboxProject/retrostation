#pragma once
#ifndef ES_APP_SCRAPERS_MANUAL_SCRAPE_H
#define ES_APP_SCRAPERS_MANUAL_SCRAPE_H

#include <functional>

#include "scrapers/Scraper.h"

class Window;

// Scrape of a single game, driven by the user and following the scrape plan (see ScrapePlan).
//
// Each scraper of the plan runs in turn: the user picks the game among its results, and for
// SteamGridDB also the game and each image. The result carries what the plan takes from all of them,
// with the media already downloaded; "importIds" says which resources have to be imported.
//
// "onDone" is called only if something was scraped; cancelling any screen cancels the scrape.
namespace ManualScrape
{
	typedef std::function<void(const ScraperSearchResult&)> DoneFunc;

	void start(Window* window, const ScraperSearchParams& params, const DoneFunc& onDone);
}

#endif // ES_APP_SCRAPERS_MANUAL_SCRAPE_H
