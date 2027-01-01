#pragma once
#ifndef ES_APP_SCRAPERS_SCRAPER_H
#define ES_APP_SCRAPERS_SCRAPER_H

#include <SDL_stdinc.h>
#include "AsyncHandle.h"
#include "HttpReq.h"
#include "MetaData.h"
#include <functional>
#include <memory>
#include <queue>
#include <utility>
#include <set>
#include <string>
#include <assert.h>
#include "FileData.h"

class FileData;
class SystemData;
class MDResolveHandle;

struct ScraperSearchParams
{
	ScraperSearchParams()
	{ 
		overWriteMedias = true; 
		isManualScrape = false;
		forceOverwrite = false;
	}

	SystemData* system;
	FileData* game;

	bool isManualScrape;
	bool overWriteMedias;
	std::string nameOverride;

	// The scraper a manual search is restricted to (see ScrapePlan)
	std::string scraperFilter;

	// What this search is meant to provide: the resources the scrape plan takes from this scraper.
	// Whatever else the scraper offers is neither downloaded nor imported. Empty: no restriction.
	std::set<MetaDataId> ownedIds;

	// The user explicitly picked the media: replace the existing files regardless of the
	// "overwrite medias" setting.
	bool forceOverwrite;

	std::string getGameName()
	{
		return "[" + game->getSystemName() + "] " + game->getName();
	}
};

struct ScraperSearchItem
{
	ScraperSearchItem() {};
	ScraperSearchItem(const std::string url) { this->url = url; };
	ScraperSearchItem(const std::string url, const std::string format) { this->url = url; this->format = format; };

	std::string url;
	std::string format;
};

struct ScraperSearchResult
{
	ScraperSearchResult() : mdl(GAME_METADATA) { };
	ScraperSearchResult(std::string scraperName) : mdl(GAME_METADATA) { scraper = scraperName; };

	MetaDataList	mdl;
	std::string		p2k;
	std::string		scraper;

	// There was more than one candidate and the first one was taken
	bool conflict = false;

	// The fields of the result that are imported into the game. Everything else the scraper
	// returned is ignored, so that each resource comes only from the source the user chose.
	std::set<MetaDataId> importIds;

	std::map<MetaDataId, ScraperSearchItem> urls;

	// Puts what was scraped into the game (it is not saved)
	void importInto(FileData* game) const;

	bool hasMedia()
	{
		for (auto url : urls)
			if (!url.second.url.empty())
				return true;

		return false;
	}

	// Limits what is imported to the given resources: the media of the others will not be downloaded.
	void restrictTo(const std::set<MetaDataId>& ids);

	// Adds what another result imports (fields, media urls or already downloaded paths) to this one.
	void merge(const ScraperSearchResult& other);

	std::unique_ptr<MDResolveHandle> resolveMetaDataAssets(const ScraperSearchParams& search);
};

class ScraperRequest : public AsyncHandle
{
public:
	ScraperRequest(std::vector<ScraperSearchResult>& resultsWrite) : mResults(resultsWrite) {};

	// returns "true" once we're done
	virtual void update() = 0;
	
protected:
	std::vector<ScraperSearchResult>& mResults;
};

// a single HTTP request that needs to be processed to get the results
class ScraperHttpRequest : public ScraperRequest
{
public:
	ScraperHttpRequest(std::vector<ScraperSearchResult>& resultsWrite, const std::string& url, HttpReqOptions* options = nullptr);
	~ScraperHttpRequest();

	std::string getDependencyResponse(const std::string& id) const;

	virtual void update() override;
	virtual bool retryOn249() { return true; }
	virtual bool isNotFound(HttpReq::Status status) { return status == HttpReq::REQ_404_NOTFOUND; }

protected:
	virtual bool process(const std::string& response, std::vector<ScraperSearchResult>& results) = 0;
	virtual void preProcess(const std::string& response) { }

private:
	HttpReq* mRequest;
	HttpReqOptions mOptions;
	int	mRetryCount;

	int mOverQuotaPendingTime;
	int mOverQuotaRetryDelay;
	int mOverQuotaRetryCount;

	std::map<std::string, std::string> mResponses;
	std::string mDependencyId;

protected:
	std::string mUrl;
	std::queue<std::pair<std::string, std::string>> mDependencyQueue;
};

// a request to get a list of results
class ScraperSearchHandle : public AsyncHandle
{
	friend class Scraper;

public:
	ScraperSearchHandle();

	virtual void update();
	inline const std::vector<ScraperSearchResult>& getResults() const { assert(mStatus != ASYNC_IN_PROGRESS); return mResults; }

protected:
	std::queue<std::unique_ptr<ScraperRequest>> mRequestQueue;
	std::vector<ScraperSearchResult> mResults;
};

typedef void (*generate_scraper_requests_func)(const ScraperSearchParams& params, std::queue< std::unique_ptr<ScraperRequest> >& requests, std::vector<ScraperSearchResult>& results);

// -------------------------------------------------------------------------

class ImageDownloadHandle : public AsyncHandle
{
public:
	ImageDownloadHandle(const std::string& url, const std::string& path, int maxWidth, int maxHeight);
	~ImageDownloadHandle();

	void update() override;

	virtual int getPercent();
	std::string getImageFileName() { return mSavePath; }

private:
	void request(const std::string& url);
	void retryIn(int milliseconds);

	HttpReq* mRequest = nullptr;

	int	mRetryCount;
	int mOverQuotaRetryDelay;
	int mOverQuotaRetryCount;
	int mFailureCount = 0;
	Uint32 mRetryTime = 0; // when it is asked for again (0: it is not waiting)

	std::string mSavePath;
	int mMaxWidth;
	int mMaxHeight;
};


// Meta data asset downloading stuff.
class MDResolveHandle : public AsyncHandle
{
public:
	MDResolveHandle(const ScraperSearchResult& result, const ScraperSearchParams& search);

	void update() override;
	inline const ScraperSearchResult& getResult() const { return mResult; } //  assert(mStatus == ASYNC_DONE); -> FCA : Why ???

	std::string getCurrentItem() {
		return mCurrentItem;
	}

	int getPercent() {
		return mPercent;
	}

	std::unique_ptr<ImageDownloadHandle> downloadImageAsync(const std::string& url, const std::string& saveAs, bool resize = true);

private:
	ScraperSearchResult mResult;

	class ResolvePair
	{	
	public:
		ResolvePair(std::function<std::unique_ptr<ImageDownloadHandle>()> _invoker, std::function<void(ImageDownloadHandle* result)> _function, std::string _name, std::string _source)
		{
			func = _invoker;
			onFinished = _function;
			name = _name;
			source = _source;
		}

		void Run()
		{
			handle = func();
		}
	
		std::function<void(ImageDownloadHandle* result)> onFinished;
		std::string name;
		std::string source;

		std::unique_ptr<ImageDownloadHandle> handle;

	private:
		std::function<std::unique_ptr<ImageDownloadHandle>()> func;
	};

	std::vector<ResolvePair*> mFuncs;
	std::string mCurrentItem;
	std::string mSource;
	int mPercent;
};

class Scraper
{
public:
	enum ScraperMediaSource
	{
		Screenshot = 1,
		Video = 2,
		Marquee = 3,
		Box2d = 4,
		Box3d = 5,
		FanArt = 6,
		TitleShot = 7,
		Cartridge = 8,
		Map = 9,
		Manual = 10,
		Wheel = 11,
		Mix = 12,
		BoxBack = 13,
		Magazine = 14,
		PadToKey = 15,
		Ratings = 16,
		Bezel_16_9 = 17,
		ShortTitle = 18,
		Region = 19,
		WheelHD = 20,
		Icon = 21,
		Hero = 22,
	};

	static std::vector<std::pair<std::string, Scraper*>> scrapers;
	
	static Scraper* getScraper(const std::string name);
	

	static std::vector<std::string> getScraperList();

	//About the same as "~/.emulationstation/downloaded_images/[system_name]/[game_name].[url's extension]".
	//Will create the "downloaded_images" and "subdirectory" directories if they do not exist.
	static std::string getSaveAsPath(FileData* game, const MetaDataId metadataId, const std::string& url);

	virtual	bool isSupportedPlatform(SystemData* system) = 0;
	virtual const std::set<ScraperMediaSource>& getSupportedMedias() = 0;

	// False for scrapers that only provide media (like SteamGridDB): they can't identify a game
	// by themselves nor fill its text metadata, so they never take part in a plain game search.
	virtual bool providesMetadata() { return true; }

	std::unique_ptr<ScraperSearchHandle> search(const ScraperSearchParams& params);

	virtual	int getThreadCount(std::string &result) {
		return 1;
	}

	bool isMediaSupported(const ScraperMediaSource& md);

protected:
	virtual void generateRequests(const ScraperSearchParams& params,
		std::queue<std::unique_ptr<ScraperRequest>>& requests,
		std::vector<ScraperSearchResult>& results) = 0;
};

//You can pass 0 for maxWidth or maxHeight to automatically keep the aspect ratio.
//Will overwrite the image at [path] with the new resized one.
//Returns true if successful, false otherwise.
bool resizeImage(const std::string& path, int maxWidth, int maxHeight);

#endif // ES_APP_SCRAPERS_SCRAPER_H
