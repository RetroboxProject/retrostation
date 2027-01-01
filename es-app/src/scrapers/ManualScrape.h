#pragma once
#ifndef ES_APP_SCRAPERS_MANUAL_SCRAPE_H
#define ES_APP_SCRAPERS_MANUAL_SCRAPE_H

#include <functional>
#include <memory>

#include "scrapers/Scraper.h"

class Window;

// Scrape of a single game, driven by the user and following the scrape plan (see ScrapePlan).
//
// Each scraper of the plan runs in turn: the user picks the game among its results, and for
// SteamGridDB also the game and each image. The result carries what the plan takes from all of them,
// with the media already downloaded; "importIds" says which resources have to be imported.
//
// "onDone" is called only if something was scraped; cancelling any screen cancels the scrape.
//
// A multi-game scrape can leave games for this one (see ask), when there was more than one candidate.
namespace ManualScrape
{
	typedef std::function<void(const ScraperSearchResult&)> DoneFunc;

	// "providers": these scrapers alone (empty: the ones of the plan). "onEnd" is called however the scrape ends
	void start(Window* window, const ScraperSearchParams& params, const DoneFunc& onDone,
		const std::vector<std::string>& providers = {}, const std::function<void()>& onEnd = nullptr);

	// Puts what was scraped into the game and saves it
	void save(FileData* game, const ScraperSearchResult& result);

	// A game that a multi-game scrape left for the person, and the scrapers that had doubts about it
	struct Question
	{
		ScraperSearchParams params;
		std::vector<std::string> providers;
	};
	typedef std::shared_ptr<std::vector<Question>> Questions;

	// Asks about them, one after another
	void ask(Window* window, const Questions& questions, size_t index = 0);
}

#endif // ES_APP_SCRAPERS_MANUAL_SCRAPE_H
