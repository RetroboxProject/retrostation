#pragma once
#ifndef ES_APP_SCRAPERS_TOKEN_SCRAPER_H
#define ES_APP_SCRAPERS_TOKEN_SCRAPER_H

#include <map>
#include <string>

#include "scrapers/Scraper.h"
#include "utils/TimeUtil.h"

#include <rapidjson/document.h>


// What the scrapers that ask a JSON API with a token (IGDB, HfsDB) have in common: the token, that is asked again
// when it is old, the name that is searched and the platforms that the API knows.
class TokenScraper : public Scraper
{
protected:
	// Asks the API for a new token; false when it cannot be had (no credentials, no answer)
	virtual bool requestToken(std::string& token) = 0;

	// The token of the API: the one that is kept while it is young, or a new one
	bool ensureToken();

	// To be called first by generateRequests: false when there is no token (and an exception when it is not a
	// manual scrape, to tell the user that the credentials are not good)
	bool beginSearch(const ScraperSearchParams& params);

	// POST "options" to "url" and take the string of the member "member" of the answer as the token
	static bool readToken(const std::string& url, HttpReqOptions& options, const char* member, std::string& token);

	// What is searched for: the name the user typed, or the one of the file without what is in parentheses
	static std::string searchName(const ScraperSearchParams& params);

	// Whether the API has any of the platforms of the system (its ids are the values of "ids")
	template <typename Map>
	static bool knowsPlatform(SystemData* system, const Map& ids)
	{
		for (auto platform : system->getPlatformIds())
			if (ids.find(platform) != ids.cend())
				return true;

		return false;
	}

	std::string mToken;

private:
	Utils::Time::DateTime mTokenDate;
};

// A request to one of those APIs
class TokenScraperRequest : public ScraperHttpRequest
{
public:
	TokenScraperRequest(std::vector<ScraperSearchResult>& resultsWrite, const std::string& url, HttpReqOptions* options, bool isArcade, bool isManualScrape)
		: ScraperHttpRequest(resultsWrite, url, options), mIsManualScrape(isManualScrape), mIsArcade(isArcade) {}

	bool retryOn249() override { return !mIsManualScrape; }

protected:
	// Reads the answer as JSON; false (and the error logged) when it is not
	bool parseResponse(const std::string& response, rapidjson::Document& doc, const char* who);

	bool mIsManualScrape;
	bool mIsArcade;
};

#endif // ES_APP_SCRAPERS_TOKEN_SCRAPER_H
