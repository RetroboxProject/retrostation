#include "ThreadedScraper.h"
#include "ThreadedHasher.h"
#include "Window.h"
#include "FileData.h"
#include "components/AsyncNotificationComponent.h"
#include "LocaleES.h"
#include "guis/GuiMsgBox.h"
#include "Gamelist.h"
#include "Log.h"
#include "Settings.h"
#include "views/HomeView.h"
#include "views/AppsView.h"

#ifdef __linux__
#include <sched.h>
#endif

#define GUIICON _U("\uF03E ")

ThreadedScraper* ThreadedScraper::mInstance = nullptr;
bool ThreadedScraper::mGameRunning = false;
bool ThreadedScraper::mPaused = false;

void ThreadedScraper::setGameRunning(bool running)
{
	mGameRunning = running;
	mPaused = running && Settings::getInstance()->getBool("ScrapePauseInGame");
}

ThreadedScraper::ThreadedScraper(Window* window, const std::queue<ScraperSearchParams>& searches, int threadCount)
	: mSearchQueue(searches), mWindow(window), mQuestions(std::make_shared<std::vector<ManualScrape::Question>>())
{
	mExitCode = ASYNC_IN_PROGRESS;
	mTotal = (int) mSearchQueue.size();
	mThreadCount = threadCount;
}

void ThreadedScraper::Process()
{
	mWndNotification = mWindow->createAsyncNotificationComponent();
	mWndNotification->updateTitle(GUIICON + _("SCRAPING"));
	mWndNotification->setTask();

	for (int i = 0; i < mThreadCount; i++)
	{
		if (mSearchQueue.size() == 0)
			break;

		ScraperThread* thread = new ScraperThread(i);
		mScraperThreads.push_back(thread);
		ProcessNextGame(thread);
	}

	mHandle = new std::thread(&ThreadedScraper::run, this);
}

void ThreadedScraper::ProcessNextGame(ScraperThread* thread)
{
	auto item = mSearchQueue.front();
	mSearchQueue.pop();
	mCurrentGame = item.getGameName();

	LOG(LogInfo) << "[Thread " << thread->mThreadId << "] ProcessNextGame : " << mCurrentGame;

	thread->run(item);

	updateUI();
}

ThreadedScraper::~ThreadedScraper()
{
	mWndNotification->close();
	mWndNotification = nullptr;

	for (auto scraperThread : mScraperThreads)
		delete scraperThread;

	mScraperThreads.clear();

	ThreadedScraper::mInstance = nullptr;
}

std::string ThreadedScraper::formatGameName(FileData* game)
{
	return "["+game->getSystemName()+"] " + game->getName();
}

ScraperThread::ScraperThread(int threadId)
{
	mThreadId = threadId;
	mNextProvider = 0;
	mFound = false;
	mErrorStatus = 0;
	mStatus = ASYNC_IN_PROGRESS;
}

void ScraperThread::run(const ScraperSearchParams& params)
{
	mResult = ScraperSearchResult();
	mErrorStatus = 0;
	mStatusString = "";
	mStatus = ASYNC_IN_PROGRESS;
	mSearch = params;
	mMDResolveHandle.reset();
	mSearchHandle.reset();

	mFound = false;
	mNextProvider = 0;
	mDoubts.clear();
	mProviders = ScrapePlan::getProviders(params.system);

	startNextSearch();
}

// Runs the next scraper of the plan, or goes to the download when all of them have run
void ScraperThread::startNextSearch()
{
	while (mNextProvider < mProviders.size())
	{
		Scraper* scraper = Scraper::getScraper(mProviders[mNextProvider]);
		mSearch.ownedIds = ScrapePlan::getOwned(mProviders[mNextProvider]);
		mNextProvider++;

		if (scraper == nullptr || mSearch.ownedIds.empty())
			continue;

		mSearchHandle = scraper->search(mSearch);
		return;
	}

	startDownload();
}

void ScraperThread::startDownload()
{
	if (mResult.hasMedia())
		mMDResolveHandle = mResult.resolveMetaDataAssets(mSearch);
	else
	{
		mStatus = ASYNC_DONE;
		mErrorStatus = 0;
	}
}

int ScraperThread::updateState()
{
	if (mSearchHandle && mSearchHandle->status() != ASYNC_IN_PROGRESS)
	{
		auto status = mSearchHandle->status();
		auto results = mSearchHandle->getResults();
		auto statusString = mSearchHandle->getStatusString();
		auto httpCode = mSearchHandle->getErrorCode();

		LOG(LogInfo) << "[Thread " << mThreadId << "] ThreadedScraper::SearchResponse : " << httpCode << " " << statusString;

		mSearchHandle.reset();

		if (status == ASYNC_ERROR)
			processError(httpCode, statusString);
		else if (status == ASYNC_DONE)
		{
			// What this scraper is in charge of is added to what the previous ones found
			if (!results.empty() && (results.size() > 1 || results[0].conflict) && Settings::getInstance()->getBool("ScrapeAskOnConflict"))
			{
				// Left for the person, who is asked when the scrape ends
				mDoubts.push_back(mProviders[--mNextProvider]);
				mProviders.erase(mProviders.begin() + mNextProvider);
			}
			else if (!results.empty())
			{
				ScraperSearchResult found = results[0];
				found.restrictTo(mSearch.ownedIds);

				mResult.merge(found);
				mFound = true;
			}

			startNextSearch();
		}
	}

	if (mMDResolveHandle && mMDResolveHandle->status() != ASYNC_IN_PROGRESS)
	{
		auto status = mMDResolveHandle->status();
		auto result = mMDResolveHandle->getResult();
		auto statusString = mMDResolveHandle->getStatusString();
		auto httpCode = mMDResolveHandle->getErrorCode();

		LOG(LogInfo) << "[Thread " << mThreadId << "] ResolveResponse : " << statusString;

		mMDResolveHandle.reset();

		if (status == ASYNC_DONE)
			acceptResult(result);
		else if (status == ASYNC_ERROR)
			processError(httpCode, statusString);
	}

	return mStatus;
}

void ThreadedScraper::processError(int status, const std::string statusString)
{
	if (status == HttpReq::REQ_430_TOOMANYSCRAPS || status == HttpReq::REQ_430_TOOMANYFAILURES || 
		status == HttpReq::REQ_426_BLACKLISTED || status == HttpReq::REQ_FILESTREAM_ERROR || status == HttpReq::REQ_426_SERVERMAINTENANCE ||
		status == HttpReq::REQ_403_BADLOGIN || status == HttpReq::REQ_401_FORBIDDEN)
	{
		mExitCode = ASYNC_ERROR;
		mWndNotification->report(GUIICON + _("SCRAPE FAILED") + " : " + statusString, false);
		Window* w = mWindow;
		mWindow->postToUiThread([statusString, w]() { w->pushGui(new GuiMsgBox(w, _("SCRAPE FAILED") + " : " + statusString)); });
	}
	else
		mErrors.push_back(statusString);
}

void ThreadedScraper::run()
{
#if defined(__linux__) && !defined(__ANDROID__)
	// Background work: it only takes the processor when nothing else wants it, a game above all (this thread only).
	// Not on Android, which keeps such a thread on a slow core even with nothing else to do
	const sched_param idle = {};
	sched_setscheduler(0, SCHED_IDLE, &idle);
#endif
	const std::chrono::milliseconds rest(Settings::getInstance()->getInt("ScrapeInGameRest"));

	while (mExitCode == ASYNC_IN_PROGRESS)
	{
		if (mPaused)
		{
			while (mExitCode == ASYNC_IN_PROGRESS && mPaused)
			{
				std::this_thread::yield();
				std::this_thread::sleep_for(std::chrono::milliseconds(500));
			}
		}
		
		for (auto iter = mScraperThreads.cbegin(); iter != mScraperThreads.cend(); ++iter)
		{
			// (one at a time while a game is open: the others wait)
			if (mExitCode != ASYNC_IN_PROGRESS || (mGameRunning && iter != mScraperThreads.cbegin()))
				break;

			auto mScraperThread = *iter;

			int state = mScraperThread->updateState();
			switch (state)
			{
			case ASYNC_DONE:
				acceptResult(*mScraperThread);
				break;

			case ASYNC_ERROR:
				processError(mScraperThread->getError(), mScraperThread->getErrorString());
				break;

			default:
				break;
			}

			if (mExitCode == ASYNC_IN_PROGRESS && state != ASYNC_IN_PROGRESS)
			{
				if (!mSearchQueue.empty())
				{
					if (mGameRunning)
						std::this_thread::sleep_for(rest); // (what was written gets to the disk little by little)
					ProcessNextGame(mScraperThread);
				}
				else
				{					
					mScraperThreads.erase(iter);
					if (mScraperThreads.size() == 0)
					{
						mExitCode = ASYNC_DONE;
						LOG(LogDebug) << "ThreadedScraper::finished";
					}
					break;
				}
			}
		}

		// The requests are only polled: no need to do it without rest
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	
	if (mExitCode == ASYNC_DONE)
	{
		mWndNotification->report(GUIICON + _("SCRAPING FINISHED") + std::string(". ") + _("UPDATE GAMELISTS TO APPLY CHANGES."));

		// (no questions if the person stopped it: there are threads left then)
		if (mScraperThreads.empty() && !mQuestions->empty())
		{
			Window* window = mWindow;
			ManualScrape::Questions questions = mQuestions;
			window->postToUiThread([window, questions] { ManualScrape::ask(window, questions); });
		}
	}

	delete this;
	ThreadedScraper::mInstance = nullptr;
}

void ThreadedScraper::updateUI()
{
	int remaining = mTotal + 1 - mSearchQueue.size() - mScraperThreads.size();
	if (remaining < 0)
		remaining = 0;

	std::string idx = std::to_string(remaining) + "/" + std::to_string(mTotal);	
	int percentDone = remaining * 100 / (mTotal + 1);

	mWndNotification->updateTitle(GUIICON + _("SCRAPING") + " " + idx);
	mWndNotification->updateText(mCurrentGame);
	mWndNotification->updatePercent(percentDone);
}

void ThreadedScraper::acceptResult(ScraperThread& thread)
{
	LOG(LogDebug) << "ThreadedScraper::acceptResult >>";

	ScraperSearchResult& result = thread.getResult();
	ScraperSearchParams& search = thread.getSearchParams();
	auto game = search.game;
	const std::vector<std::string> providers = thread.getProviders();

	if (!thread.getDoubts().empty())
		mQuestions->push_back({ search, thread.getDoubts() });

	// Saved at once, also when nothing was found: the date keeps the game from being searched again,
	// and the app may be killed before the gamelists are written (Android)
	const bool found = thread.wasFound();
	mWindow->postToUiThread([game, result, providers, found]()
	{
		if (found)
		{
			LOG(LogDebug) << "ThreadedScraper::importScrappedMetadata";
			result.importInto(game);
		}

		for (const auto& provider : providers)
			game->getMetadata().setScrapeDate(provider);

		LOG(LogDebug) << "ThreadedScraper::saveToGamelistRecovery";
		saveToGamelistRecovery(game);

		// (Home and the apps draw the pictures of the games)
		if (found)
		{
			HomeView::invalidate(false);
			AppsView::invalidate();
		}
	});

	LOG(LogDebug) << "ThreadedScraper::acceptResult <<";
}

bool ThreadedScraper::blocks(Window* window)
{
	if (!isRunning() && !ThreadedHasher::isRunning())
		return false;

	window->pushGui(new GuiMsgBox(window, _("THIS FUNCTION IS DISABLED WHILE THE SCRAPER IS RUNNING")));
	return true;
}

void ThreadedScraper::start(Window* window, const std::queue<ScraperSearchParams>& searches)
{
	if (ThreadedScraper::mInstance != nullptr)
		return;

	if (ScrapePlan::isEmpty())
	{
		window->pushGui(new GuiMsgBox(window, _("Nothing to scrape: choose a source for at least one resource")));
		return;
	}

	// The scrapers read their options from the settings
	ScrapePlan::applyLegacySettings();

	std::string error;
	int threadCount = ScrapePlan::getThreadCount(error);
	if (threadCount < 0)
	{
		window->pushGui(new GuiMsgBox(window, _("AN ERROR OCCURRED") + std::string(" :\r\n") + error));
		return;
	}

	if (threadCount == 0)
		threadCount = 1;

	ThreadedScraper::mInstance = new ThreadedScraper(window, searches, threadCount);

	try
	{
		ThreadedScraper::mInstance->Process();
	}
	catch (const std::exception& e)
	{
		window->pushGui(new GuiMsgBox(window, _("AN ERROR OCCURRED") + std::string(" :\r\n") + e.what()));
		delete ThreadedScraper::mInstance;
		ThreadedScraper::mInstance = nullptr;
	}
}

void ThreadedScraper::stop()
{
	auto thread = ThreadedScraper::mInstance;
	if (thread == nullptr)
		return;

	try
	{
		thread->mExitCode = ASYNC_DONE;
	}
	catch (...) {}
}

