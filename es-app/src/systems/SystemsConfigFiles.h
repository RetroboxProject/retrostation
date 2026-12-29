#pragma once
#ifndef ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
#define ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H

#include "SystemsConfig.h"

#include <string>
#include <vector>

// Where the files of the consoles and of the emulators are, and what they say.
//
// The ones that ship with the app are in its resources (config/systems.yml, config/emulators.yml and
// their folders of drop-ins: systems.yml.d, consoles.yml.d, emulators.yml.d). The ones of the user go
// in a folder with the same shape in the configuration folder (".emulationstation/config"), and they
// are read over the ones of the app: a drop-in of the user wins over a drop-in of the app, and both
// over the base file.
//
// They are read once (at the start, and again when something asks for `reload`), and what is wrong with
// them is written in the log: a console that names an emulator that is not there is left out, but the
// rest is used.
namespace SystemsConfigFiles
{
	// The consoles and the emulators (an empty list when the files cannot be read)
	const SystemsConfig::Config& config();

	// The text that says what the files say: it changes when one of them does, which is what makes
	// es_systems.cfg be written again
	const std::string& version();

	// The files that were read, in the order in which they applied (the base one first, then the drop-ins,
	// the ones of the app before the ones of the user)
	const std::vector<std::string>& files();

	// Forgets what was read: the next `config` reads the files again
	void reload();
}

#endif // ES_APP_SYSTEMS_SYSTEMS_CONFIG_FILES_H
