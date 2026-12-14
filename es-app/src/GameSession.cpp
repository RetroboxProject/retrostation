#include "GameSession.h"

#include "views/ViewController.h"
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

	void onFocusChanged(bool focused)
	{
		if (!sCurrent || sCurrent->finished)
			return;

		writeHomeState(focused);

		// the game waits while ES is in front (the command reads what was just written)
		runRetroboxCommand(Settings::getInstance()->getString("HomePauseCommand"));

		Window* window = sCurrent->data.window;
		if (focused)
		{
			window->reactivateGui();
			sGuiSuspended = false;

			// a game that is minimized is looked at in the Game tab
			if (ViewController::hasInstance() && !sCurrent->ending && !sLauncherEnding)
				ViewController::get()->goToTab(TAB_GAME);

			// the focus loss took the closing popup down: if the game is still on its way out (it
			// quit by itself, or something else closed it, with the game in front and not ES) it
			// is up again, as it would be had ES closed the game
			sClosingPopup = false;
			if (sCurrent->ending || sLauncherEnding)
				showClosingPopup(window, sCurrent->then ? _("CLOSING PREVIOUS GAME...") : _("CLOSING GAME..."));
		}
		else
		{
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

bool GameSession::isSupportedSession()
{
	// retrobox-system-settings' sessions export it: they are the ones where a window can be
	// brought to the front (wmctrl on Openbox, wlrctl on labwc)
	const char* session = getenv("RETROBOX_SESSION");
	return session != nullptr && (strcmp(session, "labwc") == 0 || strcmp(session, "openbox") == 0);
}

bool GameSession::homeModeEnabled()
{
	return isSupportedSession() && Settings::getInstance()->getBool("HomeMode");
}

bool GameSession::isActive()
{
	return sCurrent != nullptr;
}

bool GameSession::isRunningGame(FileData* game)
{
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

struct HotkeyChord
{
	bool hotkey = false;
	bool armed = false;
};

// Hotkey + the button named by a setting; chords is the state of that one shortcut
static bool isHotkeyChord(const SDL_Event& event, const char* setting, std::map<SDL_JoystickID, HotkeyChord>& chords)
{

	if (event.type == SDL_JOYDEVICEREMOVED)
	{
		chords.erase(event.jdevice.which);
		return false;
	}

	if (event.type != SDL_JOYBUTTONDOWN && event.type != SDL_JOYBUTTONUP)
		return false;

	if (!sCurrent)
	{
		chords.clear();
		return false;
	}

	const SDL_JoystickID which = event.jbutton.which;
	InputConfig* config = InputManager::getInstance()->getInputConfigByDevice(which);
	if (config == nullptr)
		return false;

	const bool pressed = event.jbutton.state == SDL_PRESSED;
	const Input input = Input(which, TYPE_BUTTON, event.jbutton.button, pressed, false);
	HotkeyChord& chord = chords[which];

	if (config->isMappedTo("hotkey", input))
	{
		chord.hotkey = pressed;
		if (!pressed)
			chord.armed = false;

		return false;
	}

	const std::string button = Settings::getInstance()->getString(setting);
	if (button.empty() || !config->isMappedTo(button, input))
	{
		// anything else pressed in between is another shortcut
		if (pressed)
			chord.armed = false;

		return false;
	}

	if (pressed)
	{
		chord.armed = chord.hotkey;
		return false;
	}

	// The button is let go: the chord is complete if the hotkey is still held. Acting on
	// the release, not the press, keeps the game from seeing the press go by as it gets
	// the focus back: with the hotkey still held in the game it would take that press for a
	// shortcut of its own (Hotkey+B is the one that comes back here), and the two would trade places.
	const bool complete = chord.armed && chord.hotkey;
	chord.armed = false;

	if (complete)
		LOG(LogInfo) << "Hotkey + " << setting << " (" << button << "), ES in front: " << WindowFocus::hasFocus();

	return complete && WindowFocus::hasFocus();
}

bool GameSession::isResumeChord(const SDL_Event& event)
{
	static std::map<SDL_JoystickID, HotkeyChord> chords;
	return isHotkeyChord(event, "HomeResumeButton", chords);
}

bool GameSession::isCloseChord(const SDL_Event& event)
{
	static std::map<SDL_JoystickID, HotkeyChord> chords;
	return isHotkeyChord(event, "HomeCloseButton", chords);
}

void GameSession::pollLauncher()
{
	if (!sCurrent || sCurrent->finished || sLauncherEnding)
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

void GameSession::closeGame()
{
	if (!sCurrent || sCurrent->finished)
		return;

	LOG(LogInfo) << "Closing the running game";
	quitThen(nullptr, nullptr);
}

void GameSession::confirmClose(Window* window)
{
	static bool asking = false;

	if (!sCurrent || sCurrent->finished || sCurrent->ending)
		return;

	// pressed again with the question up
	if (asking && dynamic_cast<GuiMsgBox*>(window->peekGui()) != nullptr)
		return;

	asking = true;
	window->pushGui(new GuiMsgBox(window, _("CLOSE THE RUNNING GAME?") + "\r\n" + runningGameName(),
		_("YES"), [] { asking = false; closeGame(); },
		_("NO"), [] { asking = false; }));
}

void GameSession::resume()
{
	static Uint32 last = 0;

	if (!sCurrent)
		return;

	const Uint32 now = SDL_GetTicks();
	if (last != 0 && now - last < 1000)
		return;

	last = now;

	LOG(LogInfo) << "Bringing the running game back";
	runRetroboxCommand(Settings::getInstance()->getString("HomeResumeCommand"));
}

FileData* GameSession::findGame(const std::string& systemName, const std::string& path)
{
	return resolveGame(systemName, path);
}

FileData* GameSession::runningGame()
{
	if (!sCurrent)
		return nullptr;

	return resolveGame(sCurrent->data.systemName, sCurrent->data.path);
}

std::string GameSession::runningGameName()
{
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

bool GameSession::isSupportedSession() { return false; }
bool GameSession::homeModeEnabled() { return false; }
bool GameSession::isActive() { return false; }
bool GameSession::isRunningGame(FileData*) { return false; }
bool GameSession::start(Data&&, const Utils::Platform::ProcessStartInfo&) { return false; }
bool GameSession::deferReload(Window*, bool, bool, bool) { return false; }
bool GameSession::dropsInputWhileAway(const SDL_Event&) { return false; }
bool GameSession::isResumeChord(const SDL_Event&) { return false; }
bool GameSession::isCloseChord(const SDL_Event&) { return false; }
void GameSession::closeGame() {}
void GameSession::confirmClose(Window*) {}
void GameSession::pollLauncher() {}
void GameSession::resume() {}
FileData* GameSession::findGame(const std::string&, const std::string&) { return nullptr; }
FileData* GameSession::runningGame() { return nullptr; }
std::string GameSession::runningGameName() { return ""; }
bool GameSession::isEnding() { return false; }
bool GameSession::quitThen(std::function<void()>, std::function<void()>) { return false; }
void GameSession::shutdown(Window*) {}

#endif
