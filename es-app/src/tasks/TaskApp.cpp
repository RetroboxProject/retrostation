#include "tasks/TaskApp.h"

#include "InputConfig.h"
#include "InputManager.h"
#include "Log.h"
#include "Settings.h"
#include "Window.h"
#include "views/TaskView.h"
#include "renderers/Renderer.h"
#include "views/StatusBar.h"
#include "views/ViewController.h"
#include "watchers/BatteryLevelWatcher.h"
#include "watchers/NetworkStateWatcher.h"
#include "watchers/WatchersManager.h"

#include <SDL.h>
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <memory>
#include <cstring>

namespace
{
	const int EXIT_UNAVAILABLE = 12;

	// How long another window has to have the focus to be the game's (Wine opens and closes some before it)
	const int GAME_FOCUS_MS = 1000;

	// A game that never shows does not leave the screen there forever
	const int HOLD_MOST_MS = 120000;

	volatile sig_atomic_t sQuitRequested = 0;

	void onQuitSignal(int)
	{
		sQuitRequested = 1;
	}

	// The arguments that follow --task: flags, then -- and the command
	bool parseOptions(int argc, char* argv[], TaskView::Options& options, bool& hold)
	{
		int i = 1;
		while (i < argc && strcmp(argv[i], "--task") != 0)
			i++;

		for (i++; i < argc; i++)
		{
			const std::string argument = argv[i];
			auto value = [&](std::string& target) -> bool
			{
				if (i + 1 >= argc)
					return false;

				target = argv[++i];
				return true;
			};

			if (argument == "--label")
			{
				if (!value(options.label))
					return false;
			}
			else if (argument == "--log")
			{
				if (!value(options.log))
					return false;
			}
			else if (argument == "--check")
			{
				if (!value(options.check))
					return false;
			}
			else if (argument == "--download")
				options.download = true;
			else if (argument == "--hold")
				hold = true;
			else if (argument == "--reinstall")
				options.reinstall = true;
			else if (argument == "--update")
				options.update = true;
			else if (argument == "--background" || argument == "--pad" || argument == "--lang")
			{
				// the overlay's task screen took these: its picture and controllers are the frontend's now
				std::string ignored;
				if (!value(ignored))
					return false;
			}
			else if (argument == "--")
			{
				for (i++; i < argc; i++)
					options.command.push_back(argv[i]);

				break;
			}
			else
			{
				LOG(LogError) << "Task: unknown argument " << argument;
				return false;
			}
		}

		const int kinds = (options.download ? 1 : 0) + (options.reinstall ? 1 : 0) + (options.update ? 1 : 0);
		return !options.label.empty() && !options.log.empty() && !options.command.empty() && kinds <= 1;
	}
}

int runTask(int argc, char* argv[])
{
	TaskView::Options options;
	bool hold = false;
	if (!parseOptions(argc, argv, options, hold))
	{
		LOG(LogError) << "Task: missing or wrong arguments (--label, --log and a command after -- are needed)";
		return EXIT_UNAVAILABLE;
	}

	// for the window rules of the compositor: it is not the frontend's window
	setenv("SDL_VIDEO_WAYLAND_WMCLASS", "retrobox-task", 1);
	setenv("SDL_VIDEO_X11_WMCLASS", "retrobox-task", 1);

	auto settings = Settings::getInstance();
	settings->setBool("ShowHelpPrompts", true);
	settings->setInt("ScreenSaverTime", 0);

	// the screen is on top of a game that may be running: the pads are for it as soon as it shows
	settings->setBool("BackgroundJoystickInput", true);

	Window window;
	if (!window.init(true, false))
	{
		LOG(LogError) << "Task: the window failed to initialize";
		return EXIT_UNAVAILABLE;
	}

	// a/b must be settled before the input configs load
	InputConfig::AssignActionButtons();
	InputManager::getInstance()->init();

	// the look of the menus of the selected theme (nothing else of it is used)
	ViewController::loadMenuTheme();

	int status = TaskView::EXIT_FAILED;
	bool done = false;

	options.onClose = [&status, &done](int result)
	{
		status = result;
		done = true;
	};

	// since when it waits for the game to show, and when it had the focus for the last time
	bool holding = false;
	int holdStart = 0;
	int lastFocus = 0;

	if (hold)
		options.onHold = [&holding, &holdStart, &lastFocus]
		{
			holding = true;
			holdStart = lastFocus = SDL_GetTicks();
			puts("ready");
			fflush(stdout);
		};

	TaskView* task = new TaskView(&window, options);
	window.pushGui(task);

	// the indicators of the main screens, and what they show
	WatchersManager::RegisterComponent(new BatteryLevelWatcher());
	WatchersManager::RegisterComponent(new NetworkStateWatcher());
	std::unique_ptr<StatusBar> statusBar(new StatusBar(&window));
	window.setStatusHidden(true);

	signal(SIGTERM, onQuitSignal);
	signal(SIGINT, onQuitSignal);

	int lastTime = SDL_GetTicks();
	while (!done)
	{
		SDL_Event event;
		if (SDL_WaitEventTimeout(&event, 16))
		{
			do
			{
				if (event.type == SDL_QUIT)
					sQuitRequested = 1;
				else
					InputManager::getInstance()->parseEvent(event, &window);
			}
			while (SDL_PollEvent(&event));
		}

		// closed from outside: whatever was going on is not launched
		if (sQuitRequested && !done)
		{
			status = task->quitStatus();
			break;
		}

		const int now = SDL_GetTicks();
		const int deltaTime = std::max(0, now - lastTime);
		lastTime = now;

		if (holding)
		{
			if (SDL_GetKeyboardFocus() != nullptr)
				lastFocus = now;

			if (now - lastFocus >= GAME_FOCUS_MS || now - holdStart >= HOLD_MOST_MS)
			{
				status = task->quitStatus();
				break;
			}
		}

		window.update(deltaTime);
		statusBar->update(deltaTime);
		window.render();
		statusBar->render(Transform4x4f::Identity());
		Renderer::swapBuffers();
	}

	// the command is stopped with the screen
	while (window.peekGui() != nullptr)
		delete window.peekGui();

	statusBar.reset();
	window.deinit();
	WatchersManager::stop();
	return status;
}
