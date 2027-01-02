#pragma once
#ifndef ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
#define ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H

#include "SystemsConfig.h"

#include <string>

// The files of the consoles and of the emulators: where they are and what they come back from.
//
// What the consoles and the emulators of stock are is in SystemsConfig.h. They are compiled into the binary (see
// StockConfig.h) and never written on the device. What is added, changed or taken out goes to the folders of the
// drop-ins, which are the ones the screen of the consoles and of the emulators writes:
//
//   config/systems.xml.d/*.xml      read over the consoles of stock
//   config/emulators.xml.d/*.xml    read over the emulators of stock
//
// The folder of the configuration is the one of the app in the storage of the device (retrostation), and
// not the private one of the settings: it is where a file manager gets, and where they are edited. Nothing
// of this is said to the person when it is read (a file that cannot be read is written in the log and left
// out, and the consoles of stock are still there).
//
// The files are read at the start, and again when the lists of games are read again (see
// RomsFolder::refreshConfig), which is what the screen of the consoles and of the emulators asks for after
// saving.
namespace SystemsConfigFiles
{
	// The consoles and the emulators (the ones of stock, with what the drop-ins say over them)
	const SystemsConfig::Config& config();

	// The text that says what they are: it changes when one of the files does, which is what makes
	// es_systems.cfg be written again
	const std::string& version();

	// Forgets what was read: the next one that asks reads the files again
	void reload();

	// The folder of the configuration, and the ones of the drop-ins (they are made when they are not there,
	// with a README.md that says what goes in them)
	std::string folder();
	std::string dropInsPath(bool consoles);

	// Writes an entry in a file of its own in the folder of its drop-ins (`<name>.xml`), which is what makes
	// it count over the one of stock, and reads them all again. It is what the screen of the consoles and of
	// the emulators calls when one is added or changed.
	bool save(const SystemsConfig::Console& console, std::string& error);
	bool save(const SystemsConfig::Emulator& emulator, std::string& error);

	// The emulator that plays a console when nothing else was chosen for a game
	bool setDefaultEmulator(const std::string& console, const std::string& emulator, std::string& error);

	// A console gets another name: it is written with the new one, and the file of the old one goes. When
	// the old one is still there without it (one of stock), a file that says that it is deleted is left
	bool rename(const std::string& from, const SystemsConfig::Console& console, std::string& error);

	// Takes an entry out: the file of the entry is left saying that it is deleted (so it can be brought back
	// by writing it again). All of them ask first, and this is what is done when the answer is yes.
	bool remove(const std::string& name, bool console, std::string& error);
}

#endif // ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
