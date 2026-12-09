#pragma once

#include <thread>
#include "Scraper.h"
#include "ScrapeMode.h"
#include "components/AsyncNotificationComponent.h"

// Scrapes one game at a time following a scrape mode: first the metadata scraper (if the mode has one),
// then the image scraper (if it has one) and finally the download of all the media found.
class ScraperThread
{
public:
	ScraperThread(int threadId, const ScrapeMode* mode);
	void run(const ScraperSearchParams& params);
	int updateState();

	ScraperSearchParams& getSearchParams() { return mSearch; }
	ScraperSearchResult& getResult() { return mResult; }

	int getError() { return mErrorStatus; }
	std::string getErrorString() { return mStatusString; }

	int mThreadId;

private:
	enum class Stage { Metadata, Images };

	void startImageSearch();
	void startDownload();

	void acceptResult(ScraperSearchResult& result)
	{
		mResult = result;
		mStatus = ASYNC_DONE;
		mErrorStatus = 0;
	}

	void processError(int status, const std::string statusString)
	{
		mStatus = ASYNC_ERROR;
		mErrorStatus = status;
		mStatusString = statusString;
	}

	
	const ScrapeMode* mMode;
	Stage mStage;

	int mStatus;
	int mErrorStatus;
	std::string mStatusString;

	ScraperSearchResult mResult;
	ScraperSearchParams mSearch;
	std::unique_ptr<ScraperSearchHandle> mSearchHandle;
	std::unique_ptr<MDResolveHandle> mMDResolveHandle;
};


class ThreadedScraper
{
public:
	static void start(Window* window, const std::queue<ScraperSearchParams>& searches);
	static void stop();
	static bool isRunning() { return mInstance != nullptr; }
	
	static void pause() { mPaused = true; }
	static void resume() { mPaused = false; }

	static std::string formatGameName(FileData* game);

private:
	ThreadedScraper(Window* window, const std::queue<ScraperSearchParams>& searches, const ScrapeMode* mode, int threadCount);
	~ThreadedScraper();

	void Process();
	void ProcessNextGame(ScraperThread* thread);

	Window* mWindow;
	AsyncNotificationComponent* mWndNotification;
	
	const ScrapeMode* mMode;
	std::string		mCurrentGame;

	std::vector<std::string> mErrors;

	void run();

	std::thread* mHandle;
	std::queue<ScraperSearchParams> mSearchQueue;

	std::vector<ScraperThread*> mScraperThreads;
	
	void acceptResult(ScraperThread& thread);
	void processError(int status, const std::string statusString);
	void updateUI();

	int mTotal;
	int mThreadCount;
	int mExitCode;

	static bool mPaused;
	static ThreadedScraper* mInstance;
};

