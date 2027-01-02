#pragma once
#ifndef ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
#define ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H

#include "SystemsConfig.h"

#include <string>

// The files of the consoles and of the emulators (see SystemsConfig.h): where they are, and how they are changed.
//
// They are in the data folder, where a file manager gets, and the screen of the consoles and of the emulators writes the
// same ones. They are read at the start, and again with the lists of games (see Library::read).
namespace SystemsConfigFiles
{
	// The consoles and the emulators: the ones of the catalog, with what the files of the user say over them
	const SystemsConfig::Config& config();

	// Forgets what was read: the next one that asks reads the files again
	void reload();

	// Writes the file of an entry, and reads them all again
	bool save(const SystemsConfig::Console& console, std::string& error);
	bool save(const SystemsConfig::Emulator& emulator, std::string& error);

	// The emulator that plays a console when nothing else was chosen for a game
	bool setDefaultEmulator(const std::string& console, const std::string& emulator, std::string& error);

	// A console gets another name: it is written with the new one, and the old one is taken out
	bool rename(const std::string& from, const SystemsConfig::Console& console, std::string& error);

	// Takes an entry out. One of the user goes away with its file; the file of one of the catalog says that it is deleted
	bool remove(const std::string& name, bool console, std::string& error);
}

#endif // ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
