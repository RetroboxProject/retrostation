#include "scrapers/SteamGridDBScraper.h"

#include "FileData.h"
#include "LocaleES.h"
#include "Log.h"
#include "SystemData.h"

#include <algorithm>
#include <tuple>

using namespace SteamGridDB;

const std::set<Scraper::ScraperMediaSource>& SteamGridDBScraper::getSupportedMedias()
{
	static std::set<ScraperMediaSource> mdds =
	{
		ScraperMediaSource::Screenshot, // heroes -> image
		ScraperMediaSource::Box2d,      // grids  -> box
		ScraperMediaSource::Marquee,    // logos  -> logo
		ScraperMediaSource::Icon        // icons  -> icon
	};

	return mdds;
}

// SteamGridDB is not organised by console: any system can look its games up
bool SteamGridDBScraper::isSupportedPlatform(SystemData* system)
{
	return true;
}

int SteamGridDBScraper::getThreadCount(std::string& result)
{
	if (!hasApiKey())
	{
		result = _("SteamGridDB API key is missing. Set it in Scraper -> Accounts.");
		return -1;
	}

	return 2;
}

void SteamGridDBScraper::generateRequests(const ScraperSearchParams& params, std::queue<std::unique_ptr<ScraperRequest>>& requests, std::vector<ScraperSearchResult>& results)
{
	if (!hasApiKey())
		throw std::runtime_error(_("SteamGridDB API key is missing. Set it in Scraper -> Accounts."));

	requests.push(std::unique_ptr<ScraperRequest>(new SteamGridDBSearchRequest(requests, results, getSearchTerm(params.game, params.nameOverride), params.ownedIds)));
}

// ---------------------------------------------------------------------------------------------------------------------

SteamGridDBSearchRequest::SteamGridDBSearchRequest(std::queue<std::unique_ptr<ScraperRequest>>& requestsWrite, std::vector<ScraperSearchResult>& resultsWrite,
	const std::string& searchTerm, const std::set<MetaDataId>& wanted, HttpReqOptions options)
	: ScraperHttpRequest(resultsWrite, searchUrl(searchTerm), &options), mRequestQueue(&requestsWrite), mSearchTerm(searchTerm), mWanted(wanted)
{
}

bool SteamGridDBSearchRequest::process(const std::string& response, std::vector<ScraperSearchResult>& results)
{
	std::vector<Game> games;
	std::string error;
	if (!parseGames(response, games, error))
	{
		setError(error);
		LOG(LogError) << "SteamGridDBSearchRequest - " << error;
		return false;
	}

	// Nothing found: no more requests, no results
	if (games.empty())
		return true;

	// Without a person to ask, the exact name wins and otherwise the most relevant result does
	rankGames(games, mSearchTerm);

	std::vector<AssetKind> kinds;
	for (auto kind : getAllKinds())
		if (mWanted.empty() || mWanted.count(getMetadataId(kind)) != 0)
			kinds.push_back(kind);

	if (!kinds.empty())
		mRequestQueue->push(std::unique_ptr<ScraperRequest>(new SteamGridDBAssetsRequest(results, games.front(), kinds)));

	return true;
}

// ---------------------------------------------------------------------------------------------------------------------

std::string SteamGridDBAssetsRequest::getDependencyId(AssetKind kind)
{
	return std::to_string((int) kind);
}

SteamGridDBAssetsRequest::SteamGridDBAssetsRequest(std::vector<ScraperSearchResult>& resultsWrite, const Game& game,
	const std::vector<AssetKind>& kinds, HttpReqOptions options)
	: ScraperHttpRequest(resultsWrite, assetsUrl(kinds.front(), game.id), &options), mGame(game), mKinds(kinds)
{
	// The first kind is the main request; the others are fetched right after it, with the same headers
	for (size_t i = 1; i < kinds.size(); i++)
		mDependencyQueue.push(std::make_pair(getDependencyId(kinds[i]), assetsUrl(kinds[i], game.id)));
}

bool SteamGridDBAssetsRequest::process(const std::string& response, std::vector<ScraperSearchResult>& results)
{
	ScraperSearchResult result("SteamGridDB");
	result.mdl.set(MetaDataId::Name, mGame.name);

	for (size_t i = 0; i < mKinds.size(); i++)
	{
		const std::string& json = (i == 0) ? response : getDependencyResponse(getDependencyId(mKinds[i]));
		if (json.empty())
			continue;

		std::vector<Asset> assets;
		std::string error;
		if (!parseAssets(json, assets, error))
		{
			LOG(LogWarning) << "SteamGridDBAssetsRequest - " << error;
			continue;
		}

		// Nobody to ask: the best rated one, and the newest among equals
		const auto best = std::max_element(assets.begin(), assets.end(),
			[](const Asset& a, const Asset& b) { return std::tie(a.score, a.id) < std::tie(b.score, b.id); });

		if (best != assets.end())
			result.urls[getMetadataId(mKinds[i])] = ScraperSearchItem(best->url);
	}

	if (result.hasMedia())
	{
		for (const auto& url : result.urls)
			result.importIds.insert(url.first);

		results.push_back(result);
	}

	return true;
}
