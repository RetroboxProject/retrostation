#include "LibraryLoader.h"

#include "CollectionSystemManager.h"
#include "GameSession.h"
#include "LocaleES.h"
#include "Log.h"
#include "Settings.h"
#include "SystemData.h"
#include "SystemLoader.h"
#include "Window.h"
#include "components/AsyncNotificationComponent.h"
#include "views/ViewController.h"

#include <SDL_timer.h>

#include <algorithm>
#include <memory>
#include <thread>

namespace
{
	const Uint32 RETRY_MS = 1000; // how often it looks at whether the games can be read

	std::unique_ptr<SystemLoader> sLoader;
	AsyncNotificationComponent* sNotification = nullptr;
	Uint32 sNextTry = 0;
	bool sFailed = false; // there is no list of systems that can be used: the library tells it when it is asked for

	void closeNotification()
	{
		if (sNotification != nullptr)
			sNotification->close();

		sNotification = nullptr;
	}

	void begin(Window* window)
	{
		if (!SDL_TICKS_PASSED(SDL_GetTicks(), sNextTry))
			return;

		sNextTry = SDL_GetTicks() + RETRY_MS;

		const int cores = (int)std::thread::hardware_concurrency();
		if (sFailed || cores < 2 || !Settings::ThreadedLoading() || GameSession::isProcessSession() || !ViewController::libraryReadable())
			return;

		sLoader.reset(new SystemLoader());
		if (!sLoader->open())
		{
			sLoader.reset();
			sFailed = true;
			return;
		}

		LOG(LogInfo) << "LibraryLoader: reading the games in the background";
		sLoader->start(-(cores / 2)); // (the other half is for the interface)

		sNotification = window->createAsyncNotificationComponent();
		sNotification->updateTitle(_("LOADING GAMELISTS"));
	}
}

void LibraryLoader::update(Window* window)
{
	if (!ViewController::libraryDeferred())
		return;

	if (sLoader == nullptr)
	{
		begin(window);
		return;
	}

	if (!sLoader->finished())
	{
		sNotification->updateText(sLoader->current());
		sNotification->updatePercent((int)(sLoader->progress() * 100.0f));
		return;
	}

	closeNotification();

	// (what runs is not in the lists: they come when it ends)
	if (GameSession::isProcessSession())
		return;

	SystemData::setSystems(sLoader->take(), window);
	sLoader.reset();
	ViewController::get()->libraryLoaded();
	LOG(LogInfo) << "LibraryLoader: the games are ready";
}

void LibraryLoader::cancel(Window* window)
{
	sFailed = false;
	sNextTry = 0;
	if (sLoader == nullptr)
		return;

	closeNotification();
	sLoader.reset();
	CollectionSystemManager::init(window); // (the collections were read with the systems)
}
