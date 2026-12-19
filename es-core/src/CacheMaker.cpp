#include "CacheMaker.h"

#include "utils/FileSystemUtil.h"

#include <algorithm>

CacheMaker::CacheMaker() : mFinished(0), mStop(false)
{
}

CacheMaker::~CacheMaker()
{
	{
		std::unique_lock<std::mutex> lock(mLock);
		mStop = true;
		mJobs.clear();
	}

	mWake.notify_all();
	if (mWorker.joinable())
		mWorker.join();
}

CacheMaker::State CacheMaker::request(const std::string& destination, const Make& make)
{
	std::unique_lock<std::mutex> lock(mLock);

	if (mFailed.count(destination) != 0)
		return State::Failed;

	if (mDone.count(destination) != 0)
		return State::Ready;

	if (mQueued.count(destination) != 0)
	{
		// asked already (maybe when it was on the screen before): it goes first again
		auto found = std::find_if(mJobs.begin(), mJobs.end(), [&destination](const Job& job) { return job.destination == destination; });
		if (found != mJobs.end())
			std::rotate(found, found + 1, mJobs.end());

		return State::Pending;
	}

	if (Utils::FileSystem::exists(destination))
	{
		mDone.insert(destination);
		return State::Ready;
	}

	mQueued.insert(destination);
	Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(destination));

	Job job;
	job.destination = destination;
	job.make = make;
	mJobs.push_back(job);

	if (!mWorker.joinable())
		mWorker = std::thread(&CacheMaker::workerLoop, this);

	mWake.notify_one();
	return State::Pending;
}

void CacheMaker::workerLoop()
{
	for (;;)
	{
		Job job;
		{
			std::unique_lock<std::mutex> lock(mLock);
			mWake.wait(lock, [this] { return mStop || !mJobs.empty(); });
			if (mStop)
				return;

			job = mJobs.back();
			mJobs.pop_back();
		}

		const bool made = job.make(job.destination);

		// (whoever asked for it before it existed was told, and the answer is remembered: it is forgotten now)
		if (made)
			Utils::FileSystem::forgetFile(job.destination);

		{
			std::unique_lock<std::mutex> lock(mLock);
			mDone.insert(job.destination);
			if (!made)
				mFailed.insert(job.destination);
		}

		// (after the answer is there: who sees the number changed finds the file Ready)
		mFinished++;
	}
}
