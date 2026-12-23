#pragma once
#ifndef ES_APP_SYSTEM_LOADER_H
#define ES_APP_SYSTEM_LOADER_H

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <pugixml.hpp>

#include "utils/ThreadPool.h"

class SystemData;

// Reads the systems of es_systems.cfg with their games. SystemData::loadConfig waits for it with the picture of loading in
// front; LibraryLoader lets it work behind Home. SystemData does not change until the systems are taken, on the UI thread.
class SystemLoader
{
public:
	SystemLoader() = default;
	~SystemLoader(); // the systems nobody took go away (it waits for the ones that are being read)

	SystemLoader(const SystemLoader&) = delete;
	SystemLoader& operator=(const SystemLoader&) = delete;

	// Reads the list of systems. False when there is none that can be used (the log says why)
	bool open();

	// Reads the systems in threads (as ThreadPool takes them: by core or, negative, in all), or here, one after another
	void start(int threads);
	void run(const std::function<void()>& onProgress);

	void wait(const std::function<void()>& onProgress);
	bool finished() const { return mPool != nullptr && mPool->isIdle(); }

	// The last system that began to be read, and how much is done (0 to 1)
	std::string current() const;
	float progress() const;

	std::vector<SystemData*> take();

private:
	void load(int index);

	std::vector<char> mText; // (the document points to it)
	pugi::xml_document mDocument;

	struct Entry
	{
		pugi::xml_node node;
		std::string name;
		SystemData* system = nullptr;
	};

	std::vector<Entry> mEntries;
	std::atomic<int> mCurrent{ 0 };
	std::atomic<int> mDone{ 0 };
	std::unique_ptr<Utils::ThreadPool> mPool; // (the last one: its threads end before the rest goes away)
};

#endif // ES_APP_SYSTEM_LOADER_H
