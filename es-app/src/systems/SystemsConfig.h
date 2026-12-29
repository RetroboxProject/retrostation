#pragma once
#ifndef ES_APP_SYSTEMS_SYSTEMS_CONFIG_H
#define ES_APP_SYSTEMS_SYSTEMS_CONFIG_H

#include <map>
#include <string>
#include <vector>

// The consoles and the emulators of the frontend, as the files of the configuration say.
//
//   config/systems.yml    one tree for each console, with the name of its folder in Batocera as the
//                         key (snes, megadrive, psx...): the pretty name, the manufacturer, the year,
//                         the type, the extensions of its games and the emulators that play it, with
//                         the operational name of each one (the key of its tree in emulators.yml)
//   config/emulators.yml  one tree for each emulator, with what is needed to start it on Android:
//                         the package and the activity, how the game is given to it, and the extras
//
// Both have a folder of drop-ins beside them (systems.yml.d, consoles.yml.d, emulators.yml.d): every
// .yml there is read over the base file, and the tree of a console or of an emulator that is in both
// is the one of the drop-in, whole. Between two drop-ins that write the same tree, the one with the
// name that comes first in alphabetical order is the one that counts (00-mine.yml wins over z.yml).
//
// This reads the files and hands out the result; where the files are is SystemsConfigFiles (it is the
// only part that needs to know about the app).
namespace SystemsConfig
{
	// A core of an emulator, as a console lists them
	struct EmulatorChoice
	{
		std::string emulator;               // the operational name (the key in emulators.yml)
		std::vector<std::string> cores;     // in the order of the file: the first one is the one to use
		std::string defaultCore;            // empty when the emulator is used without a core
		bool isDefault = false;             // the one of the console
	};

	struct Console
	{
		std::string name;                   // the key: the name of its folder (snes, psx...)
		std::string fullName;               // "Super Nintendo Entertainment System"
		std::string manufacturer;
		std::string type;                   // console, portable, computer, arcade
		std::string platform;               // for the scrapers (the name of the system when empty)
		std::string theme;                  // (the name of the system when empty)
		std::string group;                  // the systems that are shown together
		int release = 0;

		std::vector<std::string> extensions; // with the point, in lower case
		std::vector<EmulatorChoice> emulators;

		const EmulatorChoice* find(const std::string& emulator) const;

		// The emulator it uses by default: the one of the file, or the first one
		const EmulatorChoice* preferred() const;
	};

	struct Extra
	{
		enum class Kind { Text, Boolean, TextArray };

		std::string key;
		std::string value;
		Kind kind = Kind::Text;
	};

	// One of the ways an emulator is started (it can have several: the build of the store, the 32 bit
	// one...; the first one whose app is installed is the one that starts)
	struct Launch
	{
		std::string package;
		std::string activity;               // (as it is written in the manifest: ".MainActivity" is fine)
		std::string action;
		std::vector<std::string> categories;
		std::string data;                   // what goes with -d, with its placeholders (%ROMURI%...)
		std::string game;                   // path, uri, title_id or none: how the game is handed over
		std::vector<Extra> extras;
		std::vector<std::string> flags;     // clear_task, clear_top, single_top, new_task
	};

	struct Emulator
	{
		std::string name;                   // the operational name: the key (libretro, ppsspp...)
		std::string label;                  // what is shown ("RetroArch"), the name when empty
		std::vector<Launch> launches;

		// The libretro core with the name of its Android build (mupen64plus_next is
		// mupen64plus_next_gles3 there), and the same for one type of system
		std::vector<std::string> renameCores;
		std::vector<std::string> renameTypes; // empty: for any type of system
		std::vector<std::string> renameFiles;

		// What is taken out of the launch when the emulator stays open behind the frontend (with root,
		// it is resumed instead of started again): RetroArch closes itself on losing the focus, which is
		// what ends a game without root
		std::vector<std::string> behindExtras;

		// An emulator that another one plays, with this core (mame is RetroArch with the core mame)
		std::string aliasOf;
		std::string aliasCore;

		std::string coreFile(const std::string& core, const std::string& type) const;
	};

	struct Config
	{
		std::vector<Console> consoles;
		std::vector<Emulator> emulators;

		// What was wrong in the files but did not stop them from being read (a console that names an emulator
		// that is not there, a file of a drop-in that is not there...): it is written in the log
		std::vector<std::string> warnings;

		const Console* findConsole(const std::string& name) const;
		const Emulator* findEmulator(const std::string& name) const;

		// The emulator that starts it, following the aliases; nullptr when it does not exist
		const Emulator* resolve(const std::string& name) const;

		// Whether the emulator can be started here at all (it exists, and it has a way to be started)
		bool supports(const std::string& name) const;
	};

	// A file of the configuration. They are applied in this order: the family (the ones of stock, 0, before
	// the ones of the folder of the configuration, 1), then the base file before its drop-ins, and between
	// the drop-ins the one that comes last in `name` is the one that applies first (so that the one that
	// comes first in alphabetical order is the one that wins).
	struct Layer
	{
		std::string path;    // for the log and the errors
		std::string text;
		int family = 0;      // 0: of stock (what the app brings, it never wins); 1: the files of the folder
		bool dropIn = false;
		std::string name;    // the name of the file, to tell the drop-ins apart
	};

	// Reads the consoles and the emulators. `error` is kept for what stops the reading altogether (today,
	// nothing does); a file that cannot be read is left out with a warning, and so is a console or an
	// emulator that names something that is not there
	bool load(const std::vector<Layer>& consoleLayers, const std::vector<Layer>& emulatorLayers, Config& out, std::string& error);

	// The command that starts one of the launches, for the Kotlin side (see IntentLauncher): the
	// placeholders are left as they are (%ROM%, %ROMURI%, %COREFILE%, %CORE%, %SYSTEM%, %TITLEID%).
	// With `keepBehind` the extras that make the emulator close itself when it loses the focus are left
	// out (with root it stays open behind the frontend, and it is resumed instead of started again).
	std::string command(const Emulator& emulator, const Launch& launch, bool keepBehind);

	// Changes when any of the files does (it is what makes es_systems.cfg be made again)
	std::string version(const Config& config);
}

#endif // ES_APP_SYSTEMS_SYSTEMS_CONFIG_H
