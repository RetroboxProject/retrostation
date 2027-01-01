#pragma once

#include <thread>
#include "Scraper.h"
#include "ScrapePlan.h"
#include "ManualScrape.h"
#include "components/AsyncNotificationComponent.h"

// Scrapes one game at a time following the scrape plan: each scraper of the plan runs in turn and
// contributes the resources the plan takes from it; then all the media found are downloaded.
class ScraperThread
{
public:
	explicit ScraperThread(int threadId);
	void run(const ScraperSearchParams& params);
	int updateState();

	ScraperSearchParams& getSearchParams() { return mSearch; }
	ScraperSearchResult& getResult() { return mResult; }

	// True when at least one scraper identified the game
	bool wasFound() const { return mFound; }
	const std::vector<std::string>& getProviders() const { return mProviders; }

	// The scrapers that had more than one candidate: nothing was taken from them (see ManualScrape::ask)
	const std::vector<std::string>& getDoubts() const { return mDoubts; }

	int getError() { return mErrorStatus; }
	std::string getErrorString() { return mStatusString; }

	int mThreadId;

private:
	void startNextSearch();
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

	std::vector<std::string> mProviders; // scrapers of the plan that know the system of the game
	std::vector<std::string> mDoubts;
	size_t mNextProvider;
	bool mFound;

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
	// While games are scraped or hashed, what works on a single one has to wait: says so and returns true
	static bool blocks(Window* window);
	
	// While a game is open the scraper stays out of its way: one game at a time with a rest between two, or nothing at all
	// (setting "ScrapePauseInGame")
	static void setGameRunning(bool running);

	static std::string formatGameName(FileData* game);

private:
	ThreadedScraper(Window* window, const std::queue<ScraperSearchParams>& searches, int threadCount);
	~ThreadedScraper();

	void Process();
	void ProcessNextGame(ScraperThread* thread);

	Window* mWindow;
	AsyncNotificationComponent* mWndNotification;
	
	std::string		mCurrentGame;

	std::vector<std::string> mErrors;
	ManualScrape::Questions mQuestions;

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

	static bool mGameRunning;
	static bool mPaused;
	static ThreadedScraper* mInstance;
};

