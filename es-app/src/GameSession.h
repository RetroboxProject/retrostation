#pragma once
#ifndef ES_APP_GAME_SESSION_H
#define ES_APP_GAME_SESSION_H

#include "FileData.h"
#include "utils/Platform.h"

#include <SDL_events.h>
#include <ctime>
#include <functional>
#include <memory>
#include <string>

class Window;

// A game that runs while EmulationStation stays alive behind it ("Home mode", setting
// HomeMode). ES is not blocked by the game: a thread waits for the process and tells the
// UI thread when it is over, and ES can be brought back to the front while the game runs.
//
// What a session keeps is copied, never borrowed: the game is identified by its system's
// name and its path, and looked up again when the session ends, because the lists may be
// rebuilt in between (see deferReload). Everything here runs on the UI thread, except the
// thread that waits for the process, which only posts to the UI thread.
//
// Not available on Windows: homeModeEnabled() is false there.
class GameSession
{
public:
	struct Data
	{
		Data() : window(nullptr), startTime(0) {}

		Window* window;
		std::string systemName;
		std::string path; // of the source game
		LaunchGameOptions options; // saveStateInfo is not used: see saveState
		std::unique_ptr<SaveState> saveState; // private copy of the state the game started from
		std::string p2kConv;
		time_t startTime;
	};

	// The setting is on and this is a session of Retrobox, which can do it
	static bool homeModeEnabled();

	// Whether Home mode is for this game: the option home_mode of games.ini (of the game, of its system or
	// global) leaves it out with 0. It blocks ES then, as every game without Home mode: its window stays
	// black until the game ends, and Home does nothing
	static bool homeModeFor(FileData* game);

	// Whether a game can be left open behind the frontend (Android: with root, or it cannot be known whether it is open)
	static bool canMinimize();

	// The game that is open can be ended from here (without root, the emulators of Android cannot: the next one is just started)
	static bool canClose();

	// A session exists, from the start of the process until its end has been handled. On Android it is also true
	// while the game of an emulator is open, but only with root: the emulators are other apps, and only with root
	// can the frontend see them (see AndroidEmulators). Without it nothing is followed.
	static bool isActive();

	// The session is the one of a process that this app started (Home mode): the launch is not over until it
	// ends, and ES has to stay quiet while it plays. Never true on Android, where the emulator is another app.
	static bool isProcessSession();

	// Whether this is the game of the active session (a game that runs cannot be deleted)
	static bool isRunningGame(FileData* game);

	// Starts the process and registers the session. Returns false when the process could
	// not be started: nothing is registered then and the caller ends the launch itself.
	static bool start(Data&& data, const Utils::Platform::ProcessStartInfo& process);

	// While a session is active the game lists must not be rebuilt: the reload is kept and
	// done when the session ends. Returns true when it was kept.
	static bool deferReload(Window* window, bool deleteCurrentGui, bool doCallExternalTriggers, bool updateGameLists);

	// While ES is not in front of a running game, the presses of its inputs are dropped
	// (releases still go through, so nothing stays held).
	static bool dropsInputWhileAway(const SDL_Event& event);

	// What the hotkey asks for while ES is in front (see GameSession.cpp): a tap of a dedicated hotkey (a
	// button that does nothing else) is Tap, which the caller reads against what is open; Hotkey + A (setting
	// HomeHomeButton) goes Home; Hotkey + B (HomeNowPlayingButton) goes to the Now playing screen. The result
	// is the one the event completes.
	enum class HotkeyShortcut { None, Tap, Home, NowPlaying };
	static HotkeyShortcut hotkeyShortcut(const SDL_Event& event);

	// Asks the running game to quit, from wherever ES is (a no-op without a session)
	static void closeGame(Window* window);

	// Asks whether to close the running game, and closes it on a yes
	static void confirmClose(Window* window);

	// Follows what the launcher publishes in launch.json: when it says the game is ending, the
	// closing popup is up (if ES is in front). Called often; it does its work a few times a second.
	static void pollLauncher();

	// ES just got the focus back without being asked to, and waits to see whether the game is going away:
	// the window stays black meanwhile
	static bool focusGraceActive();

	// Brings the game back to the front, with the command of the setting HomeResumeCommand
	static bool resume();

	// The game of the active session in the lists as they are now (null if it is gone)
	static FileData* findGame(const std::string& systemName, const std::string& path);

	// The game of the active session, in the lists as they are now (null without a session or if it is gone)
	static FileData* runningGame();

	// Its name for messages; empty without a session
	static std::string runningGameName();

	// The game is being asked to quit (see quitThen)
	static bool isEnding();

	// Asks the running game to quit, without blocking the UI thread, and calls `then` on it
	// once the game is over and its end has been handled (lists rebuilt included). If the
	// game does not quit, `then` is dropped and `failed` is called instead. While it is
	// ending, another call only replaces what comes next. False without a session.
	static bool quitThen(std::function<void()> then, std::function<void()> failed);

	// ES is closing: ends the game, waits a little for the session to finish and, if it
	// does not, leaves it alone (nothing will touch the window afterwards)
	static void shutdown(Window* window);
};

#endif // ES_APP_GAME_SESSION_H
