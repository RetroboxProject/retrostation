// What config/systems.xml, config/emulators.xml and their .d folders are read as.
//
//   g++ -std=c++17 -o systems_config tests/systems_config.cpp es-app/src/systems/SystemsConfig.cpp
//       $(pkg-config --cflags --libs pugixml)
//   ./systems_config config
//
// (with the submodules cloned, external/pugixml/src/pugixml.cpp can be given instead of the pugixml of
// the machine; tests/systems-config.sh takes whichever is there, and brings the submodule if the machine
// has none)
//
// The second argument is the config folder of the repository (it is where the files that ship with the
// app are), and the test reads them as they are: a console added without its emulator, or a file that
// cannot be read, is a failure here as it would be a line in the log of the app.

#include "../es-app/src/systems/SystemsConfig.h"

#include <algorithm>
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

	SystemsConfig::Layer layer(const std::string& name, const std::string& text, int family = SystemsConfig::STOCK)
	{
		SystemsConfig::Layer made;
		made.path = name;
		made.text = text;
		made.family = family;
		made.name = name;
		return made;
	}

	const char* const EMULATORS = R"(
<emulatorList>
	<emulator>
		<name>retroarch_test</name>
		<label>RetroArch</label>
		<command>android-am start -n a.b/a.b.C -e ROM %ROM%</command>
	</emulator>
	<emulator>
		<name>ppsspp</name>
		<label>PPSSPP</label>
		<command>android-am start -n org.ppsspp.ppsspp/.PpssppActivity -d %ROMURI%</command>
	</emulator>
</emulatorList>
)";

	const char* const BASE = R"(
<systemList>
	<system>
		<name>nes</name>
		<fullname>Nintendo Entertainment System</fullname>
		<manufacturer>Nintendo</manufacturer>
		<release>1983</release>
		<hardware>console</hardware>
		<extension>.nes .unf .zip</extension>
		<emulators>retroarch_test ppsspp</emulators>
	</system>
	<system>
		<name>snes</name>
		<fullname>Super Nintendo</fullname>
		<manufacturer>Nintendo</manufacturer>
		<release>1990</release>
		<hardware>console</hardware>
		<extension>.smc .sfc</extension>
		<emulators>retroarch_test</emulators>
	</system>
</systemList>
)";

	// The cores of RetroArch: their command is written once
	void testCores()
	{
		const std::string stock = R"(<emulatorList>
	<libretro>
		<command>
			start a/%CORE%.so -e QUITFOCUS true ;;
			start b/%CORE%.so -e QUITFOCUS true
		</command>
	</libretro>
	<emulator><name>one_libretro</name><core>one</core></emulator>
	<emulator><name>own_libretro</name><core>own</core><command>start mine</command></emulator>
</emulatorList>)";

		SystemsConfig::Config config;
		std::string error;
		SystemsConfig::load({}, { layer("emulators.xml", stock, SystemsConfig::STOCK) }, config, error);
		check(config.warnings.empty() && config.emulators.size() == 2, "a core needs no command");

		const std::vector<std::string> commands = config.findEmulator("one_libretro")->alternatives();
		check(commands.size() == 2 && commands[0] == "start a/one.so -e QUITFOCUS true" && commands[1] == "start b/one.so -e QUITFOCUS true", "it is started with the one of all of them");
		check(config.findEmulator("own_libretro")->command == "start mine", "a command of its own goes before");

		// (what the screen saves is the name of the core, so a change of the command of all of them gets to it)
		const std::string written = SystemsConfig::toXml(*config.findEmulator("one_libretro"));
		check(written.find("<core>one</core>") != std::string::npos && written.find("<command") == std::string::npos, "a core is written as a core: " + written);

		const std::string other = "<libretro><command>start c/%CORE%.so</command></libretro>";
		SystemsConfig::load({}, { layer("emulators.xml", stock, SystemsConfig::STOCK), layer("one.xml", written, SystemsConfig::DROPIN), layer("retroarch.xml", other, SystemsConfig::DROPIN) }, config, error);
		check(config.findEmulator("one_libretro")->alternatives() == std::vector<std::string>{ "start c/one.so" }, "a drop-in can change the command of all of them");

		// (the core is only what %CORE% says: a command of its own can use it, and stays without it too)
		SystemsConfig::Emulator own = *config.findEmulator("one_libretro");
		own.command = "start mine/%CORE%.so";
		SystemsConfig::load({}, { layer("emulators.xml", stock, SystemsConfig::STOCK), layer("one.xml", SystemsConfig::toXml(own), SystemsConfig::DROPIN) }, config, error);
		check(config.findEmulator("one_libretro")->alternatives() == std::vector<std::string>{ "start mine/one.so" }, "a command of its own uses the core");

		own = *config.findEmulator("own_libretro");
		own.core.clear();
		check(SystemsConfig::toXml(own).find("<command>start mine</command>") != std::string::npos, "without a core the command is written");
	}

	// By what is shown, or by the name when there is no label; the default one does not change
	void testOrder()
	{
		const std::string emulators = "<emulatorList><emulator><name>c</name><command>x</command></emulator>"
			"<emulator><name>a</name><label>Zeta</label><command>x</command></emulator>"
			"<emulator><name>z</name><label>beta</label><command>x</command></emulator></emulatorList>";
		const std::string consoles = "<system><name>one</name><extension>.x</extension><emulators>a c z</emulators></system>";

		SystemsConfig::Config config;
		std::string error;
		SystemsConfig::load({ layer("systems.xml", consoles, SystemsConfig::STOCK) }, { layer("emulators.xml", emulators, SystemsConfig::STOCK) }, config, error);

		check(config.emulators.size() == 3 && config.emulators[0].name == "z" && config.emulators[1].name == "c" && config.emulators[2].name == "a", "the emulators go in alphabetical order");
		const SystemsConfig::Console* one = config.findConsole("one");
		check(one != nullptr && one->emulators == std::vector<std::string>{ "z", "c", "a" } && one->preferred() == "a", "and the ones of a console, with its default");
	}

	// A drop-in of a console changes only what it says
	void testPartial()
	{
		const std::string emulators = "<emulatorList><emulator><name>a</name><command>x</command></emulator>"
			"<emulator><name>b</name><command>x</command></emulator></emulatorList>";
		const std::string stock = "<system><name>one</name><fullname>One</fullname><manufacturer>Maker</manufacturer>"
			"<extension>.x</extension><emulators>a b</emulators></system>";

		auto read = [&](const std::string& dropIn)
		{
			SystemsConfig::Config config;
			std::string error;
			SystemsConfig::load({ layer("systems.xml", stock, SystemsConfig::STOCK), layer("one.xml", dropIn, SystemsConfig::DROPIN) }, { layer("emulators.xml", emulators, SystemsConfig::STOCK) }, config, error);
			return *config.findConsole("one");
		};

		const SystemsConfig::Console chosen = read("<system><name>one</name><default>b</default></system>");
		check(chosen.preferred() == "b" && chosen.fullName == "One" && chosen.emulators.size() == 2, "a drop-in can only choose the emulator");

		const SystemsConfig::Console emptied = read("<system><name>one</name><manufacturer/></system>");
		check(emptied.manufacturer.empty() && emptied.fullName == "One" && emptied.preferred() == "a", "and empty one field");

		SystemsConfig::Console base = read("<system><name>one</name></system>");
		SystemsConfig::Console changed = base;
		changed.defaultEmulator = "b";
		const std::string written = SystemsConfig::toXml(changed, base);
		check(written.find("default=\"b\"") != std::string::npos && written.find("fullname") == std::string::npos && written.find("emulators") == std::string::npos,
			"only what changes is written: " + written);
		check(read(written).preferred() == "b", "and it is read back");
	}

	// What retrobox-core says of a console is what it is read over, without its emulators (they are of the desktop)
	void testBase()
	{
		const std::string base = "<systemList><system><name>one</name><fullname>One</fullname><hardware>console</hardware><extension>.x .y</extension>"
			"<emulators><emulator name=\"libretro\"><core default=\"true\">a</core></emulator></emulators></system>"
			"<system><name>desktop</name><extension>.x</extension></system></systemList>";
		const std::string android = "<systemList><system name=\"one\" emulators=\"some_Core_libretro nothing\" extension=\".x\"/></systemList>";

		SystemsConfig::Config config;
		std::string error;
		SystemsConfig::load({ layer("systems_db.xml", base, SystemsConfig::BASE), layer("systems.xml", android) },
			{ layer("emulators.xml", "<libretro><command>start %CORE%</command></libretro>") }, config, error);

		check(config.consoles.size() == 1, "a console that only the desktop has is not detected");
		const SystemsConfig::Console* one = config.findConsole("one");
		check(one != nullptr && one->fullName == "One" && one->type == "console" && one->extensions == std::vector<std::string>{ ".x" }, "a console is what is said of it, with what is different here");
		check(one != nullptr && one->emulators == std::vector<std::string>{ "some_Core_libretro" }, "its emulators are the ones of here");
		check(config.warnings.size() == 1 && config.warnings[0].find("nothing") != std::string::npos, "and the one that is not there is said");

		// (a core has no entry: its name says it all)
		const SystemsConfig::Emulator* core = config.findEmulator("some_Core_libretro");
		check(core != nullptr && core->label == "RetroArch (some_core)" && core->alternatives() == std::vector<std::string>{ "start some_Core" }, "a core needs no entry");
	}

	// What an app is installed from: it is of its package, and a drop-in can change it
	void testApks()
	{
		const std::string stock = "<emulatorList><apk package=\"a.b\" name=\"App\" abi=\"arm64-v8a\">\n https://one \n</apk><apk package=\"c.d\">https://two</apk></emulatorList>";
		const std::string other = "<apk package=\"a.b\">https://mine</apk>";

		SystemsConfig::Config config;
		std::string error;
		SystemsConfig::load({}, { layer("emulators.xml", stock, SystemsConfig::STOCK) }, config, error);
		check(config.apks.size() == 2 && config.apks["a.b"].url == "https://one" && config.apks["a.b"].name == "App" && config.apks["a.b"].abi == "arm64-v8a", "the apps are read");
		check(config.apks["c.d"].name == "c.d" && config.apks["c.d"].abi.empty(), "without a name it is the package, and without an abi it is for all of them");

		SystemsConfig::load({}, { layer("emulators.xml", stock, SystemsConfig::STOCK), layer("mine.xml", other, SystemsConfig::DROPIN) }, config, error);
		check(config.apks["a.b"].url == "https://mine" && config.apks["c.d"].url == "https://two", "a drop-in changes the one that it says");
	}

	std::vector<SystemsConfig::Layer> emulatorsLayer()
	{
		return { layer("emulators.xml", EMULATORS, SystemsConfig::STOCK) };
	}

	void testConfig()
	{
		SystemsConfig::Config config;
		std::string error;

		check(SystemsConfig::load({ layer("systems.xml", BASE, SystemsConfig::STOCK) }, emulatorsLayer(), config, error), "the configuration of the test is read: " + error);
		check(config.warnings.empty(), "nothing is wrong with the configuration of the test");
		check(config.consoles.size() == 2, "the two consoles are there");
		check(config.emulators.size() == 2, "the two emulators are there");

		const SystemsConfig::Console* nes = config.findConsole("nes");
		check(nes != nullptr, "nes is there");
		check(nes->fullName == "Nintendo Entertainment System", "the pretty name is read");
		check(nes->release == 1983, "the year is read");
		check(nes->type == "console", "the type is read");
		check(nes->extensions.size() == 3 && nes->extensions[0] == ".nes", "the extensions are read");
		check(nes->preferred() == "retroarch_test", "the default emulator is read");
		check(nes->emulators.size() == 2, "the emulators of the console are read");

		check(config.findConsole("snes")->preferred() == "retroarch_test", "without a default, the first emulator is the one");
		check(config.findConsole("snes")->platform == "snes", "the platform is the name of the folder when it is not there");
		check(config.findConsole("snes")->theme == "snes", "the theme is the name of the folder when it is not there");

		const SystemsConfig::Emulator* retroarch = config.findEmulator("retroarch_test");
		check(retroarch != nullptr && retroarch->label == "RetroArch", "the emulator is read");
		check(retroarch->alternatives().size() == 1 && retroarch->alternatives()[0] == retroarch->command, "one command is one alternative");

		check(config.supports("retroarch_test"), "an emulator that is there can be started");
		check(!config.supports("nothing"), "an emulator that is not there cannot");
	}

	void testDropIns()
	{
		SystemsConfig::Config config;
		std::string error;

		// (the file of the user goes over the one of the app; between two of them, the one that comes first in
		// alphabetical order wins, and the entry that wins is the whole one)
		const std::string first = R"(
<systemList>
	<system>
		<name>nes</name>
		<fullname>NES</fullname>
		<release>1983</release>
		<extension>.nes</extension>
		<emulators>ppsspp</emulators>
	</system>
	<system>
		<name>snes</name>
		<deleted>true</deleted>
	</system>
</systemList>
)";

		const std::string last = R"(
<system>
	<name>nes</name>
	<fullname>Nintendo</fullname>
	<extension>.nes</extension>
	<emulators>retroarch_test</emulators>
</system>
)";

		std::vector<SystemsConfig::Layer> consoles = {
			layer("systems.xml", BASE, SystemsConfig::STOCK),
			layer("z.xml", last, SystemsConfig::DROPIN),
			layer("00-mine.xml", first, SystemsConfig::DROPIN)
		};

		check(SystemsConfig::load(consoles, emulatorsLayer(), config, error), "the configuration with drop-ins is read: " + error);

		const SystemsConfig::Console* nes = config.findConsole("nes");
		check(nes != nullptr, "nes is still there");
		check(nes != nullptr && nes->fullName == "NES", "the drop-in that comes first in alphabetical order wins: " + (nes ? nes->fullName : "none"));
		check(nes != nullptr && nes->emulators.size() == 1 && nes->preferred() == "ppsspp", "and its list of emulators is the one");
		check(nes != nullptr && nes->manufacturer == "Nintendo", "what it does not say is the one of before");
		check(config.findConsole("snes") == nullptr, "an entry with <deleted>true</deleted> takes the console out");

		// (a file of stock that is taken out can be brought back by writing it again)
		std::vector<SystemsConfig::Layer> back = {
			layer("systems.xml", BASE, SystemsConfig::STOCK),
			layer("snes.xml", SystemsConfig::deleted("snes", true), SystemsConfig::DROPIN),
			layer("zz-snes.xml", SystemsConfig::toXml(*config.findConsole("nes")), SystemsConfig::DROPIN)
		};

		SystemsConfig::Config again;
		check(SystemsConfig::load(back, emulatorsLayer(), again, error), "the files are read again: " + error);
		check(again.findConsole("snes") == nullptr, "the one that was taken out is not there");
		check(again.findConsole("nes") != nullptr, "the one that was written is");
	}

	// (one console that names an emulator that is not there, a file that cannot be read, no file at all)
	void testProblems()
	{
		SystemsConfig::Config config;
		std::string error;

		const std::string missing = R"(
<systemList>
	<system>
		<name>nes</name>
		<extension>.nes</extension>
		<emulators>nothing</emulators>
	</system>
</systemList>
)";

		check(SystemsConfig::load({ layer("systems.xml", missing, SystemsConfig::STOCK) }, emulatorsLayer(), config, error), "a console with an emulator that is not there is no error");
		check(config.consoles.empty(), "the console that is left without emulators is left out");
		check(!config.warnings.empty(), "it is said in the warnings");

		const std::string broken = "<systemList><system><name>nes</name>";
		check(SystemsConfig::load({ layer("systems.xml", BASE, SystemsConfig::STOCK), layer("broken.xml", broken, SystemsConfig::DROPIN) }, emulatorsLayer(), config, error), "a file that cannot be read does not stop the others: " + error);
		check(config.consoles.size() == 2, "the consoles of the file that can be read are there");

		bool said = false;
		for (const std::string& warning : config.warnings)
			said = said || warning.find("broken.xml") != std::string::npos;

		check(said, "the warnings say which file was left out");

		SystemsConfig::Config none;
		check(SystemsConfig::load({}, {}, none, error), "no file at all is not an error of a file: " + error);
		check(none.consoles.empty() && none.emulators.empty(), "with no file there is nothing detected");
		check(none.warnings.empty(), "with no file there is nothing to warn about");

		std::vector<SystemsConfig::Layer> dropInOnly = { layer("snes.xml", R"(
<system>
	<name>snes</name>
	<extension>.smc</extension>
	<emulators>retroarch_test</emulators>
</system>
)", SystemsConfig::DROPIN) };

		SystemsConfig::Config only;
		check(SystemsConfig::load(dropInOnly, emulatorsLayer(), only, error), "the drop-ins alone are read: " + error);
		check(only.consoles.size() == 1 && only.consoles[0].name == "snes", "the drop-ins alone are the list of consoles");
		check(only.warnings.empty(), "and nothing is wrong with them");

		// (the emulators deleted: a console cannot be played, so there is no console)
		SystemsConfig::Config withoutEmulators;
		check(SystemsConfig::load({ layer("systems.xml", BASE, SystemsConfig::STOCK) }, {}, withoutEmulators, error), "no emulator at all is not an error of a file: " + error);
		check(withoutEmulators.consoles.empty(), "without emulators there are no consoles");
		check(!withoutEmulators.warnings.empty(), "and it is said why");
	}

	// What is written by the screen of the consoles and of the emulators is read back as it was
	void testWritten()
	{
		SystemsConfig::Config config;
		std::string error;
		check(SystemsConfig::load({ layer("systems.xml", BASE, SystemsConfig::STOCK) }, emulatorsLayer(), config, error), "the configuration of the test is read");

		SystemsConfig::Console console = *config.findConsole("nes");
		const std::string written = SystemsConfig::toXml(console);
		check(written.find("name=\"nes\"") != std::string::npos, "the name is written: " + written);
		check(written.find("default=\"retroarch_test\"") != std::string::npos, "the default emulator is written as the default: " + written);

		SystemsConfig::Config readBack;
		check(SystemsConfig::load({ layer("nes.xml", written, SystemsConfig::DROPIN) }, emulatorsLayer(), readBack, error), "what was written is read: " + error);
		check(readBack.consoles.size() == 1, "one entry, one console");
		check(readBack.consoles[0].fullName == console.fullName && readBack.consoles[0].release == console.release, "the fields are the ones of the entry");
		check(readBack.consoles[0].extensions == console.extensions, "the extensions are the ones of the entry");
		check(readBack.consoles[0].preferred() == console.preferred(), "the default emulator is the one of the entry");

		SystemsConfig::Emulator emulator = *config.findEmulator("retroarch_test");
		const std::string writtenEmulator = SystemsConfig::toXml(emulator);
		check(writtenEmulator.find("<command>android-am start") != std::string::npos, "the command is written: " + writtenEmulator);

		SystemsConfig::Config readEmulator;
		check(SystemsConfig::load({}, { layer("emulator.xml", writtenEmulator, SystemsConfig::DROPIN) }, readEmulator, error), "the emulator that was written is read: " + error);
		check(readEmulator.emulators.size() == 1 && readEmulator.emulators[0].command == emulator.command, "with the command it had");

		const std::string out = SystemsConfig::deleted("nes", true);
		check(out.find("<deleted>true</deleted>") != std::string::npos, "an entry that is taken out says so: " + out);
	}

	// The files that ship with the app, read as they are
	void testShipped(const std::string& folder)
	{
		const std::string systemsText = readFile(folder + "/systems.xml");
		const std::string emulatorsText = readFile(folder + "/emulators.xml");

		check(!systemsText.empty(), "systems.xml is there: " + folder);
		check(!emulatorsText.empty(), "emulators.xml is there: " + folder);

		std::vector<SystemsConfig::Layer> consoles = { layer("systems_db.xml", readFile(folder + "/../resources/systems_db.xml"), SystemsConfig::BASE),
			layer(folder + "/systems.xml", systemsText) };
		std::vector<SystemsConfig::Layer> emulators = { layer(folder + "/emulators.xml", emulatorsText, SystemsConfig::STOCK) };

		SystemsConfig::Config config;
		std::string error;
		check(SystemsConfig::load(consoles, emulators, config, error), "the files of the app are read: " + error);

		for (const std::string& warning : config.warnings)
			std::cerr << "warning: " << warning << std::endl;

		check(config.warnings.empty(), "nothing is wrong with the files of the app");
		check(!config.consoles.empty(), "there are consoles");
		check(!config.emulators.empty(), "there are emulators");

		// (no console is left out: what is in the file is what the frontend detects)
		check(config.consoles.size() == 169, "the consoles of the file are the ones that are detected: " + std::to_string(config.consoles.size()));

		// the ports, the engines, the apps and what has no emulator on Android are not there
		for (const char* gone : { "ps4", "switch2", "windows_installers", "android", "androidapps", "androidgames", "ports", "prboom", "bennugd" })
			check(config.findConsole(gone) == nullptr, std::string("there is no ") + gone);

		// the ones that are, with what Batocera calls them
		for (const char* there : { "nes", "snes", "megadrive", "mastersystem", "gamegear", "gb", "gbc", "gba", "nds", "n64", "psx", "psp", "saturn", "dreamcast", "atari2600", "pcengine", "neogeocd", "wswan", "wswanc", "virtualboy", "switch", "gamecube", "wii",
			"mame", "fbneo", "neogeo", "naomi", "model3", "amiga500", "dos", "c64", "zxspectrum", "windows", "j2me", "ngage", "symbian" })
			check(config.findConsole(there) != nullptr, std::string("there is ") + there);

		// (dreamcast takes .dcx, which is one of its formats: the games of Redream)
		const SystemsConfig::Console* dreamcast = config.findConsole("dreamcast");
		check(dreamcast != nullptr && std::find(dreamcast->extensions.cbegin(), dreamcast->extensions.cend(), ".dcx") != dreamcast->extensions.cend(), "dreamcast takes .dcx");
		check(dreamcast != nullptr && dreamcast->preferred() == "flycast", "flycast plays dreamcast by default");

		check(config.findConsole("nes")->preferred() == "fceumm_libretro", "nes is played with fceumm by default");
		check(config.findConsole("switch")->preferred() == "eden-emu", "switch is played with Eden by default");

		// (scummvm is an engine: the core of RetroArch plays the game, and the app of ScummVM is told which one it is)
		const SystemsConfig::Console* scummvm = config.findConsole("scummvm");
		check(scummvm != nullptr, "there is scummvm");
		check(scummvm != nullptr && scummvm->preferred() == "scummvm_libretro", "scummvm is played with the core of RetroArch by default");
		check(scummvm != nullptr && std::find(scummvm->emulators.cbegin(), scummvm->emulators.cend(), "scummvm") != scummvm->emulators.cend(),
			"the app of ScummVM is one of its emulators");
		check(scummvm != nullptr && std::find(scummvm->extensions.cbegin(), scummvm->extensions.cend(), ".scummvm") != scummvm->extensions.cend(),
			"scummvm takes the .scummvm files of its games");

		const SystemsConfig::Emulator* scummvmApp = config.findEmulator("scummvm");
		check(scummvmApp != nullptr && scummvmApp->command.find("%ROMTARGET%") != std::string::npos,
			"the app of ScummVM is told the target of the game");

		// (there is no emulator and core: the libretro ones are one emulator each, with the name of the core)
		check(config.findEmulator("snes9x_libretro") != nullptr, "snes9x is an emulator of its own");
		check(config.findEmulator("libretro") == nullptr, "there is no emulator called libretro");
		check(config.findEmulator("mupen64plus") != nullptr, "M64Plus FZ is an app of its own");
		check(config.findEmulator("mupen64plus_next_gles3_libretro") != nullptr, "mupen64plus_next is an emulator, as a core");

		for (const SystemsConfig::Console& console : config.consoles)
		{
			check(!console.extensions.empty(), console.name + " has extensions");
			check(!console.emulators.empty(), console.name + " has an emulator");

			for (const std::string& extension : console.extensions)
				check(extension[0] == '.', console.name + ": the extension " + extension + " starts with a point");

			for (const std::string& emulator : console.emulators)
				check(config.supports(emulator), console.name + ": " + emulator + " can be started");
		}

		for (const SystemsConfig::Emulator& emulator : config.emulators)
		{
			check(!emulator.label.empty(), emulator.name + " has a name to show");
			check(emulator.command.find("android-am start") == 0, emulator.name + ": its command is an am start: " + emulator.command);
		}

		// The command of RetroArch is the one that resources/android_emulators.xml used to have, line for line:
		// it is what RetroArch is known to start with (the core is not a placeholder any more: the emulator is
		// the core)
		const SystemsConfig::Emulator* snes9x = config.findEmulator("snes9x_libretro");
		check(snes9x != nullptr, "there is an emulator for snes9x");

		const std::string expected =
			"android-am start -n com.retroarch.aarch64/com.retroarch.browser.retroactivity.RetroActivityFuture"
			" --activity-clear-task --activity-clear-top"
			" -e ROM %ROM% -e QUITFOCUS true"
			" -e LIBRETRO /data/data/com.retroarch.aarch64/cores/snes9x_libretro_android.so"
			" -e CONFIGFILE /storage/emulated/0/Android/data/com.retroarch.aarch64/files/retroarch.cfg";

		const std::vector<std::string> alternatives = snes9x != nullptr ? snes9x->alternatives() : std::vector<std::string>();
		const std::string command = alternatives.size() > 1 ? alternatives[1] : "";
		check(command == expected, "the command of RetroArch is the one it always was: " + command);

		check(config.apks.size() == 3, "each build of RetroArch can be installed");

		// (the alternatives: the 64 bit build, the 32 bit one and the one of the store, tried in order; the new ones of the first two
		// go before, and stay behind)
		check(alternatives.size() == 5, "RetroArch has its three builds, two of them in two ways");
		check(alternatives.size() == 5 && alternatives[3].find("android-am start -n com.retroarch.ra32/") == 0, "the 32 bit one is the second");
		for (size_t i = 0; i < alternatives.size() && i < 3; i += 2)
			check(alternatives[i].find("--min-version") != std::string::npos && alternatives[i].find("QUITFOCUS") == std::string::npos &&
				alternatives[i].find("--activity-clear") == std::string::npos, "a new build is left open: " + alternatives[i]);

		const SystemsConfig::Emulator* vita = config.findEmulator("vita3k");
		check(vita != nullptr && vita->command.find("--esa AppStartParameters -r,%TITLEID%") != std::string::npos,
			"the title ID of a game of PS Vita goes as a list of texts");

		// (what is used to know whether es_systems.cfg has to be made again)
		check(SystemsConfig::version(config).size() == 16, "the version is a short text");
		check(SystemsConfig::version(config) == SystemsConfig::version(config), "the version is the same for the same files");
	}
}

int main(int argc, char** argv)
{
	testConfig();
	testCores();
	testOrder();
	testPartial();
	testBase();
	testApks();
	testDropIns();
	testProblems();
	testWritten();
	testShipped(argc > 1 ? argv[1] : "config");

	std::cout << (sFailed == 0 ? "ok" : "FAILED") << ": " << (sChecked - sFailed) << " of " << sChecked << std::endl;
	return sFailed == 0 ? 0 : 1;
}
