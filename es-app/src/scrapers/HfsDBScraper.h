#pragma once

#ifndef ES_APP_SCRAPERS_HFSDB_SCRAPER_H
#define ES_APP_SCRAPERS_HFSDB_SCRAPER_H

#ifdef HFS_DEV_LOGIN

#include "scrapers/TokenScraper.h"

class HfsDBScraper : public TokenScraper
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

class HfsDBRequest : public TokenScraperRequest
{
public:
	using TokenScraperRequest::TokenScraperRequest;

protected:
	bool process(const std::string& response, std::vector<ScraperSearchResult>& results) override;
};

#endif

#endif // ES_APP_SCRAPERS_HFSDB_SCRAPER_H
