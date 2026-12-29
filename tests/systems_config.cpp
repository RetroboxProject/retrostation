// What config/systems.yml, config/emulators.yml and their .d folders are read as.
//
//   g++ -std=c++17 -o systems_config tests/systems_config.cpp
//       es-app/src/systems/Yaml.cpp es-app/src/systems/SystemsConfig.cpp
//   ./systems_config config
//
// The second argument is the config folder of the repository (it is where the files that ship with the
// app are), and the test reads them as they are: a console added without its emulator, or a file that
// cannot be read, is a failure here as it would be a line in the log of the app.

#include "../es-app/src/systems/SystemsConfig.h"
#include "../es-app/src/systems/Yaml.h"

#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace
{
	int sFailed = 0;
	int sChecked = 0;

	void check(bool condition, const std::string& what)
	{
		sChecked++;

		if (!condition)
		{
			sFailed++;
			std::cerr << "FAILED: " << what << std::endl;
		}
	}

	std::string readFile(const std::string& path)
	{
		std::ifstream stream(path, std::ios::in | std::ios::binary);
		std::stringstream content;
		content << stream.rdbuf();
		return content.str();
	}

	SystemsConfig::Layer layer(const std::string& name, const std::string& text, int family = 0, bool dropIn = true)
	{
		SystemsConfig::Layer made;
		made.path = name;
		made.text = text;
		made.family = family;
		made.dropIn = dropIn;
		made.name = name;
		return made;
	}

	const char* const BASE = R"(
nes:
  name: Nintendo Entertainment System
  manufacturer: Nintendo
  release: 1983
  type: console
  extensions: .nes .unf .zip
  default: libretro
  emulators:
    libretro:
      default: fceumm
      cores: fceumm mesen
snes:
  name: Super Nintendo
  manufacturer: Nintendo
  release: 1990
  type: console
  extensions: .smc .sfc
  emulators:
    libretro:
      default: snes9x
      cores: snes9x
)";

	const char* const EMULATORS = R"(
libretro:
  label: RetroArch
  game: path
  launches:
    - package: com.retroarch.aarch64
      activity: com.retroarch.browser.retroactivity.RetroActivityFuture
      flags: clear_task clear_top
      extras:
        ROM: "%ROM%"
        QUITFOCUS: true
        LIBRETRO: /data/data/com.retroarch.aarch64/cores/%COREFILE%_libretro_android.so
  behind:
    drop_extras: QUITFOCUS
  rename:
    mupen64plus_next: mupen64plus_next_gles3
ppsspp:
  label: PPSSPP
  game: uri
  launches:
    - package: org.ppsspp.ppsspp
      activity: .PpssppActivity
      action: android.intent.action.VIEW
      categories: android.intent.category.DEFAULT
      data: "%ROMURI%"
vita3k:
  label: Vita3K
  game: title_id
  launches:
    - package: org.vita3k.emulator
      activity: .Emulator
      extras:
        AppStartParameters:
          type: string_array
          value: -r,%TITLEID%
mame:
  label: MAME
  alias_of: libretro
  core: mame
)";

	void testYaml()
	{
		Yaml::Node root;
		std::string error;

		// (the sequences of mappings, the quotes, the comments and the empty trees of the real files)
		const std::string text = R"(
# a comment
one:
  two: value
  list:
    - a
    - b
  trees:
    - package: x
      flags: clear_task clear_top
      extras:
        ROM: "%ROM%"
        QUITFOCUS: true
    - package: y
      extras:
        AppStartParameters:
          type: string_array
          value: -r,%TITLEID%
  empty:
  nothing: []
  quoted: "a: b # not a comment"
)";

		check(Yaml::parse(text, root, error), "the text of the test is read: " + error);

		const Yaml::Node* one = root.get("one");
		check(one != nullptr && one->isMapping(), "one is a mapping");
		check(one->get("two") != nullptr && one->get("two")->asString() == "value", "a scalar is read");
		check(one->get("list")->isSequence() && one->get("list")->items.size() == 2, "a sequence is read");

		const Yaml::Node* trees = one->get("trees");
		check(trees != nullptr && trees->isSequence() && trees->items.size() == 2, "the items that are mappings are read");
		check(trees->items[0].get("package")->asString() == "x", "the first key of an item is read");
		check(trees->items[0].get("flags")->asList().size() == 2, "the words of a scalar are a list");
		check(trees->items[0].get("extras")->get("QUITFOCUS")->asBool(), "a boolean is read");
		check(trees->items[1].get("extras")->get("AppStartParameters")->get("type")->asString() == "string_array", "a nested mapping inside an item is read");
		check(one->get("quoted")->asString() == "a: b # not a comment", "a quoted scalar keeps its colons and hashes");
		check(one->get("empty")->isNull(), "a key with nothing after it is null");
		check(one->get("nothing")->isSequence() && one->get("nothing")->items.empty(), "[] is an empty sequence");

		Yaml::Node tabs;
		check(!Yaml::parse("one:\n\ttwo: x\n", tabs, error), "a tab indents nothing");
		check(!Yaml::parse("one: [a, b]\n", tabs, error), "the flow style is not read");
		check(!Yaml::parse("one: \"open\n", tabs, error), "an open quote is not read");
	}

	void testConfig()
	{
		std::vector<SystemsConfig::Layer> consoles = { layer("systems.yml", BASE, 0, false) };
		std::vector<SystemsConfig::Layer> emulators = { layer("emulators.yml", EMULATORS, 0, false) };

		SystemsConfig::Config config;
		std::string error;
		check(SystemsConfig::load(consoles, emulators, config, error), "the configuration of the test is read: " + error);
		check(config.warnings.empty(), "nothing is wrong with the configuration of the test");
		check(config.consoles.size() == 2, "the two consoles are there");

		const SystemsConfig::Console* nes = config.findConsole("nes");
		check(nes != nullptr, "nes is there");
		check(nes->fullName == "Nintendo Entertainment System", "the pretty name is read");
		check(nes->release == 1983, "the year is read");
		check(nes->extensions.size() == 3 && nes->extensions[0] == ".nes", "the extensions are read");
		check(nes->preferred() != nullptr && nes->preferred()->emulator == "libretro", "the default emulator is read");
		check(nes->preferred()->defaultCore == "fceumm", "the default core is read");
		check(nes->preferred()->cores.size() == 2, "the cores are read");

		// (a console that is not the default one is the first of the ones that can be started)
		check(config.findConsole("snes")->preferred()->emulator == "libretro", "without a default, the first emulator is the one");

		const SystemsConfig::Emulator* libretro = config.findEmulator("libretro");
		check(libretro != nullptr && libretro->label == "RetroArch", "the emulator is read");
		check(libretro->launches.size() == 1, "its launch is read");
		check(libretro->coreFile("mupen64plus_next", "console") == "mupen64plus_next_gles3", "the name of the core on Android is read");
		check(libretro->coreFile("snes9x", "console") == "snes9x", "a core whose name is the same is left as it is");

		// (mame plays with the launches of RetroArch, and its own core)
		check(config.supports("mame"), "an alias of an emulator that is there can be started");
		check(config.resolve("mame") == libretro, "an alias is started as the emulator it is an alias of");

		const std::string command = SystemsConfig::command(*libretro, libretro->launches[0], false);
		check(command.find("android-am start -n com.retroarch.aarch64/com.retroarch.browser.retroactivity.RetroActivityFuture") == 0, "the command names the package and the activity: " + command);
		check(command.find("--activity-clear-task --activity-clear-top") != std::string::npos, "the flags are the options of am start: " + command);
		check(command.find("-e ROM %ROM%") != std::string::npos, "a text extra is -e: " + command);
		check(command.find("--ez QUITFOCUS true") != std::string::npos, "a boolean extra is --ez: " + command);

		// (with root the emulator stays open behind the frontend: it cannot close itself on losing the focus)
		const std::string behind = SystemsConfig::command(*libretro, libretro->launches[0], true);
		check(behind.find("QUITFOCUS") == std::string::npos, "the extras of `behind` are left out when it stays open: " + behind);
		check(behind.find("-e ROM %ROM%") != std::string::npos, "the rest of the launch is still there: " + behind);

		const SystemsConfig::Emulator* ppsspp = config.findEmulator("ppsspp");
		const std::string uri = SystemsConfig::command(*ppsspp, ppsspp->launches[0], false);
		check(uri == "android-am start -n org.ppsspp.ppsspp/.PpssppActivity -a android.intent.action.VIEW -c android.intent.category.DEFAULT -d %ROMURI%", "the command of a launch with data: " + uri);

		const SystemsConfig::Emulator* vita = config.findEmulator("vita3k");
		const std::string array = SystemsConfig::command(*vita, vita->launches[0], false);
		check(array.find("--esa AppStartParameters -r,%TITLEID%") != std::string::npos, "a list of texts is --esa: " + array);
	}

	void testDropIns()
	{
		std::vector<SystemsConfig::Layer> consoles =
		{
			layer("systems.yml", BASE, 0, false),
			layer("a-first.yml", "nes:\n  name: NES\n  manufacturer: Nintendo\n  release: 1983\n  type: console\n  extensions: .nes\n  emulators:\n    libretro:\n      default: mesen\n      cores: mesen\n", 0, true),
			layer("z-last.yml", "nes:\n  name: Famicom\n  emulators:\n    libretro:\n      default: nestopia\n      cores: nestopia\nsnes: null\n", 0, true),
		};

		std::vector<SystemsConfig::Layer> emulators = { layer("emulators.yml", EMULATORS, 0, false) };

		SystemsConfig::Config config;
		std::string error;
		check(SystemsConfig::load(consoles, emulators, config, error), "the configuration with drop-ins is read: " + error);

		// (a-first.yml comes after z-last.yml: it is the one that counts)
		check(config.findConsole("nes") != nullptr, "nes is still there");
		check(config.findConsole("nes")->fullName == "NES", "the drop-in that comes first in alphabetical order wins: " + (config.findConsole("nes") ? config.findConsole("nes")->fullName : "none"));
		check(config.findConsole("nes")->release == 1983, "the winning drop-in is the whole tree, not a part of it");
		check(config.findConsole("nes")->preferred()->defaultCore == "mesen", "the emulators of the winning tree are the ones that are used");

		check(config.findConsole("snes") == nullptr, "a tree written as null takes the console out");

		// (the base file is below all of them, and the drop-ins of the user are above the ones of the app)
		std::vector<SystemsConfig::Layer> families =
		{
			layer("systems.yml", BASE, 0, false),
			layer("00-user.yml", "snes:\n  name: Super Famicom\n  manufacturer: Nintendo\n  release: 1990\n  type: console\n  extensions: .smc\n  emulators:\n    libretro:\n      default: bsnes\n      cores: bsnes\n", 1, true),
			layer("99-user.yml", "snes:\n  name: SFC\n  manufacturer: Nintendo\n  release: 1990\n  type: console\n  extensions: .smc\n  emulators:\n    libretro:\n      default: snes9x2005\n      cores: snes9x2005\n", 1, true),
		};

		SystemsConfig::Config other;
		check(SystemsConfig::load(families, emulators, other, error), "the configuration of the test is read");
		check(other.findConsole("snes")->fullName == "Super Famicom", "the file of the user wins over the one of the app, and the first of its name over the last");
	}

	void testBroken()
	{
		std::vector<SystemsConfig::Layer> consoles = { layer("systems.yml", BASE, 0, false) };
		std::vector<SystemsConfig::Layer> emulators = { layer("emulators.yml", EMULATORS, 0, false) };

		// (an emulator that is not there is left out of the console, and the console with none of them goes too)
		std::vector<SystemsConfig::Layer> missing =
		{
			layer("systems.yml", "snes:\n  name: Super Nintendo\n  manufacturer: Nintendo\n  release: 1990\n  type: console\n  extensions: .smc\n  emulators:\n    ares:\n", 0, false)
		};

		SystemsConfig::Config config;
		std::string error;
		check(SystemsConfig::load(missing, emulators, config, error), "a console with an emulator that is not there is no error");
		check(config.consoles.empty(), "the console that is left without emulators is left out");
		check(config.warnings.size() >= 1, "it is said in the warnings");

		// (a file that cannot be read is left out, with its name and its line in the warnings: what is half written is
		// not a reason to be left without the consoles of the other files)
		std::vector<SystemsConfig::Layer> broken =
		{
			layer("systems.yml", BASE, 1, false),
			layer("0-broken.yml", "nes:\n  name: x\n   bad: indent\n", 1, true)
		};

		check(SystemsConfig::load(broken, emulators, config, error), "a file that cannot be read does not stop the others: " + error);
		check(config.consoles.size() == 2, "the consoles of the file that can be read are there");

		bool said = false;
		for (const std::string& warning : config.warnings)
			if (warning.find("0-broken.yml") != std::string::npos && warning.find("left out") != std::string::npos)
				said = true;

		check(said, "the warnings say which file was left out");
	}

	// What happens when files are missing: nothing is made up. What is there is what is read, and the base
	// file is not needed for the drop-ins to be a list of consoles (or of emulators) by themselves.
	void testMissingFiles()
	{
		std::vector<SystemsConfig::Layer> emulators = { layer("emulators.yml", EMULATORS, 0, false) };

		// (nothing at all: no consoles, no emulators, and it is not an error of the files)
		SystemsConfig::Config none;
		std::string error;
		check(SystemsConfig::load({}, {}, none, error), "no file at all is not an error of a file: " + error);
		check(none.consoles.empty() && none.emulators.empty(), "with no file there is nothing detected");
		check(none.warnings.empty(), "with no file there is nothing to warn about");

		// (the base file deleted, the drop-ins of the consoles left: they are the list, and nothing is made up)
		std::vector<SystemsConfig::Layer> dropInOnly =
		{
			layer("systems.yml.d/10-mine.yml", "snes:\n  name: Super Nintendo\n  manufacturer: Nintendo\n  release: 1990\n  type: console\n  extensions: .smc\n  emulators:\n    libretro:\n      default: snes9x\n      cores: snes9x\n", 0, true)
		};

		SystemsConfig::Config only;
		check(SystemsConfig::load(dropInOnly, emulators, only, error), "the drop-ins alone are read: " + error);
		check(only.consoles.size() == 1 && only.consoles[0].name == "snes", "the drop-ins alone are the list of consoles");
		check(only.warnings.empty(), "and nothing is wrong with them");

		// (the emulators deleted: a console cannot be played, so there is no console)
		std::vector<SystemsConfig::Layer> consoles = { layer("systems.yml", BASE, 0, false) };
		SystemsConfig::Config withoutEmulators;
		check(SystemsConfig::load(consoles, {}, withoutEmulators, error), "no emulator at all is not an error of a file: " + error);
		check(withoutEmulators.consoles.empty(), "without emulators there are no consoles");
		check(!withoutEmulators.warnings.empty(), "and it is said why");
	}

	// The files that ship with the app, read as they are
	void testShipped(const std::string& folder)
	{
		std::vector<SystemsConfig::Layer> consoles = { layer(folder + "/systems.yml", readFile(folder + "/systems.yml"), 0, false) };
		std::vector<SystemsConfig::Layer> emulators = { layer(folder + "/emulators.yml", readFile(folder + "/emulators.yml"), 0, false) };

		check(!consoles[0].text.empty(), "systems.yml is there: " + folder);
		check(!emulators[0].text.empty(), "emulators.yml is there: " + folder);

		SystemsConfig::Config config;
		std::string error;
		check(SystemsConfig::load(consoles, emulators, config, error), "the files of the app are read: " + error);

		for (const std::string& warning : config.warnings)
			std::cerr << "warning: " << warning << std::endl;

		check(config.warnings.empty(), "nothing is wrong with the files of the app");
		check(!config.consoles.empty(), "there are consoles");
		check(!config.emulators.empty(), "there are emulators");

		// (no console is left out: what is in the file is what the frontend detects)
		const size_t written = 92;
		check(config.consoles.size() == written, "the consoles of the file are the ones that are detected: " + std::to_string(config.consoles.size()));

		// the ones that are not consoles are not there
		for (const char* gone : { "ps4", "switch2", "scummvm", "windows", "android", "androidapps", "androidgames", "arcade", "fbneo", "neogeo", "amiga500", "dos", "c64", "ports" })
			check(config.findConsole(gone) == nullptr, std::string("there is no ") + gone);

		// the ones that are, with what Batocera calls them
		for (const char* there : { "nes", "snes", "megadrive", "mastersystem", "gamegear", "gb", "gbc", "gba", "nds", "n64", "psx", "psp", "saturn", "dreamcast", "atari2600", "pcengine", "neogeocd", "wswan", "wswanc", "virtualboy", "switch", "gamecube", "wii" })
		{
			const SystemsConfig::Console* console = config.findConsole(there);
			check(console != nullptr, std::string("there is ") + there);
		}

		// (dreamcast takes .dcx, which is one of its formats: the games of Redream)
		const SystemsConfig::Console* dreamcast = config.findConsole("dreamcast");
		check(dreamcast != nullptr && std::find(dreamcast->extensions.cbegin(), dreamcast->extensions.cend(), ".dcx") != dreamcast->extensions.cend(), "dreamcast takes .dcx");
		check(dreamcast->preferred()->emulator == "flycast", "flycast plays dreamcast by default");

		check(config.findConsole("nes")->preferred()->defaultCore == "fceumm", "nes is played with fceumm by default");
		check(config.findConsole("switch")->preferred()->emulator == "eden-emu", "switch is played with Eden by default");

		for (const SystemsConfig::Console& console : config.consoles)
		{
			check(!console.extensions.empty(), console.name + " has extensions");
			check(console.preferred() != nullptr, console.name + " has an emulator");

			for (const std::string& extension : console.extensions)
				check(extension[0] == '.', console.name + ": the extension " + extension + " starts with a point");

			for (const SystemsConfig::EmulatorChoice& choice : console.emulators)
				check(config.supports(choice.emulator), console.name + ": " + choice.emulator + " can be started");
		}

		for (const SystemsConfig::Emulator& emulator : config.emulators)
			check(!emulator.label.empty(), emulator.name + " has a name to show");

		// The command of RetroArch is the one that resources/android_emulators.xml used to have, line for line:
		// it is what RetroArch is known to start with
		const SystemsConfig::Emulator* libretro = config.findEmulator("libretro");
		check(libretro != nullptr && libretro->launches.size() == 3, "RetroArch has its three builds");

		const std::string expected =
			"android-am start -n com.retroarch.aarch64/com.retroarch.browser.retroactivity.RetroActivityFuture"
			" --activity-clear-task --activity-clear-top"
			" -e ROM %ROM% -e QUITFOCUS true"
			" -e LIBRETRO /data/data/com.retroarch.aarch64/cores/%COREFILE%_libretro_android.so"
			" -e CONFIGFILE /storage/emulated/0/Android/data/com.retroarch.aarch64/files/retroarch.cfg";

		check(SystemsConfig::command(*libretro, libretro->launches[0], false) == expected,
			"the command of RetroArch is the one it always was: " + SystemsConfig::command(*libretro, libretro->launches[0], false));

		const std::string behind = SystemsConfig::command(*libretro, libretro->launches[0], true);
		check(behind.find("QUITFOCUS") == std::string::npos && behind.find("-e ROM %ROM%") != std::string::npos,
			"with root, RetroArch is started without QUITFOCUS: " + behind);

		const SystemsConfig::Emulator* vita = config.findEmulator("vita3k");
		check(SystemsConfig::command(*vita, vita->launches[0], false).find("--esa AppStartParameters -r,%TITLEID%") != std::string::npos,
			"the title ID of a game of PS Vita goes as a list of texts");

		// (what is used to know whether es_systems.cfg has to be made again)
		check(SystemsConfig::version(config).size() == 16, "the version is a short text");
		check(SystemsConfig::version(config) == SystemsConfig::version(config), "the version is the same for the same files");
	}
}

int main(int argc, char** argv)
{
	testYaml();
	testConfig();
	testDropIns();
	testBroken();
	testMissingFiles();
	testShipped(argc > 1 ? argv[1] : "config");

	std::cout << (sFailed == 0 ? "ok" : "FAILED") << ": " << (sChecked - sFailed) << " of " << sChecked << std::endl;
	return sFailed == 0 ? 0 : 1;
}
