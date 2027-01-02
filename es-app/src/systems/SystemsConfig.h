#pragma once
#ifndef ES_APP_SYSTEMS_SYSTEMS_CONFIG_H
#define ES_APP_SYSTEMS_SYSTEMS_CONFIG_H

#include <map>
#include <string>
#include <vector>

// The consoles and the emulators of the frontend, as the files of the configuration say.
//
//   resources/systems_db.xml  what each console is (its name, its maker, its extensions...): it is written from
//                             retrobox-core, where that is said once for the desktop and for Android
//   config/systems.xml        the consoles of Android: who plays them, and the fields that are different here
//   config/emulators.xml      one entry for each emulator, with the command that starts it on Android
//
// There is no emulator and core: an emulator is one thing, and the libretro cores are one emulator each,
// with the name the core has (`<core>_libretro`). They need no entry, as all of them are started alike.
//
// The last two have a folder of drop-ins beside them (systems.xml.d, emulators.xml.d). A console is joined by its
// fields: a file only has the ones that it changes. An emulator is the whole entry of the file that counts.
// Between two drop-ins that write the same, the one whose name comes first in alphabetical order is the one that
// counts (00-mine.xml wins over z.xml). <deleted>true</deleted> takes an entry out.
//
// This reads the files and hands out the result; where they are is SystemsConfigFiles (it is the only part
// that needs to know about the app).
namespace SystemsConfig
{
	struct Emulator
	{
		std::string name;            // the operational name (snes9x_libretro, dolphin, ppsspp...)
		std::string label;           // what is shown ("RetroArch (snes9x)"), the name when empty

		// What %CORE% is replaced with in the command (the name of a core of RetroArch, for one)
		std::string core;

		// What starts it, with the words of `am start`: %ROM% (the path of the game), %ROMURI% (its address
		// as a content:// of the frontend), %TITLEID% (the ID of an installed game of PS Vita) and %SYSTEM%
		// (the folder of the console) are replaced when a game is started. Several commands separated by
		// ";;" are tried in order.
		std::string command;

		// The command of <libretro>: the one of an emulator that has a core and no command of its own
		std::string sharedCommand;

		// The commands that are tried in order, each one whole
		std::vector<std::string> alternatives() const;
	};

	struct Console
	{
		std::string name;            // the key: the name of its folder (snes, psx...)
		std::string fullName;        // "Super Nintendo Entertainment System"
		std::string manufacturer;
		std::string type;            // console, portable, computer, arcade
		std::string platform;        // for the scrapers (the name of the system when empty)
		std::string theme;           // (the name of the system when empty)
		std::string group;           // the systems that are shown together
		int release = 0;

		std::vector<std::string> extensions; // with the point, in lower case

		// Who plays it, in the order they are offered, and the one that is used when nothing was chosen
		// (the first one when it is empty)
		std::vector<std::string> emulators;
		std::string defaultEmulator;

		const std::string& preferred() const { return defaultEmulator.empty() ? emulators.front() : defaultEmulator; }
	};

	// Where an app is installed from, and updated (see EmulatorUpdate)
	struct Apk
	{
		std::string package;
		std::string name; // what is shown
		std::string abi;  // the devices it is for, as Android calls them (all of them when empty)
		std::string url;
	};

	struct Config
	{
		std::vector<Console> consoles;
		std::vector<Emulator> emulators;
		std::vector<std::string> types; // the ones a console can be (<types> of systems.xml)
		std::map<std::string, Apk> apks; // by their package

		// What was wrong in the files but did not stop them from being read (an entry without a name, a
		// console that names an emulator that is not there...): it is written in the log
		std::vector<std::string> warnings;

		const Console* findConsole(const std::string& name) const;
		const Emulator* findEmulator(const std::string& name) const;

		// Whether the emulator exists and can be started here at all
		bool supports(const std::string& name) const;
	};

	enum Family
	{
		BASE = -1, // the consoles of retrobox-core (resources/systems_db.xml): all that is not about Android
		STOCK = 0, // what the app brings
		DROPIN = 1 // the ones of the folder of the configuration
	};

	// A file of the configuration. They are applied in this order: the family, and between the ones of a family the one that comes
	// last in `name` is the one that applies first (so that the one that comes first in alphabetical order
	// is the one that wins).
	struct Layer
	{
		std::string path;    // for the log and the errors
		std::string text;
		int family = STOCK;
		std::string name;    // the name of the file, to tell the drop-ins apart
	};

	// Reads the consoles and the emulators. `error` is kept for what stops the reading altogether (today,
	// nothing does); a file that cannot be read is left out with a warning, and so is a console or an
	// emulator that names something that is not there
	bool load(const std::vector<Layer>& consoleLayers, const std::vector<Layer>& emulatorLayers, Config& out, std::string& error);

	// The text of one entry, to be written in a drop-in (it is what the screen of the consoles and of the
	// emulators saves when one is added or changed)
	// (of a console, only what is different from `base`, which is what it is without that drop-in: the rest goes on
	// following it)
	std::string toXml(const Console& console, const Console& base = Console());
	std::string toXml(const Emulator& emulator);

	// An entry that is taken out: it keeps its name, and says so
	std::string deleted(const std::string& name, bool console);

	// Changes when any of the entries does (it is what makes es_systems.cfg be made again)
	std::string version(const Config& config);
}

#endif // ES_APP_SYSTEMS_SYSTEMS_CONFIG_H
