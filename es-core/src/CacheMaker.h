#pragma once
#ifndef ES_CORE_CACHE_MAKER_H
#define ES_CORE_CACHE_MAKER_H

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

// Files of the cache folder that are made when they are first asked for, one by one, in a thread of their own
// (the thumbnails of the screenshots, the icons of the apps of the phone, ...).
//
// What asks for one gets an answer at once, without waiting for it:
//
//   Ready    the file is there: it can be used
//   Pending  it is being made (it is asked again later: see finished())
//   Failed   it could not be made: use something else
//
// A file that was asked for goes in front of the ones that were asked before (what is on the screen is what
// is needed first). The folder of the file is created when it is not there.
//
// The thread starts with the first request and ends with the object. The function that makes a file runs in
// that thread: it takes what it needs by value, and it must not touch anything of the user interface.
class CacheMaker
{
public:
	enum class State { Ready, Pending, Failed };

	// Makes the file at destination. Returns false when it could not.
	typedef std::function<bool(const std::string& destination)> Make;

	CacheMaker();
	~CacheMaker();

	CacheMaker(const CacheMaker&) = delete;
	CacheMaker& operator=(const CacheMaker&) = delete;

	State request(const std::string& destination, const Make& make);

	// How many files were finished (made or failed) until now: when it is not what it was, something that was
	// pending can be asked again.
	unsigned int finished() const { return mFinished.load(); }

private:
	void workerLoop();

	struct Job
	{
		std::string destination;
		Make make;
	};

	std::thread mWorker;
	mutable std::mutex mLock;
	std::condition_variable mWake;
	std::vector<Job> mJobs; // the one that was asked last is at the end, and goes first
	std::set<std::string> mQueued, mDone, mFailed;
	std::atomic<unsigned int> mFinished;
	bool mStop;
};

#endif // ES_CORE_CACHE_MAKER_H
