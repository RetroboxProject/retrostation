#pragma once
#ifndef ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
#define ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H

#include "SystemsConfig.h"

#include <string>

// The files of the consoles and of the emulators: where they are and what they come back from.
//
// They are XML, as the systems of the desktop are (es_systems.cfg):
//
//   config/systems.xml    one entry for each console
//   config/emulators.xml  one entry for each emulator, with the command that starts it
//
// The two of stock are compiled into the binary (config/systems.xml and config/emulators.xml of the
// repository, see StockConfig.h) and they are never written on the device: they are the default, and the
// app works with them as they are. What is added, changed or taken out goes to the folders of the
// drop-ins, which are the ones the screen of the consoles and of the emulators writes:
//
//   config/systems.xml.d/*.xml      read over the consoles of stock
//   config/emulators.xml.d/*.xml    read over the emulators of stock
//
// Every .xml of a folder of those is read over what is before it, and the entry of a drop-in that has the
// same <name> is the one that counts, whole. Between two drop-ins that write the same entry, the one whose
// file name comes first in alphabetical order is the one that counts. An entry with <deleted>true</deleted>
// takes out the one of stock that has its name; writing it again with its fields brings it back.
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

	// Takes an entry out: the file of the entry is left saying that it is deleted (so it can be brought back
	// by writing it again). All of them ask first, and this is what is done when the answer is yes.
	bool remove(const std::string& name, bool console, std::string& error);

	// Whether the entry is one of the ones that come with the app (the ones that can only be taken out, not
	// renamed: the name of one of stock is the folder of its games)
	bool isStock(const std::string& name, bool console);
}

#endif // ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
