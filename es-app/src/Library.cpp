#include "Library.h"

#include "CollectionSystemManager.h"
#include "GameSession.h"
#include "LocaleES.h"
#include "Log.h"
#include "RomsFolder.h"
#include "SystemData.h"
#include "SystemLoader.h"
#include "Window.h"
#include "components/AsyncNotificationComponent.h"
#ifdef __ANDROID__
#include "platform/android/AndroidBridge.h"
#endif
#include "romm/RommSaves.h"
#include "romm/RommSync.h"
#include "views/ViewController.h"

#include <SDL_timer.h>

#include <algorithm>
#include <memory>
#include <thread>

namespace
{
	const Uint32 RETRY_MS = 1000; // how often it looks at whether the games can be read

	bool sPending = false;
	bool sFailed = false; // there is no list of systems that can be used

	std::unique_ptr<SystemLoader> sLoader;
	AsyncNotificationComponent* sNotification = nullptr;
	Uint32 sNextTry = 0;

	void closeNotification()
	{
		if (sNotification != nullptr)
			sNotification->close();

		sNotification = nullptr;
	}

	// (Android: the card is not ready until the system has finished with it, what is read before would be a part of the games)
	bool readable()
	{
#ifdef __ANDROID__
		const std::string roms = RomsFolder::current();
		return roms.empty() || AndroidBridge::mediaReady(roms);
#else
		return true;
#endif
	}

	void begin(Window* window)
	{
		if (!SDL_TICKS_PASSED(SDL_GetTicks(), sNextTry))
			return;

		sNextTry = SDL_GetTicks() + RETRY_MS;

		if (sFailed || !Library::canDefer() || GameSession::isProcessSession() || !readable())
			return;

		sLoader.reset(new SystemLoader());
		if (!sLoader->open())
		{
			sLoader.reset();
			sFailed = true;
			return;
		}

		LOG(LogInfo) << "Library: reading the games in the background";
		sLoader->start(-(int)(std::thread::hardware_concurrency() / 2)); // (the other half is for the interface)

		sNotification = window->createAsyncNotificationComponent();
		sNotification->updateTitle(_("LOADING GAMELISTS"));
	}
}

bool Library::pending()
{
	return sPending;
}

bool Library::available()
{
	return !sPending && SystemData::getFirstVisibleSystem() != nullptr;
}

bool Library::ready(Window* window)
{
	if (available())
		return true;

	window->displayNotificationMessage(sPending ? _("THE GAMES ARE STILL BEING LOADED") : _("THERE ARE NO GAMES"));
	return false;
}

void Library::whenReady(Window* window, const std::function<void()>& then)
{
	if (!sPending)
		then();
	else if (!readable())
		window->displayNotificationMessage(_("THE MEDIA SCANNER OF ANDROID HAS NOT FINISHED WITH THE CARD"));
	else if (GameSession::isProcessSession()) // (what runs is not in the way of the lists that are made again)
		window->displayNotificationMessage(_("WAIT FOR WHAT IS RUNNING TO END"));
	else
	{
		// not from inside the touch or the button that asked: the views are made again
		window->postToUiThread([window, then]
		{
			if (sPending)
			{
				sPending = false;
				ViewController::reloadAllGames(window, false); // (it shows the picture with the bar while it reads)
			}

			then();
		});
	}
}

void Library::defer()
{
	sPending = true;
}

void Library::read(Window* window, bool showProgress)
{
	sPending = false;

	// (Android) The files of the consoles and of the emulators are read again, and es_systems.cfg is made again from
	// them when they changed: it is what makes an edit, an addition or a deletion of config/systems.xml and
	// config/emulators.xml apply the next time the lists of games are read, as an edit of es_systems.cfg applies on
	// the desktop. The ones that are not there are written from the ones of stock first, without saying anything
	RomsFolder::refreshConfig();

	CollectionSystemManager::init(window);
	sFailed = !SystemData::loadConfig(showProgress ? window : nullptr);
}

std::string Library::problem()
{
	return sFailed ? _("The list of systems is not there, or it cannot be read") : _("No system has games: check the folders of the list of systems");
}

bool Library::canDefer()
{
	return std::thread::hardware_concurrency() > 1;
}

void Library::update(Window* window)
{
	if (!sPending)
	{
		// what works on the games by itself begins when they are there (no-op unless RomM is enabled and paired)
		static bool started = false;
		if (!started)
		{
			started = true;
			Romm::RommSync::start(window);
			Romm::RommSaves::recoverAsync(window);
		}

		return;
	}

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
	sPending = false;
	ViewController::get()->libraryLoaded();
	LOG(LogInfo) << "Library: the games are ready";
}

void Library::cancel(Window* window)
{
	sFailed = false;
	sNextTry = 0;
	if (sLoader == nullptr)
		return;

	closeNotification();
	sLoader.reset();
	CollectionSystemManager::init(window); // (the collections were read with the systems)
}
