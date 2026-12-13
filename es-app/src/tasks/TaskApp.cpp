#include "tasks/TaskApp.h"

#include "InputConfig.h"
#include "InputManager.h"
#include "Log.h"
#include "Settings.h"
#include "ThemeData.h"
#include "Window.h"
#include "guis/GuiTask.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/FileSystemUtil.h"

#include <SDL.h>
#include <algorithm>
#include <csignal>
#include <map>
#include <cstring>

namespace
{
	const int EXIT_UNAVAILABLE = 12;

	volatile sig_atomic_t sQuitRequested = 0;

	void onQuitSignal(int)
	{
		sQuitRequested = 1;
	}

	// The arguments that follow --task: flags, then -- and the command
	bool parseOptions(int argc, char* argv[], GuiTask::Options& options)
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

	// The screen is drawn like the frontend's menus: with the menu style of the selected theme
	// (nothing else of the theme is used). Leaked: the menu theme points at it for the whole run.
	void loadTheme()
	{
		std::string path = ThemeData::getThemeFromCurrentSet("task");
		if (path.empty())
			return;

		if (!Utils::FileSystem::exists(path))
			path = Utils::FileSystem::getParent(Utils::FileSystem::getParent(path)) + "/theme.xml";

		if (!Utils::FileSystem::exists(path))
			return;

		std::map<std::string, std::string> variables;
		variables["screen.width"] = std::to_string(Renderer::getScreenWidth());
		variables["screen.height"] = std::to_string(Renderer::getScreenHeight());
		variables["screen.ratio"] = Renderer::getAspectRatio();
		variables["screen.vertical"] = Renderer::isVerticalScreen() ? "true" : "false";
		variables["global.help"] = "false";
		variables["global.clock"] = "false";
		variables["global.cheevos"] = "false";
		variables["global.netplay"] = "false";
		variables["system.name"] = "task";
		variables["system.theme"] = "task";
		variables["system.fullName"] = "";
		variables["system.collection"] = "false";
		variables["system.cheevos"] = "false";
		variables["system.netplay"] = "false";
		variables["system.savestates"] = "false";
		variables["system.showSystemName"] = "false";
		variables["system.sortedBy"] = "";

		ThemeData* theme = new ThemeData();
		try
		{
			theme->loadFile("task", variables, path);
		}
		catch (std::exception& e)
		{
			LOG(LogError) << "Task: theme " << path << ": " << e.what();
			delete theme;
			return;
		}

		Font::OnThemeChanged();
		ThemeData::setDefaultTheme(theme);
	}
}

int runTask(int argc, char* argv[])
{
	GuiTask::Options options;
	if (!parseOptions(argc, argv, options))
	{
		LOG(LogError) << "Task: missing or wrong arguments (--label, --log and a command after -- are needed)";
		return EXIT_UNAVAILABLE;
	}

	// for the window rules of the compositor: it is not the frontend's window
	setenv("SDL_VIDEO_WAYLAND_WMCLASS", "retrobox-task", 1);
	setenv("SDL_VIDEO_X11_WMCLASS", "retrobox-task", 1);

	auto settings = Settings::getInstance();
	settings->setBool("ShowHelpPrompts", true);
	settings->setBool("DrawClock", false);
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

	loadTheme();

	// what the installer asks for (a password) is typed
	SDL_StartTextInput();

	int status = GuiTask::EXIT_FAILED;
	bool done = false;
	GuiTask* task = nullptr;

	options.onClose = [&status, &done, &task](int result)
	{
		status = result;
		done = true;
		task = nullptr;
	};

	task = new GuiTask(&window, options);
	window.pushGui(task);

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
		if (sQuitRequested && task != nullptr)
		{
			status = task->quitStatus();
			break;
		}

		const int now = SDL_GetTicks();
		const int deltaTime = std::max(0, now - lastTime);
		lastTime = now;

		window.update(deltaTime);
		window.render();
		Renderer::swapBuffers();
	}

	// the command is stopped with the screen
	while (window.peekGui() != nullptr)
		delete window.peekGui();

	window.deinit();
	return status;
}
