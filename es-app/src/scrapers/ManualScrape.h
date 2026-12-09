#pragma once
#ifndef ES_APP_SCRAPERS_MANUAL_SCRAPE_H
#define ES_APP_SCRAPERS_MANUAL_SCRAPE_H

#include <functional>

#include "scrapers/Scraper.h"

class Window;

// Scrape of a single game, driven by the user.
//
// The user chooses what to scrape (every mode of ScrapeMode, or a search over all the metadata
// scrapers), picks the game among the results, and for SteamGridDB also the game and each image.
// The result is complete: its media are already downloaded, and "importTypes" / "mediaOnly" say
// how MetaDataList::importScrappedMetadata has to import it.
//
// "onDone" is called only if something was scraped; cancelling any screen cancels the scrape.
namespace ManualScrape
{
	typedef std::function<void(const ScraperSearchResult&)> DoneFunc;

	void start(Window* window, const ScraperSearchParams& params, const DoneFunc& onDone);
}

#endif // ES_APP_SCRAPERS_MANUAL_SCRAPE_H
