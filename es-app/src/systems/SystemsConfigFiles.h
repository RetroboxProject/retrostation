#pragma once
#ifndef ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
#define ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H

#include "SystemsConfig.h"

#include <string>

// The files of the consoles and of the emulators: where they are, what they say, and how they come back.
//
// They live in config/, in the folder of the app in the storage of the device ("retrostation/config", the one of
// Paths::getFrontendPath): systems.yml
// (or consoles.yml) and emulators.yml, each one with a folder of drop-ins beside it (systems.yml.d,
// consoles.yml.d, emulators.yml.d) where the changes of your own go.
//
// The two base files are written by the app from the ones of stock, which are compiled into the binary
// (config/systems.yml and config/emulators.yml of the repository, see StockConfig.h): at the start when
// they are not there (a new installation, or a file that was deleted), when the one that is there is of an
// older stock (the app was updated), and when what is there does not give a single console or a single
// emulator (the file was left empty, or half written). Nothing of this is told to the person: it is done,
// and it is written in the log. The drop-ins are never touched.
//
// When even that fails (the folder cannot be written), the ones of stock are used as they are, in memory,
// so the frontend always has its consoles.
//
// The files are read at the start, and again when the lists of games are read again (see
// RomsFolder::refreshConfig): an edit, an addition or a deletion applies there, as an edit of
// es_systems.cfg does on the desktop.
namespace SystemsConfigFiles
{
	// The consoles and the emulators (an empty list only when nothing can be read at all)
	const SystemsConfig::Config& config();

	// The text that says what the files say: it changes when one of them does, which is what makes
	// es_systems.cfg be written again
	const std::string& version();

	// Forgets what was read: the next one that asks reads the files again, and writes the ones of stock that
	// are not there
	void reload();
}

#endif // ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
