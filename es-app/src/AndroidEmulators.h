#pragma once
#ifndef ES_APP_ANDROID_EMULATORS_H
#define ES_APP_ANDROID_EMULATORS_H

#ifdef __ANDROID__

#include <string>

class FileData;
class SystemData;

// Starts the games with the emulators of Android.
//
// The systems say which emulator plays them with the names of retrobox-core (libretro, ppsspp, dolphin...).
// resources/android_emulators.xml says how each of those is started on Android: the intents, and which
// emulators there is no Android version of (those are left out of the list of emulators of the system).
// Nothing runs inside this app: the emulator is started and forgotten, and Android brings the frontend
// back when it is closed.
namespace AndroidEmulators
{
	// The command of the systems (es_systems.cfg) that is started by launch(): what is written there is
	// only the mark, the emulator and the core of the game are the ones that decide
	const char* command();
	bool isCommand(const std::string& launchCommand);

	// Does Android have a way to start this emulator? (core: the one of the system, hardware: what the system is)
	bool supports(const std::string& emulator, const std::string& core);

	// How it is called (its name when it is not in the catalog)
	std::string label(const std::string& emulator);

	// When the default of a system (the one retrobox says) is not available on Android: the one to use
	// instead, if the catalog says it, and the extensions of its games if they are others. False when it does not.
	bool preferred(const std::string& system, std::string& emulator, std::string& core, std::string& extension);

	// Changes when the catalog does (the generated list of systems depends on it)
	std::string version();

	// Starts the game. On false, error says why in words for the person.
	// The game is open from then on (isRunning) until the emulator is closed, or another game is started.
	bool launch(FileData* game, std::string& error);

	// This app went behind another (the emulator, if a game was started and none went before)
	void onBackground();

	// This app is in front again. What happens to the time played depends on the usage access (see
	// UsageAccess.kt):
	//  - With it, the emulator's own time in front is read from the system and added to the time played of the
	//    game (and sent to RomM), now and each time this is called; the game stays open until the system says
	//    that the emulator closed. A session under 10 seconds in front is a launch that did not work.
	//  - Without it, the time away from this app is what counts (also from 10 seconds).
	// With root (see canClose) the game is over when its emulator is not open. Without it, when the usage access says that the
	// emulator closed, or here if there is none.
	void onForeground();

	// At the start of this app, once the games are loaded: a game that was open when it ended (the emulator is
	// another app and goes on) is open again, and the time that the emulator was in front meanwhile is added.
	// Only with the usage access or the root mode. It is also where root is asked for, if the mode is on.
	void restore();

	// Asks the system now and then while a game is open (with the usage access), so the end of the emulator
	// is noticed while the frontend is in front. Called by the main loop.
	void update();

	// The root mode is on (the setting AndroidRootMode) and root was given. It is what makes an emulator something
	// the frontend can follow: its process is seen (see update) and it can be ended for good. Otherwise the frontend
	// starts the game and forgets it: nothing marks a game as open, there is no Now playing, and the next game is
	// just started (the system ignores a request to end another app, so the process stays).
	// Root is asked for the first time this is called with the mode on (the root manager asks the user).
	bool canClose();

	// The mode was switched: root is asked again
	void rootModeChanged();

	// With root: the game that was started has an emulator with a process (the same game, whichever it is, and which:
	// the name of its system and its path). Without root nothing is open as far as the frontend knows.
	bool isRunning(FileData* game);
	bool isOpen();
	bool current(std::string& systemName, std::string& path);

	// Brings the emulator of the open game to the front. If it cannot be done the game is over, and it is false
	bool resume();

	// Ends the emulator of the open game (what was played is added first). With root it is gone when this returns, or it is false
	// and the game is still open; without it the system is asked to, and it may not do it. False too when no game is open.
	bool close();
}

#endif // __ANDROID__

#endif // ES_APP_ANDROID_EMULATORS_H
