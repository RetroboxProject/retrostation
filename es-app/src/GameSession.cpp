#include "GameSession.h"

#include "views/ViewController.h"
#include "views/HomeView.h"
#include "views/AppsView.h"
#include "ApiSystem.h"
#include "InputManager.h"
#include "Log.h"
#include "Settings.h"
#include "SystemData.h"
#include "Window.h"
#include "WindowFocus.h"
#include "guis/GuiLaunchScreen.h"
#include "guis/GuiMsgBox.h"
#include "LocaleES.h"
#ifdef __ANDROID__
#include "AndroidEmulators.h"
#endif
#include "utils/FileSystemUtil.h"

#include <SDL.h>

#ifndef WIN32

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <ctime>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace
{
	// How long ES waits for a game to quit when ES itself is closing
	const Uint32 SHUTDOWN_WAIT_MS = 10000;

	// Axis values beyond this are a push, not noise
	const int AXIS_PUSH = 8192;

	// Shared with the thread that waits for the process. The thread posts under the lock
	// and shutdown() cancels under it, so nothing is posted to a window that is gone.
	struct Watch
	{
		std::mutex mutex;
		bool cancelled = false;
		std::atomic<bool> exited{false}; // the process is gone (the UI thread has not seen it yet)
	};

	struct Session
	{
		GameSession::Data data;
		unsigned int id = 0;
		pid_t pid = -1;
		std::shared_ptr<Watch> watch;
		bool finished = false;

		// the game is being asked to quit for what comes next (see GameSession::quitThen)
		bool ending = false;
		std::function<void()> then;
		std::function<void()> failed;
	};

	// UI thread only
	std::shared_ptr<Session> sCurrent;
	unsigned int sNextId = 1;

	// ES's GUI was told it is hidden (the focus went) and not yet that it is back
	bool sGuiSuspended = false;

	struct PendingReload
	{
		bool pending = false;
		Window* window = nullptr;
		bool deleteCurrentGui = false;
		bool doCallExternalTriggers = false;
		bool updateGameLists = false;
	};

	PendingReload sPending;

	// the popup of a game that is closing goes by itself after this long, whatever happens
	const int END_POPUP_TIMEOUT_MS = 15000;

	// Where Retrobox's other programs look for what ES publishes (the same directory as session.json)
	std::string runtimeDir()
	{
		const char* explicitDir = getenv("RETROBOX_RUNTIME_DIR");
		if (explicitDir != nullptr && *explicitDir != '\0')
			return explicitDir;

		const char* xdg = getenv("XDG_RUNTIME_DIR");
		if (xdg != nullptr && xdg[0] == '/')
			return std::string(xdg) + "/retrobox";

		return "/tmp/retrobox-" + std::to_string((long)getuid());
	}

	std::string homeFile()
	{
		return runtimeDir() + "/home.json";
	}

	// Runs one of Retrobox's commands without waiting for it. A bare command name (with or without
	// arguments) is one of Retrobox's scripts, which are not in ES' PATH: it is looked for in their directory.
	void runRetroboxCommand(std::string command)
	{
		if (command.empty())
			return;

		const size_t space = command.find(' ');
		const std::string name = command.substr(0, space);
		if (name.find('/') == std::string::npos)
		{
			const std::string script = retroboxScript(name);
			if (Utils::FileSystem::exists(script))
				command = "\"" + script + "\"" + (space == std::string::npos ? "" : command.substr(space));
		}

		Utils::Platform::ProcessStartInfo info(command);
		info.waitForExit = false;
		info.showWindow = false;
		info.window = nullptr;

		// the game's captured output is in the default files: do not overwrite it
		info.stderrFilename = "es_resume_stderr.log";
		info.stdoutFilename = "es_resume_stdout.log";
		info.run();
	}

	// Tells whoever maps the controllers for the game (retrobox-inputd) whether ES is the
	// window in front, so it does not also feed ES with the game's keys
	void writeHomeState(bool focused)
	{
		const std::string dir = runtimeDir();
		Utils::FileSystem::createDirectory(dir);

		const std::string file = homeFile();
		const std::string temporary = file + ".tmp";
		{
			std::ofstream out(temporary, std::ios::trunc);
			out << "{\"version\":1,\"pid\":" << (long)getpid() << ",\"focused\":" << (focused ? "true" : "false") << "}\n";
			if (!out)
				return;
		}

		if (rename(temporary.c_str(), file.c_str()) != 0)
			unlink(temporary.c_str());
	}

	void removeHomeState()
	{
		unlink(homeFile().c_str());
	}

	// The popup of a game that is closing is up (it goes when ES has the focus back, if
	// nothing is waiting for the game to be gone, or when the process ends)
	bool sClosingPopup = false;

	// The launcher says (launch.json) that the game is on its way out, whoever asked
	bool sLauncherEnding = false;
	unsigned int sLastLauncherPoll = 0;

	// ES got the focus back without being asked to (nobody ran retrobox-home): the game may just have
	// quit by itself, and the launcher says so a moment later. The window stays black until it does,
	// or until it is sure that the game is still there, so the screen ES had does not show in between.
	bool sFocusGrace = false;
	unsigned int sFocusGraceStart = 0;
	const unsigned int FOCUS_GRACE_MS = 450;

	// The overlay (retrobox-overlay) is on screen over ES: it takes the focus, and ES is still the window in
	// front for whoever pauses and maps the game, so that is not a loss of the focus to the game.
	bool sOverlayCover = false;
	unsigned int sOverlayGoneAt = 0;

	// The overlay says it runs in overlay.lock (its pid, held with flock for as long as it runs; the file stays
	// when it is gone, so the pid is checked to be a live overlay; the lock itself is not taken: that would make
	// an overlay that starts at that moment believe another one is up)
	bool overlayRunning()
	{
		std::ifstream file(runtimeDir() + "/overlay.lock");
		long pid = 0;
		if (!(file >> pid) || pid <= 1)
			return false;

		std::ifstream comm("/proc/" + std::to_string(pid) + "/comm");
		std::string name;
		std::getline(comm, name);
		return name.rfind("retrobox-overl", 0) == 0;
	}

	void showClosingPopup(Window* window, const std::string& text)
	{
		if (sClosingPopup || WindowFocus::isLaunchScreenShown() || !WindowFocus::hasFocus())
			return;

		auto* popup = new GuiLaunchScreen(window, text);
		popup->setAutoClose(END_POPUP_TIMEOUT_MS);
		window->pushGui(popup);
		sClosingPopup = true;
	}

	// The phase the launcher published in launch.json ("starting", "running", "ending"), or ""
	std::string launcherPhase()
	{
		std::ifstream file(runtimeDir() + "/launch.json");
		if (!file)
			return "";

		const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		size_t key = text.find("\"phase\"");
		if (key == std::string::npos)
			return "";

		size_t open = text.find('"', text.find(':', key) + 1);
		if (open == std::string::npos)
			return "";

		size_t close = text.find('"', open + 1);
		return close == std::string::npos ? "" : text.substr(open + 1, close - open - 1);
	}

	FileData* resolveGame(const std::string& systemName, const std::string& path)
	{
		SystemData* system = SystemData::getSystem(systemName);
		if (system == nullptr || system->getRootFolder() == nullptr)
			return nullptr;

		FileData* game = system->getRootFolder()->FindByPath(path);
		return (game != nullptr && game->getType() == GAME) ? game : nullptr;
	}

	// The section the shortcut that brought ES to the front asked for ("home" or "now-playing"), written
	// by retrobox-home next to home.json; it is read once, and a file that is not fresh is not heard
	std::string takeRequestedSection()
	{
		const std::string file = runtimeDir() + "/home-section";
		std::string section;
		{
			std::ifstream in(file);
			std::getline(in, section);
		}

		struct stat st;
		const bool fresh = stat(file.c_str(), &st) == 0 && difftime(time(nullptr), st.st_mtime) < 5.0;
		unlink(file.c_str());

		return fresh ? section : std::string();
	}

	// ES is in front of a running game: it shows itself, on the screen that was asked for (see retrobox-home), if any
	void showFrontend(Window* window, const std::string& section)
	{
		window->reactivateGui();
		sGuiSuspended = false;

		if (ViewController::hasInstance() && !sCurrent->ending && !sLauncherEnding)
		{
			ViewController::get()->showAfterMinimizing(section);
		}
	}

	void onFocusChanged(bool focused)
	{
		if (!sCurrent || sCurrent->finished)
			return;

		// the overlay over ES: nothing changes (the game stays paused, ES stays where it was)
		if (!focused && overlayRunning())
		{
			LOG(LogInfo) << "The overlay has the focus over ES";
			sOverlayCover = true;
			sOverlayGoneAt = 0;
			return;
		}

		if (focused && sOverlayCover)
		{
			sOverlayCover = false;
			return;
		}

		sOverlayCover = false;
		writeHomeState(focused);

		// the game waits while ES is in front (the command reads what was just written)
		runRetroboxCommand(Settings::getInstance()->getString("HomePauseCommand"));

		Window* window = sCurrent->data.window;
		if (focused)
		{
			// the focus loss took the closing popup down
			sClosingPopup = false;

			const std::string section = takeRequestedSection();
			if (!sCurrent->ending && !sLauncherEnding && launcherPhase() == "ending")
				sLauncherEnding = true;

			if (sCurrent->ending || sLauncherEnding)
			{
				// the game is on its way out (it quit by itself, or something else closed it, with the
				// game in front and not ES): the popup is up again, as it would be had ES closed it
				window->reactivateGui();
				sGuiSuspended = false;
				showClosingPopup(window, sCurrent->then ? _("CLOSING PREVIOUS GAME...") : _("CLOSING GAME..."));
			}
			else if (section.empty())
			{
				// not asked for: wait a moment to see whether the game is going away (see sFocusGrace)
				sFocusGrace = true;
				sFocusGraceStart = SDL_GetTicks();
			}
			else
				showFrontend(window, section);
		}
		else
		{
			sFocusGrace = false;
			window->suspendGui();
			sGuiSuspended = true;
		}
	}

	// On the UI thread, once the process is over: ends the launch exactly once
	void onProcessExit(unsigned int id, int exitCode)
	{
		if (!sCurrent || sCurrent->id != id || sCurrent->finished)
			return;

		std::shared_ptr<Session> session = sCurrent;
		session->finished = true;
		sFocusGrace = false;
		sOverlayCover = false;

		// what was waiting for the game to quit runs once everything else is settled
		std::function<void()> then = std::move(session->then);

		WindowFocus::setFocusListener(nullptr);
		sClosingPopup = false;
		sLauncherEnding = false;

		const unsigned int exitStart = SDL_GetTicks();

		LaunchGameOptions options = session->data.options;
		options.saveStateInfo = session->data.saveState.get();

		// the lists may have been rebuilt, or the game removed: look it up again
		FileData* game = resolveGame(session->data.systemName, session->data.path);

		try
		{
			if (game != nullptr)
				game->finishAsyncSession(session->data.window, options, exitCode, session->data.startTime, session->data.p2kConv);
			else
			{
				LOG(LogWarning) << "The game of the session is gone from the lists: " << session->data.path;
				FileData::finishOrphanedSession(session->data.window, exitCode, session->data.p2kConv);
			}
		}
		catch (...)
		{
			LOG(LogError) << "The end of the game session failed";
		}

		removeHomeState();

		// the GUI was left hidden if the window never got the focus back: it is shown now,
		// once (finishing the game does not do it when ES stayed alive behind it)
		if (sGuiSuspended)
			session->data.window->reactivateGui();

		LOG(LogInfo) << "Game session finished in " << (SDL_GetTicks() - exitStart) << " ms";

		// from here on the lists can be rebuilt again
		sCurrent.reset();

		// the view shows itself again only if it was hidden: when the window came back
		// before the process was gone it already did (and played its animation)
		const bool reshow = sGuiSuspended;
		sGuiSuspended = false;

		ViewController::get()->onGameSessionFinished(game, reshow);

		// the music comes back, unless another game is about to start
		if (!then)
			ViewController::get()->resumeMusic();

		if (sPending.pending)
		{
			const PendingReload reload = sPending;
			sPending = PendingReload();
			ViewController::reloadAllGames(reload.window, reload.deleteCurrentGui, reload.doCallExternalTriggers, reload.updateGameLists);
		}

		if (then)
			then();
	}

	// On the UI thread: the game was asked to quit and it did not
	void onEndFailed(unsigned int id)
	{
		if (!sCurrent || sCurrent->id != id || sCurrent->finished || !sCurrent->ending)
			return;

		LOG(LogWarning) << "The game did not quit when asked to";

		std::function<void()> failed = std::move(sCurrent->failed);
		sCurrent->ending = false;
		sCurrent->then = nullptr;

		GuiLaunchScreen::close();

		if (failed)
			failed();
	}
}

bool GameSession::homeModeEnabled()
{
	return Utils::Platform::isRetroboxSession() && Settings::getInstance()->getBool("HomeMode");
}

bool GameSession::homeModeFor(FileData* game)
{
	if (!homeModeEnabled() || game == nullptr || Settings::getInstance()->getBool("HomeModeWindows"))
		return homeModeEnabled();

	const std::string system = game->getSourceFileData()->getSystem()->getName();
	return system != "windows" && system != "windows_installers" && game->getEmulator() != "kodi";
}

bool GameSession::canMinimize()
{
#ifdef __ANDROID__
	return Settings::getInstance()->getBool("AndroidRootMode");
#else
	return homeModeEnabled();
#endif
}

bool GameSession::isActive()
{
#ifdef __ANDROID__
	// (with root, the game of the emulator that is open: what shows it - Now playing - wants that)
	if (AndroidEmulators::isOpen())
		return true;
#endif

	return sCurrent != nullptr;
}

bool GameSession::isProcessSession()
{
	return sCurrent != nullptr;
}

bool GameSession::isRunningGame(FileData* game)
{
#ifdef __ANDROID__
	if (AndroidEmulators::isRunning(game))
		return true;
#endif

	if (!sCurrent || game == nullptr)
		return false;

	FileData* source = game->getSourceFileData();
	return source != nullptr && source->getSystem() != nullptr &&
		source->getSystem()->getName() == sCurrent->data.systemName && source->getPath() == sCurrent->data.path;
}

bool GameSession::start(Data&& data, const Utils::Platform::ProcessStartInfo& process)
{
	if (sCurrent)
		return false;

	const pid_t pid = process.spawn();
	if (pid < 0)
	{
		LOG(LogError) << "Could not start the game process";
		return false;
	}

	auto session = std::make_shared<Session>();
	session->data = std::move(data);
	session->id = sNextId++;
	session->pid = pid;
	session->watch = std::make_shared<Watch>();
	sCurrent = session;

	// ES is in front until the game's window takes the focus
	writeHomeState(false);
	WindowFocus::setFocusListener([](bool focused) { onFocusChanged(focused); });

	std::thread([watch = session->watch, pid, id = session->id, window = session->data.window]
	{
		int status = 0;
		pid_t result;
		do
		{
			result = waitpid(pid, &status, 0);
		}
		while (result < 0 && errno == EINTR);

		// same reading of the status as the synchronous launch: a status that cannot be known is a failure
		int exitCode = 1;
		if (result == pid)
		{
			if (WIFEXITED(status))
				exitCode = WEXITSTATUS(status);
			else if (WIFSIGNALED(status))
				exitCode = 128 + WTERMSIG(status);
		}

		watch->exited = true;

		std::lock_guard<std::mutex> lock(watch->mutex);
		if (watch->cancelled)
			return;

		window->postToUiThread([id, exitCode] { onProcessExit(id, exitCode); });
	}).detach();

	return true;
}

bool GameSession::deferReload(Window* window, bool deleteCurrentGui, bool doCallExternalTriggers, bool updateGameLists)
{
	if (!sCurrent)
		return false;

	sPending.pending = true;
	sPending.window = window;
	sPending.deleteCurrentGui |= deleteCurrentGui;
	sPending.doCallExternalTriggers |= doCallExternalTriggers;
	sPending.updateGameLists |= updateGameLists;

	LOG(LogInfo) << "A game is running: the reload of the game lists waits for it to end";
	return true;
}

bool GameSession::dropsInputWhileAway(const SDL_Event& event)
{
	if (!sCurrent || WindowFocus::hasFocus())
		return false;

	switch (event.type)
	{
	case SDL_KEYDOWN:
	case SDL_JOYBUTTONDOWN:
	case SDL_CONTROLLERBUTTONDOWN:
	case SDL_MOUSEBUTTONDOWN:
	case SDL_FINGERDOWN:
		return true;

	case SDL_JOYHATMOTION:
		return event.jhat.value != SDL_HAT_CENTERED;

	case SDL_JOYAXISMOTION:
		return event.jaxis.value > AXIS_PUSH || event.jaxis.value < -AXIS_PUSH;
	}

	return false;
}

// How long the hotkey is held alone before the overlay opens (retrobox-inputd); a tap is shorter
static const unsigned int HOTKEY_HOLD_MS = 600;

struct HotkeyChord
{
	bool hotkey = false;
	bool dedicated = false; // the hotkey is a button of its own (Home/Guide), not Select
	bool alone = false;     // nothing was pressed since the hotkey went down
	unsigned int downAt = 0; // when it went down (ms)
	GameSession::HotkeyShortcut armed = GameSession::HotkeyShortcut::None;
};

// Whether this button is the hotkey and nothing else: a button of its own (Home, Guide) and not one that
// has another function in ES (Select, Start, a face button...), which never does anything by itself as the hotkey
static bool isDedicatedHotkey(InputConfig* config, const Input& input)
{
	static const char* const functions[] = { "a", "b", "x", "y", "start", "select", "up", "down", "left", "right",
		"pageup", "pagedown", "l2", "r2", "l3", "r3" };

	for (const char* name : functions)
		if (config->isMappedTo(name, input))
			return false;

	return true;
}

// What the hotkey does while ES is in front, per controller:
// - a tap of a dedicated hotkey (Home/Guide, not a button of the games) is the Tap shortcut: main.cpp turns it
//   into Home with something open (from Home: the Now playing screen), or the games from Home;
// - Hotkey + A (setting HomeHomeButton) goes to Home too, and it is the way when the hotkey is Select;
// - Hotkey + B (setting HomeNowPlayingButton) goes to the Now playing screen.
// They act when the button is let go, not when it goes down: the game must not see the press go by as it
// gets the focus back (with the hotkey still held it would take it for a shortcut of its own).
static GameSession::HotkeyShortcut hotkeyShortcut(const SDL_Event& event, std::map<SDL_JoystickID, HotkeyChord>& chords)
{
	using Shortcut = GameSession::HotkeyShortcut;

	if (event.type == SDL_JOYDEVICEREMOVED)
	{
		chords.erase(event.jdevice.which);
		return Shortcut::None;
	}

	if (event.type != SDL_JOYBUTTONDOWN && event.type != SDL_JOYBUTTONUP)
		return Shortcut::None;

	const SDL_JoystickID which = event.jbutton.which;
	InputConfig* config = InputManager::getInstance()->getInputConfigByDevice(which);
	if (config == nullptr)
		return Shortcut::None;

	const bool pressed = event.jbutton.state == SDL_PRESSED;
	const Input input = Input(which, TYPE_BUTTON, event.jbutton.button, pressed, false);
	HotkeyChord& chord = chords[which];

	if (config->isMappedTo("hotkey", input))
	{
		if (pressed)
		{
			chord.dedicated = isDedicatedHotkey(config, input);
			chord.alone = true;
			chord.downAt = SDL_GetTicks();
			chord.armed = Shortcut::None;
		}
		else
		{
			// let go before the overlay opens (the input daemon opens it at HOTKEY_HOLD_MS)
			const bool tap = chord.hotkey && chord.alone && chord.dedicated && WindowFocus::hasFocus() && SDL_GetTicks() - chord.downAt < HOTKEY_HOLD_MS;
			chord.alone = false;
			chord.armed = Shortcut::None;
			chord.hotkey = false;
			return tap ? Shortcut::Tap : Shortcut::None;
		}

		chord.hotkey = pressed;
		return Shortcut::None;
	}

	// anything else pressed in between is another shortcut
	if (pressed)
		chord.alone = false;

	Shortcut wanted = Shortcut::None;
	const std::string home = Settings::getInstance()->getString("HomeHomeButton");
	const std::string nowPlaying = Settings::getInstance()->getString("HomeNowPlayingButton");
	if (!home.empty() && config->isMappedTo(home, input))
		wanted = Shortcut::Home;
	else if (!nowPlaying.empty() && config->isMappedTo(nowPlaying, input) && sCurrent)
		wanted = Shortcut::NowPlaying; // (there is no screen of a game without one)

	if (wanted == Shortcut::None)
	{
		if (pressed)
			chord.armed = Shortcut::None;

		return Shortcut::None;
	}

	if (pressed)
	{
		chord.armed = chord.hotkey ? wanted : Shortcut::None;
		return Shortcut::None;
	}

	// let go with the hotkey still held: the chord is complete
	const Shortcut complete = (chord.hotkey && chord.armed == wanted) ? wanted : Shortcut::None;
	chord.armed = Shortcut::None;

	if (complete != Shortcut::None)
		LOG(LogInfo) << "Hotkey shortcut " << (int)complete << ", ES in front: " << WindowFocus::hasFocus();

	return WindowFocus::hasFocus() ? complete : Shortcut::None;
}

GameSession::HotkeyShortcut GameSession::hotkeyShortcut(const SDL_Event& event)
{
	static std::map<SDL_JoystickID, HotkeyChord> chords;
	return ::hotkeyShortcut(event, chords);
}

bool GameSession::focusGraceActive()
{
	return sFocusGrace;
}

void GameSession::pollLauncher()
{
	if (!sCurrent || sCurrent->finished)
	{
		sFocusGrace = false;
		sOverlayCover = false;
		return;
	}

	// the overlay is gone and the focus did not come back to ES (the game took it, or what was asked of the overlay
	// ended the game): it is a loss of the focus after all
	if (sOverlayCover)
	{
		const unsigned int now = SDL_GetTicks();
		if (overlayRunning())
			sOverlayGoneAt = 0;
		else if (WindowFocus::hasFocus())
			sOverlayCover = false;
		else if (sOverlayGoneAt == 0)
			sOverlayGoneAt = now;
		else if (now - sOverlayGoneAt > 500)
		{
			sOverlayCover = false;
			onFocusChanged(false);
		}
	}

	if (sFocusGrace)
	{
		Window* window = sCurrent->data.window;
		if (launcherPhase() == "ending")
		{
			sFocusGrace = false;
			sLauncherEnding = true;
			LOG(LogInfo) << "The launcher says the game is ending";
			window->reactivateGui();
			sGuiSuspended = false;
			showClosingPopup(window, _("CLOSING GAME..."));
		}
		else if (SDL_GetTicks() - sFocusGraceStart >= FOCUS_GRACE_MS)
		{
			sFocusGrace = false;
			showFrontend(window, std::string());
		}
		return;
	}

	if (sLauncherEnding)
		return;

	// a few times a second is plenty, and it is a small file
	const unsigned int now = SDL_GetTicks();
	if (now - sLastLauncherPoll < 150)
		return;

	sLastLauncherPoll = now;

	if (launcherPhase() != "ending")
		return;

	// the emulator quit by itself, or something else closed it: ES knows as the launcher does
	sLauncherEnding = true;
	LOG(LogInfo) << "The launcher says the game is ending";
	showClosingPopup(sCurrent->data.window, _("CLOSING GAME..."));
}

void GameSession::closeGame(Window* window)
{
	const auto failed = [window] { window->pushGui(new GuiMsgBox(window, _("THE RUNNING GAME DID NOT QUIT"), _("OK"), nullptr, ICON_ERROR)); };

#ifdef __ANDROID__
	if (AndroidEmulators::isOpen())
	{
		if (AndroidEmulators::close())
			ViewController::get()->resumeMusic();
		else
			failed();
		return;
	}
#endif

	if (!sCurrent || sCurrent->finished)
		return;

	LOG(LogInfo) << "Closing the running game";
	quitThen(nullptr, failed);
}

void GameSession::confirmClose(Window* window)
{
	static bool asking = false;

#ifdef __ANDROID__
	const bool androidGame = AndroidEmulators::isOpen();
#else
	const bool androidGame = false;
#endif

	if ((!sCurrent || sCurrent->finished || sCurrent->ending) && !androidGame)
		return;

	// pressed again with the question up
	if (asking && dynamic_cast<GuiMsgBox*>(window->peekGui()) != nullptr)
		return;

	asking = true;
	window->pushGui(new GuiMsgBox(window, (runningIsApp() ? _("Close the running app?") : _("Close the running game?")) + "\r\n" + runningGameName(),
		_("YES"), [window] { asking = false; closeGame(window); },
		_("NO"), [] { asking = false; }));
}

bool GameSession::resume()
{
	static Uint32 last = 0;

#ifdef __ANDROID__
	const bool androidGame = AndroidEmulators::isOpen();
#else
	const bool androidGame = false;
#endif

	if (!sCurrent && !androidGame)
		return false;

	const Uint32 now = SDL_GetTicks();
	if (last != 0 && now - last < 1000)
		return true; // (it is on its way)

	last = now;

#ifdef __ANDROID__
	if (androidGame)
		return AndroidEmulators::resume();
#endif

	LOG(LogInfo) << "Bringing the running game back";
	runRetroboxCommand(Settings::getInstance()->getString("HomeResumeCommand"));
	return true;
}

FileData* GameSession::findGame(const std::string& systemName, const std::string& path)
{
	return resolveGame(systemName, path);
}

FileData* GameSession::runningGame()
{
#ifdef __ANDROID__
	std::string androidSystem, androidPath;
	if (AndroidEmulators::current(androidSystem, androidPath))
		return resolveGame(androidSystem, androidPath);
#endif

	if (!sCurrent)
		return nullptr;

	return resolveGame(sCurrent->data.systemName, sCurrent->data.path);
}

bool GameSession::runningIsApp()
{
	if (!sCurrent)
		return false;

	for (const std::string& name : AppsView::appSystems())
		if (sCurrent->data.systemName == name)
			return true;

	return false;
}

std::string GameSession::runningGameName()
{
#ifdef __ANDROID__
	std::string androidSystem, androidPath;
	if (AndroidEmulators::current(androidSystem, androidPath))
	{
		FileData* androidGame = resolveGame(androidSystem, androidPath);
		return androidGame != nullptr ? androidGame->getName() : Utils::FileSystem::getFileName(androidPath);
	}
#endif

	if (!sCurrent)
		return "";

	FileData* game = resolveGame(sCurrent->data.systemName, sCurrent->data.path);
	if (game != nullptr)
		return game->getName();

	return Utils::FileSystem::getFileName(sCurrent->data.path);
}

bool GameSession::isEnding()
{
	return sCurrent && !sCurrent->finished && sCurrent->ending;
}

bool GameSession::quitThen(std::function<void()> then, std::function<void()> failed)
{
#ifdef __ANDROID__
	if (AndroidEmulators::isOpen())
	{
		const auto& next = AndroidEmulators::close() ? then : failed;
		if (next)
			next();
		return true;
	}
#endif

	if (!sCurrent || sCurrent->finished)
		return false;

	sCurrent->then = std::move(then);
	sCurrent->failed = std::move(failed);

	if (sCurrent->ending)
		return true; // the game is already on its way out

	sCurrent->ending = true;

	// the popup of a game that is closing: it goes when ES has the focus back (unless another
	// game waits for this one to be gone), or when the game is over, or when it did not quit
	showClosingPopup(sCurrent->data.window, sCurrent->then ? _("CLOSING PREVIOUS GAME...") : _("CLOSING GAME..."));

	// emuKill waits for the game to be gone: not on the UI thread. The end itself is
	// seen by the thread that waits for the process; this one only reports a game that stays.
	std::thread([watch = sCurrent->watch, id = sCurrent->id, window = sCurrent->data.window]
	{
		ApiSystem::getInstance()->emuKill();

		for (int i = 0; i < 100 && !watch->exited; i++)
			std::this_thread::sleep_for(std::chrono::milliseconds(50));

		if (watch->exited)
			return;

		std::lock_guard<std::mutex> lock(watch->mutex);
		if (watch->cancelled)
			return;

		window->postToUiThread([id] { onEndFailed(id); });
	}).detach();

	return true;
}

void GameSession::shutdown(Window* window)
{
	if (!sCurrent)
		return;

	// nothing new starts while ES closes
	sCurrent->then = nullptr;
	sCurrent->failed = nullptr;

	LOG(LogInfo) << "ES is closing with a game running: asking it to quit";
	ApiSystem::getInstance()->emuKill();

	const Uint32 start = SDL_GetTicks();
	while (sCurrent && SDL_GetTicks() - start < SHUTDOWN_WAIT_MS)
	{
		window->processPostedFunctions();
		SDL_Delay(20);
	}

	if (!sCurrent)
		return;

	LOG(LogWarning) << "The game did not quit in time: it is left running";

	{
		std::lock_guard<std::mutex> lock(sCurrent->watch->mutex);
		sCurrent->watch->cancelled = true;
	}

	WindowFocus::setFocusListener(nullptr);
	removeHomeState();
}

#else // WIN32: a game always blocks ES there

bool GameSession::homeModeEnabled() { return false; }
bool GameSession::homeModeFor(FileData*) { return false; }
bool GameSession::canMinimize() { return false; }
bool GameSession::isActive() { return false; }
bool GameSession::isProcessSession() { return false; }
bool GameSession::isRunningGame(FileData*) { return false; }
bool GameSession::start(Data&&, const Utils::Platform::ProcessStartInfo&) { return false; }
bool GameSession::deferReload(Window*, bool, bool, bool) { return false; }
bool GameSession::dropsInputWhileAway(const SDL_Event&) { return false; }
GameSession::HotkeyShortcut GameSession::hotkeyShortcut(const SDL_Event&) { return HotkeyShortcut::None; }
void GameSession::closeGame(Window*) {}
void GameSession::confirmClose(Window*) {}
void GameSession::pollLauncher() {}
bool GameSession::focusGraceActive() { return false; }
bool GameSession::resume() { return false; }
FileData* GameSession::findGame(const std::string&, const std::string&) { return nullptr; }
FileData* GameSession::runningGame() { return nullptr; }
bool GameSession::runningIsApp() { return false; }
std::string GameSession::runningGameName() { return ""; }
bool GameSession::isEnding() { return false; }
bool GameSession::quitThen(std::function<void()>, std::function<void()>) { return false; }
void GameSession::shutdown(Window*) {}

#endif
