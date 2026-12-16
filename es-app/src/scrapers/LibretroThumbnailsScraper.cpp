#include "scrapers/LibretroThumbnailsScraper.h"

#include <algorithm>

#include "FileData.h"
#include "Log.h"
#include "SystemData.h"
#include "utils/FileSystemUtil.h"

using namespace Libretro;
using namespace LibretroScrape;

const std::set<Scraper::ScraperMediaSource>& LibretroThumbnailsScraper::getSupportedMedias()
{
	static std::set<ScraperMediaSource> mdds =
	{
		ScraperMediaSource::Screenshot, // Named_Snaps   -> image
		ScraperMediaSource::Box2d,      // Named_Boxarts -> box
		ScraperMediaSource::Marquee,    // Named_Logos   -> logo
		ScraperMediaSource::TitleShot   // Named_Titles  -> title screen
	};

	return mdds;
}

bool LibretroThumbnailsScraper::isSupportedPlatform(SystemData* system)
{
	return system != nullptr && findSystem(system->getName()) != nullptr;
}

void LibretroThumbnailsScraper::generateRequests(const ScraperSearchParams& params, std::queue<std::unique_ptr<ScraperRequest>>& requests, std::vector<ScraperSearchResult>& results)
{
	Job job;
	job.system = findSystem(params.game->getSystemName());
	job.game = params.game;

	// Nothing for the systems that the collection does not have
	if (job.system == nullptr)
		return;

	// the name that was asked for by hand, the one of the file (the collection names games like No-Intro does), the one of the gamelist
	auto add = [&job](const std::string& name)
	{
		if (!name.empty() && std::find(job.names.begin(), job.names.end(), name) == job.names.end())
			job.names.push_back(name);
	};

	add(params.nameOverride);
	add(Utils::FileSystem::getStem(params.game->getPath()));
	add(params.game->getName());

	// the pictures that the scrape plan takes from here (all of them if it does not say)
	job.owned = params.ownedIds;

	// (a screenshot of the game is also the one that the media folder of the frontend asks for)
	for (Kind kind : getAllKinds())
		if (job.owned.empty() || job.owned.count(getMetadataId(kind)) != 0 || (kind == Kind::Snap && job.owned.count(MetaDataId::FrontScreenshot) != 0))
			job.kinds.push_back(kind);

	std::vector<Kind> missing;
	for (Kind kind : job.kinds)
		if (getIndex(*job.system, kind) == nullptr)
			missing.push_back(kind);

	if (missing.empty())
		requests.push(std::unique_ptr<ScraperRequest>(new MatchRequest(requests, results, job, false)));
	else
		requests.push(std::unique_ptr<ScraperRequest>(new IndexRequest(requests, results, job, missing)));
}

// ---------------------------------------------------------------------------------------------------------------------

IndexRequest::IndexRequest(Queue& queue, std::vector<ScraperSearchResult>& results, const Job& job, const std::vector<Kind>& missing)
	: ScraperHttpRequest(results, getListingUrl(*job.system, missing.front())), mQueue(&queue), mJob(job), mMissing(missing)
{
	// The first page is the main request; the others come right after it
	for (size_t i = 1; i < missing.size(); i++)
		mDependencyQueue.push(std::make_pair(getFolder(missing[i]), getListingUrl(*job.system, missing[i])));
}

bool IndexRequest::process(const std::string& response, std::vector<ScraperSearchResult>& results)
{
	for (size_t i = 0; i < mMissing.size(); i++)
	{
		const std::string page = (i == 0) ? response : getDependencyResponse(getFolder(mMissing[i]));
		setIndex(*mJob.system, mMissing[i], parseListing(page));
	}

	mQueue->push(std::unique_ptr<ScraperRequest>(new MatchRequest(*mQueue, results, mJob, false)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------

DatabaseRequest::DatabaseRequest(Queue& queue, std::vector<ScraperSearchResult>& results, const Job& job)
	: ScraperHttpRequest(results, getDatabaseUrl(*job.system)), mQueue(&queue), mJob(job)
{
}

bool DatabaseRequest::process(const std::string& response, std::vector<ScraperSearchResult>& results)
{
	setHashes(*mJob.system, parseDatabase(response));

	mQueue->push(std::unique_ptr<ScraperRequest>(new MatchRequest(*mQueue, results, mJob, true)));
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------

MatchRequest::MatchRequest(Queue& queue, std::vector<ScraperSearchResult>& results, const Job& job, bool hashesKnown)
	: ScraperRequest(results), mQueue(&queue), mJob(job), mHashesKnown(hashesKnown)
{
}

void MatchRequest::update()
{
	if (mStatus != ASYNC_IN_PROGRESS)
		return;

	struct Found
	{
		std::string name;
		bool decided = false;
	};

	std::vector<Found> found(mJob.kinds.size());
	bool allDecided = true;

	// By the name: the first of the names that decides it, or else the best guess
	for (size_t i = 0; i < mJob.kinds.size(); i++)
	{
		auto index = getIndex(*mJob.system, mJob.kinds[i]);
		if (index == nullptr)
			continue;

		for (const std::string& name : mJob.names)
		{
			bool decided = false;
			const std::string picture = index->find(name, decided);

			if (picture.empty())
				continue;

			if (found[i].name.empty() || decided)
			{
				found[i].name = picture;
				found[i].decided = decided;
			}

			if (decided)
				break;
		}

		allDecided = allDecided && found[i].decided;
	}

	// The name did not decide: the hash of the game tells which game it is
	if (!allDecided)
	{
		auto hashes = getHashes(*mJob.system);

		if (hashes == nullptr && !mHashesKnown)
		{
			// the databases are not here yet: they are asked for, and the match is made again when they come
			mQueue->push(std::unique_ptr<ScraperRequest>(new DatabaseRequest(*mQueue, mResults, mJob)));
			setStatus(ASYNC_DONE);
			return;
		}

		if (hashes != nullptr)
		{
			const std::string crc = getHash(mJob.game);
			auto game = crc.empty() ? hashes->end() : hashes->find(crc);

			if (game != hashes->end())
				for (size_t i = 0; i < mJob.kinds.size(); i++)
				{
					if (found[i].decided)
						continue;

					auto index = getIndex(*mJob.system, mJob.kinds[i]);
					bool decided = false;
					const std::string picture = index != nullptr ? index->find(game->second, decided) : "";

					if (!picture.empty())
					{
						found[i].name = picture;
						found[i].decided = true;
					}
				}
		}
	}

	ScraperSearchResult result("Libretro");

	for (size_t i = 0; i < mJob.kinds.size(); i++)
		if (!found[i].name.empty())
		{
			// (what the list of a single-game scrape shows: the game that was found)
			if (result.mdl.get(MetaDataId::Name).empty())
				result.mdl.set(MetaDataId::Name, found[i].name);

			const std::string url = getPictureUrl(*mJob.system, mJob.kinds[i], found[i].name);

			auto add = [&result, &url](MetaDataId id)
			{
				result.urls[id] = ScraperSearchItem(url, ".png");
				result.importIds.insert(id);
			};

			const MetaDataId id = getMetadataId(mJob.kinds[i]);
			if (mJob.owned.empty() || mJob.owned.count(id) != 0)
				add(id);

			if (mJob.kinds[i] == Kind::Snap && mJob.owned.count(MetaDataId::FrontScreenshot) != 0)
				add(MetaDataId::FrontScreenshot);
		}

	if (result.hasMedia())
		mResults.push_back(result);

	setStatus(ASYNC_DONE);
}
