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

	// When the default of a system (the one retrobox says) is not available on Android: the one to use
	// instead, if the catalog says it. False when it does not.
	bool preferred(const std::string& system, std::string& emulator, std::string& core);

	// Changes when the catalog does (the generated list of systems depends on it)
	std::string version();

	// Starts the game. On false, error says why in words for the person.
	bool launch(FileData* game, std::string& error);
}

#endif // __ANDROID__

#endif // ES_APP_ANDROID_EMULATORS_H
