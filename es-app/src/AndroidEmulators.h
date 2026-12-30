#pragma once
#ifndef ES_APP_ANDROID_EMULATORS_H
#define ES_APP_ANDROID_EMULATORS_H

#ifdef __ANDROID__

#include <string>

class FileData;
class SystemData;

// Starts the games with the emulators of Android.
//
// The systems say which emulator plays them with its operational name (libretro, ppsspp, dolphin...),
// and config/emulators.xml says how each of those is started on Android: the commands, and the emulators
// that Android has no app for (those are left out of the list of emulators of the system, so they are
// never offered). Nothing runs inside this app: the emulator is started and forgotten, and Android
// brings the frontend back when it is closed.
//
// Which one plays a console, and which one plays one of its games, is chosen in the frontend as it always
// was (the settings of the system and the gamelist of the game): what is done here is start the one that
// the game says, and use the default of its system when it says none.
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

	// Changes when the files of the configuration do (the list of systems that is generated depends on them)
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
	// If the emulators are seen (see canSee) the game is over when its emulator is not open. If not, when the usage access says that the
	// emulator closed, or here if there is none.
	void onForeground();

	// At the start of this app, once the games are loaded: a game that was open when it ended (the emulator is
	// another app and goes on) is open again, and the time that the emulator was in front meanwhile is added.
	// Only with the usage access or if the emulators are seen. It is also where root is asked for, if the mode is on.
	void restore();

	// Asks the system now and then while a game is open (with the usage access), so the end of the emulator
	// is noticed while the frontend is in front. Called by the main loop.
	void update();

	// The processes of the emulators are seen (see update): with root, or with the permission that adb gives (see
	// RunningApps.kt). It is what makes an emulator something the frontend can follow. Otherwise it starts the game and
	// forgets it: nothing marks a game as open and there is no Now playing.
	bool canSee();

	// The root mode is on (the setting AndroidRootMode) and root was given: an emulator can be ended for good. Without it the
	// next game is just started (the system may ignore a request to end another app, so the process stays).
	// Root is asked for the first time this is called with the mode on (the root manager asks the user).
	bool canClose();

	// The mode was switched: root is asked again
	void rootModeChanged();

	// If the emulators are seen: the game that was started has an emulator with a process (the same game, whichever it is, and
	// which: the name of its system and its path). If not, nothing is open as far as the frontend knows.
	bool isRunning(FileData* game);
	bool isOpen();
	bool current(std::string& systemName, std::string& path);

	// Brings the emulator of the open game to the front. If it cannot be done the game is over, and it is false
	bool resume();

	// Ends the emulator of the open game (what was played is added first). With root it is gone when this returns, or it is false
	// and the game is still open; without it the system is asked to, and it may not do it. False too when no game is open.
	bool close();

	// The screen of Android about the emulator of the open game, where the user can force it to stop
	void openInfo();
}

#endif // __ANDROID__

#endif // ES_APP_ANDROID_EMULATORS_H
