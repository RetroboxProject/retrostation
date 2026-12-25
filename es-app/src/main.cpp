//EmulationStation, a graphical front-end for ROM browsing. Created by Alec "Aloshi" Lofquist.
//http://www.aloshi.com
#include "romm/RommSync.h"
#include "romm/RommPlaySessions.h"
#include "romm/RommMediaCache.h"
#ifdef BATOCERA
#include "controlcenter/ControlCenterApp.h"
#endif
#include "tasks/TaskApp.h"
#if defined(__linux__)
#include <unistd.h>
#endif
#include "services/HttpServerThread.h"
#include "guis/GuiAndroidSetup.h"
#include "guis/GuiControllerWait.h"
#include "guis/GuiDetectDevice.h"
#include "guis/GuiMsgBox.h"
#include "utils/FileSystemUtil.h"
#include "views/ViewController.h"
#include "views/StatusBar.h"
#include "GameSession.h"
#include "CollectionSystemManager.h"
#include "EmulationStation.h"
#include "InputManager.h"
#include "Log.h"
#include "MameNames.h"
#include "Genres.h"
#include "utils/Platform.h"
#include "PowerSaver.h"
#include "Settings.h"
#include "SystemData.h"
#include "SystemScreenSaver.h"
#include <SDL_events.h>
#include <SDL_hints.h>
#include <SDL_main.h>
#include <SDL_timer.h>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>
#include <time.h>
#include "LocaleES.h"
#include <SystemConf.h>
#include "ApiSystem.h"
#include "AudioManager.h"
#include "WindowFocus.h"
#include "NetworkThread.h"
#include "tasks/SystemUpdate.h"
#include "scrapers/ThreadedScraper.h"
#include "ThreadedHasher.h"
#ifndef ES_NO_FREEIMAGE
#include <FreeImage.h>
#endif
#include "ImageIO.h"
#include "components/VideoVlcComponent.h"
#include <csignal>
#include "InputConfig.h"
#include "RetroAchievements.h"
#include "TextToSpeech.h"
#include "Paths.h"
#include "resources/TextureData.h"
#include "Scripting.h"
#include "watchers/WatchersManager.h"
#include "HttpReq.h"
#include <thread>
#include "ZaparooSupport.h"
#include "utils/ThreadPool.h"
#include "resources/ResourceManager.h"
#include "Library.h"
#include "RomsFolder.h"
#include "resources/TextureResource.h"
#ifdef __ANDROID__
#include <malloc.h>
#include <fstream>
#include "AndroidApps.h"
#include "AndroidEmulators.h"
#include "platform/android/AndroidBridge.h"
#include <EGL/egl.h>
#include <SDL_syswm.h>
#endif

#ifdef WIN32
#include <Windows.h>
#include <direct.h>
#define PATH_MAX MAX_PATH
#endif

static std::string gPlayVideo;
static int gPlayVideoDuration = 0;
static bool enable_startup_game = true;
static bool gTask = false;
#ifdef BATOCERA
static bool gControlCenter = false;
static bool gControlCenterHidden = false;
static std::string gControlCenterXml;
static std::string gControlCenterScreen;
#endif

bool parseArgs(int argc, char* argv[])
{
#if defined(__linux__)
	// argv[0] is just "retrobox-emulationstation" when started through $PATH
	// (and a symlink is not resolved), so ask the kernel where the binary is.
	{
		char exe[4096];
		const ssize_t len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
		if (len > 0)
		{
			exe[len] = '\0';
			Paths::setExePath(exe);
		}
		else
			Paths::setExePath(argv[0]);
	}
#else
	Paths::setExePath(argv[0]);
#endif

	// We need to process --home before any call to Settings::getInstance(), because settings are loaded from homepath
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--home") == 0)
		{
			if (i == argc - 1)
				continue;

			std::string arg = argv[i + 1];
			if (arg.find("-") == 0)
				continue;

			Paths::setHomePath(argv[i + 1]);
			break;
		}
	}

	// --resources and --data go with --home: they must be known before anything looks for a file
	for (int i = 1; i < argc - 1; i++)
	{
		if (argv[i + 1][0] == '-')
			continue;

		if (strcmp(argv[i], "--resources") == 0)
			Paths::setResourcesPath(argv[i + 1]);
		else if (strcmp(argv[i], "--data") == 0)
			Paths::setDataPath(argv[i + 1]);
	}

	for(int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--videoduration") == 0)
		{
			gPlayVideoDuration = atoi(argv[i + 1]);
			i++; // skip the argument value
		}
		else if (strcmp(argv[i], "--video") == 0)
		{
			gPlayVideo = argv[i + 1];
			i++; // skip the argument value
		}
		else if (strcmp(argv[i], "--monitor") == 0)
		{
			if (i >= argc - 1)
			{
				std::cerr << "Invalid monitor supplied.";
				return false;
			}

			int monitorId = atoi(argv[i + 1]);
			i++; // skip the argument value
			Settings::getInstance()->setInt("MonitorID", monitorId);
		}
		else if(strcmp(argv[i], "--resolution") == 0)
		{
			if(i >= argc - 2)
			{
				std::cerr << "Invalid resolution supplied.";
				return false;
			}

			int width = atoi(argv[i + 1]);
			int height = atoi(argv[i + 2]);
			i += 2; // skip the argument value
			Settings::getInstance()->setInt("WindowWidth", width);
			Settings::getInstance()->setInt("WindowHeight", height);
			Settings::getInstance()->setBool("FullscreenBorderless", false);
		}else if(strcmp(argv[i], "--screensize") == 0)
		{
			if(i >= argc - 2)
			{
				std::cerr << "Invalid screensize supplied.";
				return false;
			}

			int width = atoi(argv[i + 1]);
			int height = atoi(argv[i + 2]);
			i += 2; // skip the argument value
			Settings::getInstance()->setInt("ScreenWidth", width);
			Settings::getInstance()->setInt("ScreenHeight", height);
		}else if(strcmp(argv[i], "--screenoffset") == 0)
		{
			if(i >= argc - 2)
			{
				std::cerr << "Invalid screenoffset supplied.";
				return false;
			}

			int x = atoi(argv[i + 1]);
			int y = atoi(argv[i + 2]);
			i += 2; // skip the argument value
			Settings::getInstance()->setInt("ScreenOffsetX", x);
			Settings::getInstance()->setInt("ScreenOffsetY", y);
		}else if (strcmp(argv[i], "--screenrotate") == 0)
		{
			if (i >= argc - 1)
			{
				std::cerr << "Invalid screenrotate supplied.";
				return false;
			}

			int rotate = atoi(argv[i + 1]);
			++i; // skip the argument value
			Settings::getInstance()->setInt("ScreenRotate", rotate);
		}else if(strcmp(argv[i], "--gamelist-only") == 0)
		{
			Settings::getInstance()->setBool("ParseGamelistOnly", true);
		}else if(strcmp(argv[i], "--ignore-gamelist") == 0)
		{
			Settings::getInstance()->setBool("IgnoreGamelist", true);
		}else if(strcmp(argv[i], "--show-hidden-files") == 0)
		{
			Settings::setShowHiddenFiles(true);
		}else if(strcmp(argv[i], "--draw-framerate") == 0)
		{
			Settings::getInstance()->setBool("DrawFramerate", true);
		}else if(strcmp(argv[i], "--no-exit") == 0)
		{
			Settings::getInstance()->setBool("ShowExit", false);
		}else if(strcmp(argv[i], "--exit-on-reboot-required") == 0)
		{
			Settings::getInstance()->setBool("ExitOnRebootRequired", true);
#ifdef BATOCERA
		}else if(strcmp(argv[i], "--controlcenter") == 0)
		{
			gControlCenter = true;
			enable_startup_game = false;
		}else if(strcmp(argv[i], "--controlcenter-hidden") == 0)
		{
			gControlCenterHidden = true;
		}else if(strcmp(argv[i], "--controlcenter-xml") == 0 && i < argc - 1)
		{
			gControlCenterXml = argv[++i];
		}else if(strcmp(argv[i], "--controlcenter-screen") == 0 && i < argc - 1)
		{
			gControlCenterScreen = argv[++i];
#endif
		}else if(strcmp(argv[i], "--no-startup-game") == 0)
		{
		        enable_startup_game = false;
		}else if(strcmp(argv[i], "--no-splash") == 0)
		{
			Settings::getInstance()->setBool("SplashScreen", false);
		}else if(strcmp(argv[i], "--splash-image") == 0)
		{
		        if (i >= argc - 1)
			{
				std::cerr << "Invalid splash image supplied.";
				return false;
			}
			Settings::getInstance()->setString("AlternateSplashScreen", argv[i+1]);
			++i; // skip the argument value
		}else if(strcmp(argv[i], "--debug") == 0)
		{
			Settings::getInstance()->setBool("Debug", true);
			Settings::getInstance()->setBool("HideConsole", false);
		}
		else if (strcmp(argv[i], "--fullscreen-borderless") == 0)
		{
			Settings::getInstance()->setBool("FullscreenBorderless", true);
		}
		else if (strcmp(argv[i], "--fullscreen") == 0)
		{
		Settings::getInstance()->setBool("FullscreenBorderless", false);
		}
		else if(strcmp(argv[i], "--windowed") == 0)
		{
			Settings::getInstance()->setBool("Windowed", true);
		}else if(strcmp(argv[i], "--vsync") == 0)
		{
			bool vsync = (strcmp(argv[i + 1], "on") == 0 || strcmp(argv[i + 1], "1") == 0) ? true : false;
			Settings::getInstance()->setBool("VSync", vsync);
			i++; // skip vsync value
		}else if(strcmp(argv[i], "--max-vram") == 0)
		{
			int maxVRAM = atoi(argv[i + 1]);
			Settings::getInstance()->setInt("MaxVRAM", maxVRAM);
		}
		else if (strcmp(argv[i], "--anti-aliasing") == 0)
		{
			if (i >= argc - 1)
			{
				std::cerr << "Invalid anti-aliasing supplied.";
				return false;
			}

			int antiAliasing = atoi(argv[i + 1]);
			if (antiAliasing != 0 && antiAliasing != 2 && antiAliasing != 4)
			{
				std::cerr << "Invalid anti-aliasing supplied.";
				return false;
			}

			Settings::getInstance()->setInt("AntiAliasing", antiAliasing);
			i++;
		}
		else if (strcmp(argv[i], "--force-kiosk") == 0)
		{
			Settings::getInstance()->setBool("ForceKiosk", true);
		}
		else if (strcmp(argv[i], "--task") == 0)
		{
			// the task screen alone: what follows is its own (see runTask)
			gTask = true;
			break;
		}
		else if (strcmp(argv[i], "--force-kid") == 0)
		{
			Settings::getInstance()->setBool("ForceKid", true);
		}
		else if (strcmp(argv[i], "--force-disable-filters") == 0)
		{
			Settings::getInstance()->setBool("ForceDisableFilters", true);
		}
		else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0)
		{
#ifdef WIN32
			// This is a bit of a hack, but otherwise output will go to nowhere
			// when the application is compiled with the "WINDOWS" subsystem (which we usually are).
			// If you're an experienced Windows programmer and know how to do this
			// the right way, please submit a pull request!
			AttachConsole(ATTACH_PARENT_PROCESS);
			freopen("CONOUT$", "wb", stdout);
#endif
			std::cout <<
				"EmulationStation, a graphical front-end for ROM browsing.\n"
				"Written by Alec \"Aloshi\" Lofquist.\n"
				"Version " << PROGRAM_VERSION_STRING << ", built " << PROGRAM_BUILT_STRING << "\n\n"
				"Command line arguments:\n"
				"--resolution [width] [height]	try and force a particular resolution\n"
				"--gamelist-only			skip automatic game search, only read from gamelist.xml\n"
				"--ignore-gamelist		ignore the gamelist (useful for troubleshooting)\n"
				"--draw-framerate		display the framerate\n"
				"--no-exit			don't show the exit option in the menu\n"
				"--no-splash			don't show the splash screen\n"
				"--debug				more logging, show console on Windows\n"				
				"--windowed			not fullscreen, should be used with --resolution\n"
				"--vsync [1/on or 0/off]		turn vsync on or off (default is on)\n"
				"--max-vram [size]		Max VRAM to use in Mb before swapping. 0 for unlimited\n"
				"--anti-aliasing [0, 2 or 4]	set MSAA anti-aliasing to disabled, 2x or 4x\n"
				"--force-kid		Force the UI mode to be Kid\n"
				"--force-kiosk		Force the UI mode to be Kiosk\n"
				"--force-disable-filters		Force the UI to ignore applied filters in gamelist\n"
				"--home [path]		Directory to use as home path\n"
				"--resources [path]	Extra directory to look for resources (fonts, images...)\n"
				"--data [path]		Directory of the music, the themes and the wallpapers\n"
				"--task --label [name] --log [file] [--check [file]] [--download|--reinstall|--update] -- [command...]\n"
				"			show the task screen: run a command (an installer) and its output\n"
				"--help, -h			summon a sentient, angry tuba\n\n"
				"--monitor [index]			monitor index\n\n"				
				"More information available in README.md.\n";
			return false; //exit after printing help
		}
	}

	return true;
}

bool verifyHomeFolderExists()
{
	//make sure the config directory exists	
	std::string configDir = Paths::getUserEmulationStationPath();
	if(!Utils::FileSystem::exists(configDir))
	{
		std::cout << "Creating config directory \"" << configDir << "\"\n";
		Utils::FileSystem::createDirectory(configDir);
		if(!Utils::FileSystem::exists(configDir))
		{
			std::cerr << "Config directory could not be created!\n";
			return false;
		}
	}

	return true;
}

// Returns true if everything is OK,
//called on exit, assuming we get far enough to have the log initialized
void onExit()
{
	Log::close();
}

#ifdef WIN32
#define PATH_MAX MAX_PATH
#include <direct.h>
#endif

static void setLocale()
{
	EsLocale::load();

	// (the characters that are typed and the short date are the ones of the system)
	setlocale(LC_CTYPE, "");
	setlocale(LC_TIME, "");
}


void signalHandler(int signum) 
{
	if (signum == SIGSEGV)
		LOG(LogError) << "Interrupt signal SIGSEGV received.\n";
	else if (signum == SIGFPE)
		LOG(LogError) << "Interrupt signal SIGFPE received.\n";
	else if (signum == SIGFPE)
		LOG(LogError) << "Interrupt signal SIGFPE received.\n";
	else
		LOG(LogError) << "Interrupt signal (" << signum << ") received.\n";

	Log::flush();

	// cleanup and close up stuff here  
	exit(signum);
}

void playVideo()
{
	ApiSystem::getInstance()->setReadyFlag(false);
	Settings::getInstance()->setBool("AlwaysOnTop", true);

	Window window;
	if (!window.init(true))
	{
		LOG(LogError) << "Window failed to initialize!";
		return;
	}

	Settings::getInstance()->setBool("VideoAudio", true);

	bool exitLoop = false;

	VideoVlcComponent vid(&window);
	vid.setVideo(gPlayVideo);
	vid.setOrigin(0.5f, 0.5f);
	vid.setPosition(Renderer::getScreenWidth() / 2.0f, Renderer::getScreenHeight() / 2.0f);
	vid.setMaxSize(Renderer::getScreenWidth(), Renderer::getScreenHeight());

	vid.setOnVideoEnded([&exitLoop]()
	{
		exitLoop = true;
		return false;
	});

	window.pushGui(&vid);

	vid.onShow();
	vid.topWindow(true);

	int lastTime = SDL_GetTicks();
	int totalTime = 0;

	while (!exitLoop)
	{
		SDL_Event event;

		if (SDL_PollEvent(&event))
		{
			do
			{
				if (event.type == SDL_QUIT)
					return;
			} 
			while (SDL_PollEvent(&event));
		}

		int curTime = SDL_GetTicks();
		int deltaTime = curTime - lastTime;

		if (vid.isPlaying())
		{
			totalTime += deltaTime;

			if (gPlayVideoDuration > 0 && totalTime > gPlayVideoDuration * 100)
				break;
		}

		Transform4x4f transform = Transform4x4f::Identity();
		vid.update(deltaTime);
		vid.render(transform);

		Renderer::swapBuffers();

		if (ApiSystem::getInstance()->isReadyFlagSet())
			break;
	}

	window.deinit(true);
}

void launchStartupGame()
{
	auto gamePath = SystemConf::getInstance()->get("global.bootgame.path");
	if (gamePath.empty() || !Utils::FileSystem::exists(gamePath))
		return;
	
	auto command = SystemConf::getInstance()->get("global.bootgame.cmd");
	if (!command.empty())
	{
		InputManager::getInstance()->init();
		command = Utils::String::replace(command, "%CONTROLLERSCONFIG%", InputManager::getInstance()->configureEmulators());
		Utils::Platform::ProcessStartInfo(command).run();		
	}	
}

// Retrobox: while a controller's hotkey is held, its other buttons and its
// d-pad belong to the hotkey's shortcuts (retrobox-inputd opens the overlay on
// Hotkey+A, and the Home mode's Hotkey+B, which takes the running game back),
// not to the menus: their presses are dropped, as RetroArch does while its
// hotkey is held, so Hotkey+B does not launch the selected game.
// Releases always go through, so nothing stays held here. A hotkey held for
// longer than HOTKEY_SHORTCUT_MS no longer counts: its release may never come
// (the overlay grabs the controllers while it is open).
#ifdef __ANDROID__
// ES went behind another app. The music is already paused and the window is not drawn (see WindowFocus), but
// the textures and the fonts stay in the memory the apps in front may need: they are released, and loaded again
// when they are asked for (the main loop takes care of the ones that have to be loaded at once).
//
// Releasing and loading everything again takes a while (the way back from a game is slow and shows black), and
// is only worth it when the apps in front are short of memory: it is done below this much available memory.
static const long RELEASE_BELOW_AVAILABLE_MB = 1200;

// What the system has free for the apps (MemAvailable), in MB; -1 when it cannot be read
static long availableMemoryMb()
{
	std::ifstream in("/proc/meminfo");
	std::string key;
	long kb = 0;
	std::string unit;
	while (in >> key >> kb >> unit)
	{
		if (key == "MemAvailable:")
			return kb / 1024;
	}

	return -1;
}

#ifdef __ANDROID__
// Whether what is drawn goes to the window. Android takes the surface of the window away while another app is in front, and
// gives a new one later. SDL binds it again when the app comes back, but if the app went and came quickly the new one can be
// later than that: the context is then on the old surface, or on none, and nothing that is drawn is seen. SDL thinks that it
// is where it was, so it has to be taken away before it is bound again.
static bool drawsOnWindow()
{
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	SDL_Window* sdlWindow = Renderer::getSDLWindow();
	if (sdlWindow == nullptr || !SDL_GetWindowWMInfo(sdlWindow, &info) || info.info.android.surface == EGL_NO_SURFACE)
		return false;

	if (eglGetCurrentSurface(EGL_DRAW) == info.info.android.surface)
		return true;

	// (kept: SDL forgets it if it cannot be bound now)
	static SDL_GLContext context = nullptr;
	if (SDL_GL_GetCurrentContext() != nullptr)
		context = SDL_GL_GetCurrentContext();

	SDL_GL_MakeCurrent(sdlWindow, nullptr);
	const bool bound = context != nullptr && SDL_GL_MakeCurrent(sdlWindow, context) == 0;

	static std::string lastReport; // (it is asked every frame)
	const std::string report = bound ? "" : SDL_GetError();
	if (bound || report != lastReport)
		LOG(LogInfo) << "The window has another surface: " << (bound ? "bound to it" : "it cannot be bound to it: " + report);
	lastReport = report;
	return bound;
}
#endif

static bool sResourcesReleased = false;

static void releaseResourcesInBackground(Window* window)
{
	// nothing plays behind another app
	window->cancelScreenSaver();

	const long available = availableMemoryMb();
	if (available < 0 || available >= RELEASE_BELOW_AVAILABLE_MB)
	{
		LOG(LogInfo) << "Resources kept: ES is in the background with " << available << " MB available";
		return;
	}

	// (it came back before this was heard, or the textures cannot be deleted any more)
	if (SDL_HasEvent(SDL_APP_DIDENTERFOREGROUND) || !drawsOnWindow())
		return;

	const Uint32 started = SDL_GetTicks();
	sResourcesReleased = true;

	TextureResource::clearQueue();
	ResourceManager::getInstance()->unloadAll();
	TextureResource::cleanupTextureResourceCache();

#ifdef M_PURGE
	// give the freed pages back to the system
	mallopt(M_PURGE, 0);
#endif

	LOG(LogInfo) << "Resources released in " << (SDL_GetTicks() - started) << " ms: ES is in the background with " << available << " MB available";
}
#endif

static const Uint32 HOTKEY_SHORTCUT_MS = 2000;

static bool isHotkeyShortcut(const SDL_Event& event)
{
	static std::map<SDL_JoystickID, Uint32> hotkeyDown;

	SDL_JoystickID which;
	Input input;
	switch (event.type)
	{
	case SDL_JOYBUTTONDOWN:
	case SDL_JOYBUTTONUP:
		which = event.jbutton.which;
		input = Input(which, TYPE_BUTTON, event.jbutton.button, event.jbutton.state == SDL_PRESSED, false);
		break;
	case SDL_JOYHATMOTION:
		which = event.jhat.which;
		input = Input(which, TYPE_HAT, event.jhat.hat, event.jhat.value, false);
		break;
	case SDL_JOYDEVICEREMOVED:
		hotkeyDown.erase(event.jdevice.which);
		return false;
	default:
		return false;
	}

	InputConfig* config = InputManager::getInstance()->getInputConfigByDevice(which);
	if (config == nullptr)
		return false;

	if (config->isMappedTo("hotkey", input))
	{
		if (input.value != 0)
			hotkeyDown[which] = SDL_GetTicks();
		else
			hotkeyDown.erase(which);

		return false;
	}

	auto down = hotkeyDown.find(which);
	return input.value != 0 && down != hotkeyDown.cend() && SDL_GetTicks() - down->second < HOTKEY_SHORTCUT_MS;
}

// #include "utils/MathExpr.h"

#if defined(__linux__)
#include <dlfcn.h>

// When the X server goes away (the session ends, the server dies), Xlib calls exit() from inside a
// call of the renderer, so the static objects are destroyed under it (the textures of the renderer
// among them) and the process ends with "double free or corruption". There is nothing left to
// save at that point: the process leaves at once.
static int xConnectionLost(void*)
{
	static const char message[] = "The connection to the X server was lost; exiting.\n";
	if (write(STDERR_FILENO, message, sizeof(message) - 1) < 0)
	{
		// nothing to do
	}
	_exit(1);
	return 0;
}

static void installXIOErrorHandler()
{
	typedef int (*IOErrorHandler)(void*);
	typedef IOErrorHandler (*SetIOErrorHandler)(IOErrorHandler);

	SetIOErrorHandler setter = (SetIOErrorHandler)dlsym(RTLD_DEFAULT, "XSetIOErrorHandler");
	if (setter != nullptr)
		setter(xConnectionLost);
}
#else
static void installXIOErrorHandler() { }
#endif

int main(int argc, char* argv[])
{
	// Utils::MathExpr::performUnitTests();

#ifdef WIN32
	// Must run before any window/message-queue APIs are touched.
	Utils::Platform::setDpiAwareness();
#endif

	// signal(SIGABRT, signalHandler);
#ifndef __ANDROID__
	signal(SIGFPE, signalHandler);
	signal(SIGILL, signalHandler);
#endif
	signal(SIGINT, signalHandler);
#ifndef __ANDROID__
	// (on Android the handler would hide the crash from the system: without it the backtrace is in
	// "adb logcat -s DEBUG")
	signal(SIGSEGV, signalHandler);
#endif
	// signal(SIGTERM, signalHandler);

	srand((unsigned int)time(NULL));

	std::locale::global(std::locale("C"));

	if(!parseArgs(argc, argv))
		return 0;

	// only show the console on Windows if HideConsole is false
#ifdef WIN32
	// MSVC has a "SubSystem" option, with two primary options: "WINDOWS" and "CONSOLE".
	// In "WINDOWS" mode, no console is automatically created for us.  This is good,
	// because we can choose to only create the console window if the user explicitly
	// asks for it, preventing it from flashing open and then closing.
	// In "CONSOLE" mode, a console is always automatically created for us before we
	// enter main. In this case, we can only hide the console after the fact, which
	// will leave a brief flash.
	// TL;DR: You should compile ES under the "WINDOWS" subsystem.
	// I have no idea how this works with non-MSVC compilers.
	if(!Settings::getInstance()->getBool("HideConsole"))
	{
		// we want to show the console
		// if we're compiled in "CONSOLE" mode, this is already done.
		// if we're compiled in "WINDOWS" mode, no console is created for us automatically;
		// the user asked for one, so make one and then hook stdin/stdout/sterr up to it
		if(AllocConsole()) // should only pass in "WINDOWS" mode
		{
			freopen("CONIN$", "r", stdin);
			freopen("CONOUT$", "wb", stdout);
			freopen("CONOUT$", "wb", stderr);
		}
	}else{
		// we want to hide the console
		// if we're compiled with the "WINDOWS" subsystem, this is already done.
		// if we're compiled with the "CONSOLE" subsystem, a console is already created;
		// it'll flash open, but we hide it nearly immediately
		if(GetConsoleWindow()) // should only pass in "CONSOLE" mode
			ShowWindow(GetConsoleWindow(), SW_HIDE);
	}
#endif

	// call this ONLY when linking with FreeImage as a static library
#ifdef FREEIMAGE_LIB
	FreeImage_Initialise();
#endif

	//if ~/.emulationstation doesn't exist and cannot be created, bail
	if(!verifyHomeFolderExists())
		return 1;

	if (!gPlayVideo.empty())
	{
		playVideo();
		return 0;
	}

	//start the logger, the control center keeps its own log
#ifdef BATOCERA
	Log::init(gControlCenter ? "es_controlcenter" : (gTask ? "es_task" : "es_log"));
#else
	Log::init();
#endif

	LOG(LogInfo) << "Retrostation - v" << PROGRAM_VERSION_STRING << ", built " << PROGRAM_BUILT_STRING;

	//always close the log on exit
	atexit(&onExit);

	// Set locale
	setLocale();

#ifdef __ANDROID__
	GuiAndroidSetup::useDataFolder(Settings::getInstance()->getString("DataFolder"));
#endif

#ifdef BATOCERA
	if (gControlCenter)
		return runControlCenter(argc, argv, gControlCenterXml, gControlCenterScreen, gControlCenterHidden);
#endif

	if (gTask)
		return runTask(argc, argv);

#if !WIN32
	if(enable_startup_game) {
	  // Run boot game, before Window Create for linux
	  launchStartupGame();
	}
#endif

	// Threaded initializations
	auto threadPool = new Utils::ThreadPool("main()", -3);
	auto vlcInit = threadPool->queueWorkItem([] { VideoVlcComponent::init(); });
	threadPool->queueWorkItem([] { ApiSystem::getInstance()->getIpAddress(); });
	threadPool->queueWorkItem([] { MetaDataList::initMetadata(); });
	threadPool->queueWorkItem([] { MameNames::init(); });
	threadPool->queueWorkItem([] { Genres::init(); });
	threadPool->queueWorkItem([] { HttpReq::resetCookies(); });
	threadPool->start();

	// Without a way to quit EmulationStation (ShowExit off, Retrobox's console mode), the
	// window manager can't close it either (Alt+F4): SDL then sends no SDL_QUIT when its
	// only window is asked to close. A signal (SIGTERM, a log out) still ends it.
	if (!Settings::getInstance()->getBool("ShowExit"))
		SDL_SetHint("SDL_QUIT_ON_LAST_WINDOW_CLOSE", "0");

	Window window;
	ViewController::init(&window);

	window.setReloadGamelistsCallback([&window] { ViewController::reloadAllGames(&window, true, true); });	
	window.pushGui(ViewController::get());
	StatusBar::reserveTop();
	if (!window.init(true, false))
	{
		LOG(LogError) << "Window failed to initialize!";
		return 1;
	}

	installXIOErrorHandler();

	Renderer::setWindowResizable(false);

	bool splashScreen = Settings::getInstance()->getBool("SplashScreen");
	bool splashScreenProgress = Settings::getInstance()->getBool("SplashScreenProgress");

	if (splashScreen)
		window.renderSplashScreen(splashScreenProgress ? _("Loading system config...") : _("Loading..."));

	Scripting::fireEvent("start");

	SystemScreenSaver screensaver(&window);
	CollectionSystemManager::init(&window);
	
	Zaparoo::checkZaparooEnabledAsync();
	PowerSaver::init();
	InputConfig::AssignActionButtons();

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::PDFEXTRACTION))
		TextureData::PdfHandler = ApiSystem::getInstance();
	
	threadPool->waitAllExcept(vlcInit); // Wait for what is necessary to read the systems

	// Initialize input
	InputManager::getInstance()->init();
	SDL_StopTextInput();

#ifdef WIN32	
	DWORD displayFrequency = 60;

	DEVMODE lpDevMode;
	memset(&lpDevMode, 0, sizeof(DEVMODE));
	lpDevMode.dmSize = sizeof(DEVMODE);
	lpDevMode.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFLAGS | DM_DISPLAYFREQUENCY;
	lpDevMode.dmDriverExtra = 0;

	if (EnumDisplaySettings(NULL, ENUM_CURRENT_SETTINGS, &lpDevMode) != 0) {
		displayFrequency = lpDevMode.dmDisplayFrequency; // default value if cannot retrieve from user settings.
	}

	int timeLimit = (1000 / displayFrequency) - 10;	 // Margin for vsync
	if (timeLimit < 0)
		timeLimit = 0;
#endif

	int lastTime = SDL_GetTicks();
	int ps_time = SDL_GetTicks();

	bool running = true;

	// What is left of the start: the systems, the first section, the music. False when there is no way to go on
	std::unique_ptr<HttpServerThread> httpServer;
	auto load = [&]
	{
		// without Retrobox the list of systems is made from the folder of the ROMs
		RomsFolder::ensureGenerated();

		// The games are looked for behind Home (see Library). Not when the frontend starts in the library, or has no sections:
		// there it is the first thing that is asked for.
		bool deferLibrary = ViewController::startsInHome();
#ifndef __ANDROID__
		// (on Android always: the media scanner has to finish with the card first)
		deferLibrary = deferLibrary && Library::canDefer();
#endif

		if (deferLibrary)
			Library::defer();
		else
			Library::read(&window, splashScreen && splashScreenProgress);

		// (without systems, or without them yet, there is none for the menus to take their look from. The rest of the frontend does
		// not depend on the games: the library tells what is wrong when it is asked for)
		if (!Library::available())
			ViewController::loadMenuTheme();

#ifdef __ANDROID__
		AndroidEmulators::restore(); // (a game that was open before this start: what was played waits for the library if it is deferred)
#endif

		SystemConf* systemConf = SystemConf::getInstance();

		NetworkThread* nthread = new NetworkThread(&window);
		SystemUpdate::checkAtStart(&window);
		httpServer.reset(new HttpServerThread(&window));

		// tts
		TextToSpeech::getInstance()->enable(Settings::getInstance()->getBool("TTS"), false);
	
		if (splashScreen)
			window.renderSplashScreen(_("Loading theme"));

		ViewController::get()->goToStart(true);


		threadPool->wait();
		delete threadPool;

		window.closeSplashScreen();

#if !WIN32
		// retrobox: the session has just started on a new main screen or video mode (console mode's
		// VIDEO OUTPUT and VIDEO MODE): it is kept only if it is confirmed here, as batocera asks.
		// Without an answer (a screen that shows nothing) the previous one comes back by itself
		std::string pendingDisplay = ApiSystem::getInstance()->getPendingSystemDisplay();
		if (!pendingDisplay.empty())
		{
			Window* pWindow = &window;
			auto msgBox = new GuiMsgBox(pWindow,
				_("KEEP THIS VIDEO OUTPUT AND MODE?") + "\n" + pendingDisplay + "\n\n" +
				_("WITHOUT AN ANSWER, THE PREVIOUS ONE COMES BACK IN A FEW SECONDS."),
				_("KEEP"), [pWindow]
				{
					auto result = ApiSystem::getInstance()->confirmSystemDisplay();
					if (result.second != 0)
						pWindow->pushGui(new GuiMsgBox(pWindow, result.first, _("OK"), nullptr));
				},
				_("REVERT"), [pWindow]
				{
					auto result = ApiSystem::getInstance()->revertSystemDisplay();
					if (result.second != 0)
						pWindow->pushGui(new GuiMsgBox(pWindow, result.first, _("OK"), nullptr));
				}, ICON_QUESTION);
			msgBox->setDefaultButton(1); // a stray press of the accept button must not keep a mode nobody saw
			window.pushGui(msgBox);
		}
#endif

		// Play music
		AudioManager::getInstance()->init();
		ViewController::playMusic();

		// What was pressed meanwhile was not for what is on the screen now
		SDL_FlushEvents(SDL_JOYAXISMOTION, SDL_JOYBUTTONUP);
		Renderer::setWindowResizable(true);
		lastTime = ps_time = SDL_GetTicks();
	};

	// The start, step by step: what a step leaves on the screen has to be gone before the next one
	const std::vector<std::function<void()>> steps =
	{
		[&] { GuiControllerWait::openIfNeeded(&window); },
#ifdef __ANDROID__
		[&] { GuiAndroidSetup::openIfNeeded(&window); },
#endif
		load
	};
	size_t step = 0;
	auto goOnStarting = [&]
	{
		while (step < steps.size() && window.peekGui() == ViewController::get())
			steps[step++]();
	};
	goOnStarting();

	// Create a flag in  temporary directory to signal READY state
	ApiSystem::getInstance()->setReadyFlag();

#ifdef BATOCERA
	bool hotkeyPressed = false;
#endif

#ifdef __ANDROID__
	Settings::setSystemAnimationsOff(AndroidBridge::animationsOff()); // (and with every way back, as they may have been changed)
#endif

#ifdef __ANDROID__
	Uint32 leftAt = 0; // when ES went behind another app (0: it is in front)
#endif

	bool repaint = false; // what the window showed when it lost the focus is not there any more

	while(running)
	{
		goOnStarting();

		SDL_Event event;

		int screenSaverTimeout = screensaver.getNextUpdateTimeout();
		bool screenSaverWait = screenSaverTimeout > 0;

		bool ps_standby =
			!screenSaverWait &&
			!window.isFadingFromBlack() &&
			PowerSaver::getState() &&
			(int)SDL_GetTicks() - ps_time > PowerSaver::getMode();

		int eventResult;

		if (screenSaverWait)
			eventResult = SDL_WaitEventTimeout(&event, screenSaverTimeout);
		else if (ps_standby)
			eventResult = SDL_WaitEventTimeout(&event, PowerSaver::getTimeout());
		else
			eventResult = SDL_PollEvent(&event);

		if (eventResult)
		{
			// PowerSaver can push events to exit SDL_WaitEventTimeout immediatly
			// Reset this event's state
			TRYCATCH("resetRefreshEvent", PowerSaver::resetRefreshEvent());

			do
			{
#ifdef BATOCERA
			  // global hotkeys
			  bool eventTaken = false;
			  if(event.type == SDL_JOYBUTTONDOWN || event.type == SDL_JOYBUTTONUP)
			    {
			      InputConfig* config = InputManager::getInstance()->getInputConfigByDevice(event.jbutton.which);
			      if(config)
				{
				  // Find first player controller info
				  auto playerDevices = InputManager::getInstance()->lastKnownPlayersDeviceIndexes();
				  auto playerDevice = playerDevices.find(0);
				  if (playerDevice != playerDevices.cend())
				    {
				      if (config->getDeviceIndex() == playerDevice->second.index)
					{
					  Input input = Input(event.jbutton.which, TYPE_BUTTON, event.jbutton.button, event.jbutton.state == SDL_PRESSED, false);
					  if (config->isMappedTo("hotkey", input))
					    hotkeyPressed = input.value != 0;

					  if(hotkeyPressed && input.value != 0)
					    {
					      std::string hotkey_controlcenter = Settings::getInstance()->getString("HOTKEY_CONTROLCENTER");
					      if (config->isMappedTo(hotkey_controlcenter, input))
						{
						  hotkeyPressed = false;
						  if (!toggleControlCenterInProcess(&window))
							  ApiSystem::getInstance()->launchControlcenter();
						  eventTaken = true;
						}
					    }
					}
				    }
				}
			    }
			  //
			  if(eventTaken)
			    continue;
#endif
				// Retrobox: the hotkey's shortcuts are not the menus' (it has to see every event, the hotkey's
				// release among them, which a shortcut below takes: else the buttons would be dropped for 2 s)
				const bool hotkeyShortcutKey = isHotkeyShortcut(event);

				// Home mode: the hotkey's shortcuts of ES, which is in front of the game: they do not act with a
				// menu open, and the black screensaver is left first (any button does that, not the game)
				{
					GameSession::HotkeyShortcut shortcut = GameSession::hotkeyShortcut(event);
					if (shortcut != GameSession::HotkeyShortcut::None)
					{
						if (window.isScreenSaverRendering())
							window.cancelScreenSaver();
						else if (window.peekGui() == ViewController::get() && ViewController::homeEnabled())
						{
							ViewController* views = ViewController::get();
							if (shortcut == GameSession::HotkeyShortcut::Tap)
							{
								// something open: from Home, its screen; from any other screen, Home.
								// nothing open: Home, and from Home, the games
								if (GameSession::isActive())
								{
									if (views->getTab() != TAB_HOME)
										views->goToTab(TAB_HOME);
									else
										views->goToTab(TAB_GAME);
								}
								else
									views->goToTab(views->getTab() == TAB_HOME ? TAB_LIBRARY : TAB_HOME);
							}
							else
								views->goToTab(shortcut == GameSession::HotkeyShortcut::Home ? TAB_HOME : TAB_GAME);
						}

						continue;
					}
				}

				if (hotkeyShortcutKey)
					continue;

#ifdef __ANDROID__
				// The language of the system was changed
				if (event.type == SDL_LOCALECHANGED)
				{
					SystemConf::getInstance()->systemLanguageChanged();
					ViewController::languageChanged(&window);
					continue;
				}

				// The home button of the system (see StationActivity.onNewIntent). It comes before the event of being in front again. With
				// ES in front the system takes the screen from it too, but only for a moment
				if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_AC_HOME)
				{
					if (step == steps.size()) // (the screens of the start stay)
						ViewController::get()->goHomeFromSystem(leftAt != 0 && SDL_GetTicks() - leftAt > 1000);
					continue;
				}
				if (event.type == SDL_KEYUP && event.key.keysym.sym == SDLK_AC_HOME)
					continue;

				if (event.type == SDL_WINDOWEVENT)
					LOG(LogDebug) << "SDL window event " << (int) event.window.event << " (" << event.window.data1 << "x" << event.window.data2 << ")";

				if (event.type == SDL_RENDER_DEVICE_RESET || event.type == SDL_RENDER_TARGETS_RESET)
					LOG(LogWarning) << "SDL says the GL objects may be gone (render " << (event.type == SDL_RENDER_DEVICE_RESET ? "device" : "targets") << " reset)";

				// Behind another app (this one is a launcher, so it stays alive for long): its memory is given back
				if (event.type == SDL_APP_DIDENTERBACKGROUND)
				{
					leftAt = SDL_GetTicks();
					AndroidEmulators::onBackground();
					releaseResourcesInBackground(&window);
					continue;
				}
				if (event.type == SDL_APP_DIDENTERFOREGROUND)
				{
					leftAt = 0;

					// The window of ES draws only black while it has no focus. The system tells it when the focus comes
					// back, but not when the app that had it dies while this one comes forward (an emulator that is
					// closed from itself): the screen would stay black. Being in front, ES has the focus.
					if (!WindowFocus::hasFocus())
					{
						LOG(LogInfo) << "ES is in front again but its window never got the focus back: taking it";
						WindowFocus::setFocus(true);
					}

					StatusBar::onForeground();
					Settings::setSystemAnimationsOff(AndroidBridge::animationsOff());
					AndroidApps::refreshSystemWallpaper(); // the user may have changed it
					AndroidEmulators::onForeground(); // (the time played of the game that was started)
					continue;
				}
#endif

				// Home mode: ES is behind a running game, whose inputs are not ES'
				if (GameSession::dropsInputWhileAway(event))
					continue;


				TRYCATCH("InputManager::parseEvent", InputManager::getInstance()->parseEvent(event, &window));

				// the window stops playing and drawing while it is not focused, with what it had on the screen (but not a screensaver)
				if (WindowFocus::handleEvent(event))
					repaint |= window.cancelScreenSaver();
				else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_EXPOSED)
					repaint = true;

				if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_RESIZED && Settings::getInstance()->getBool("Windowed"))
				{
					if (Renderer::onScreenSizeChanged(event.window.data1, event.window.data2))
					{
						Renderer::setWindowResizable(false);

						window.closeSplashScreen();

						while (window.peekGui() && window.peekGui() != ViewController::get())
							delete window.peekGui();

						ViewController::get()->reloadAll(&window);
						window.closeSplashScreen();

						Renderer::setWindowResizable(true);
					}
				}				

				if (event.type == SDL_QUIT)
					running = false;
			} 
			while(SDL_PollEvent(&event));

			// check guns
			InputManager::getInstance()->updateGuns(&window);

			// triggered if exiting from SDL_WaitEvent due to event
			if (ps_standby || (screenSaverWait && !screensaver.isScreenSaverActive()))
				// show as if continuing from last event
				lastTime = SDL_GetTicks();

			// reset counter
			ps_time = SDL_GetTicks();
		}
		else if (ps_standby == false)
		{
		  // check guns
		  InputManager::getInstance()->updateGuns(&window);

		  if (screenSaverWait)
			ps_time = SDL_GetTicks();

		  // If exitting SDL_WaitEventTimeout due to timeout. Trail considering
		  // timeout as an event
		  //	ps_time = SDL_GetTicks();
		}

		if (window.isSleeping())
		{
			lastTime = SDL_GetTicks();
			SDL_Delay(1); // this doesn't need to be accurate, we're just giving up our CPU time until something wakes us up
			continue;
		}

		int curTime = SDL_GetTicks();
		int deltaTime = curTime - lastTime;
		lastTime = curTime;

		// cap deltaTime if it ever goes negative
		if(deltaTime < 0)
			deltaTime = 1000;

#ifdef __ANDROID__
		// Without its window there is nothing to do: what is drawn is not seen, and the textures that are made are lost
		if (!drawsOnWindow())
		{
			SDL_Delay(30);
			continue;
		}

		if (sResourcesReleased && WindowFocus::hasFocus())
		{
			const Uint32 started = SDL_GetTicks();
			ResourceManager::getInstance()->reloadAll();
			sResourcesReleased = false;
			LOG(LogInfo) << "Resources loaded again in " << (SDL_GetTicks() - started) << " ms";
		}
#endif

		GameSession::pollLauncher();
		RomsFolder::update(); // (the answer of the picker of folders of Android)
		if (step == steps.size())
		{
			Library::update(&window);
			GuiControllerWait::openIfLost(&window);
		}
#ifdef __ANDROID__
		AndroidEmulators::update(); // (the emulator of the open game may have closed)
#endif

		TRYCATCH("Window.update" ,window.update(deltaTime))	
		if (WindowFocus::hasFocus() && !GameSession::focusGraceActive())
		{
			// the music stays off while a game is open, even with ES in front; the
			// sounds of the navigation are not music and go on
			if (AudioManager::isInitialized())
				AudioManager::getInstance()->setSuspended(GameSession::isProcessSession());

			TRYCATCH("Window.render", window.render())
			repaint = false;
		}
		else
		{
			if (AudioManager::isInitialized())
				AudioManager::getInstance()->setSuspended(true);

			// Nothing is played nor drawn while the window is not focused: the screen stays as it was, which takes nothing from
			// the game that is in front (a frame does, even a black one). Only what the system lost is drawn, once
#ifndef __ANDROID__
			if (repaint)
			{
				if (WindowFocus::hasFocus())
					WindowFocus::drawBlank(false); // (a game that may be closing: see GameSession::focusGraceActive)
				else
					TRYCATCH("Window.render", window.render())
				Renderer::swapBuffers();
				repaint = false;
			}
#endif
			SDL_Delay(30);
			continue;
		}

		int fpsLimit = Settings::FpsLimit();
		if (fpsLimit > 0)
		{
			int frameTime = (1000 + fpsLimit / 2) / fpsLimit;
			int processDuration = SDL_GetTicks() - curTime;
			if (processDuration < frameTime)
			{
				int timeToWait = frameTime - processDuration;
				if (timeToWait > 0 && timeToWait < 100)
					SDL_Delay(timeToWait);
			}
		}

		Renderer::swapBuffers();		
	}

	// Home mode: a game may still be running behind ES
	GameSession::shutdown(&window);

	// Retrobox: the themes go away from here on
	Settings::getInstance()->setSavedCallback(nullptr);

	if (Utils::Platform::isFastShutdown())
		Settings::getInstance()->setBool("IgnoreGamelist", true);

	Library::cancel(&window);
	WatchersManager::stop();
	Romm::RommSync::stop();
	Romm::RommPlaySessions::stop();
	Romm::stopOnDemand();
	ThreadedHasher::stop();
	ThreadedScraper::stop();

	ApiSystem::getInstance()->deinit();

	while (window.peekGui() != ViewController::get())
		delete window.peekGui();

	if (SystemData::hasDirtySystems())
		window.renderSplashScreen(_("SAVING METADATA. PLEASE WAIT..."));

	MameNames::deinit();
	ViewController::saveState();
	CollectionSystemManager::deinit();
	SystemData::deleteSystems();
	Scripting::exitScriptingEngine();

	// call this ONLY when linking with FreeImage as a static library
#ifdef FREEIMAGE_LIB
	FreeImage_DeInitialise();
#endif
	
	// Delete ViewController
	while (window.peekGui() != nullptr)
		delete window.peekGui();

	window.deinit();

	Utils::Platform::processQuitMode();

	LOG(LogInfo) << "EmulationStation cleanly shutting down.";

	Log::flush();

	return 0;
}

