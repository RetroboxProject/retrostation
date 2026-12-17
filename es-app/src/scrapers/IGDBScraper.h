#pragma once

#ifndef ES_APP_SCRAPERS_IGDBDB_SCRAPER_H
#define ES_APP_SCRAPERS_IGDBDB_SCRAPER_H

#include "scrapers/TokenScraper.h"

class IGDBScraper : public TokenScraper
{
public:
	void generateRequests(const ScraperSearchParams& params,
		std::queue<std::unique_ptr<ScraperRequest>>& requests,
		std::vector<ScraperSearchResult>& results) override;

	bool isSupportedPlatform(SystemData* system) override;

	const std::set<ScraperMediaSource>& getSupportedMedias() override;

protected:
	bool requestToken(std::string& token) override;
};

class IGDBRequest : public TokenScraperRequest
{
public:
	using TokenScraperRequest::TokenScraperRequest;

protected:
	bool process(const std::string& response, std::vector<ScraperSearchResult>& results) override;
};

#endif // ES_APP_SCRAPERS_IGDBDB_SCRAPER_H
