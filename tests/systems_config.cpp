// How the catalog and the files of the user are read and written (see SystemsConfig.h), and what the catalog of the
// repository has: a console without its emulator is a failure here, as it would be a line in the log of the app.
//
//   tests/systems-config.sh
#include "systems/SystemsConfig.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace
{
	using SystemsConfig::Config;
	using SystemsConfig::Console;
	using SystemsConfig::Emulator;
	using SystemsConfig::Layer;

	int sFailed = 0;
	int sChecked = 0;

	void check(bool condition, const std::string& what)
	{
		sChecked++;
		if (condition)
			return;

		sFailed++;
		std::cerr << "FAILED: " << what << std::endl;
	}

	const char* const CATALOG = R"(
<systemList format="1" version="1">
	<system>
		<name>nes</name><fullname>Nintendo</fullname><release>1983</release><hardware>console</hardware><extension>.nes .ZIP zip</extension>
		<emulators><emulator name="libretro"><core>fceumm</core></emulator></emulators>
		<android>two_libretro one</android>
	</system>
	<system>
		<name>ps2</name><extension>.iso .ciso</extension><android>one</android><android_extension>.iso</android_extension>
	</system>
	<system><name>ps4</name><extension>.ps4</extension><emulators><emulator name="shadps4"/></emulators></system>
	<types>console arcade</types>
	<libretro><command>start a/%CORE%.so ;; start b/%CORE%.so</command></libretro>
	<emulator><name>one</name><label>One</label><command>start one</command></emulator>
	<apk package="a.b" name="A" abi="x">https://one</apk>
</systemList>)";

	// The catalog with the files of the user: what they are about, and what they say
	Config read(const std::vector<std::pair<std::string, std::string>>& consoles, const std::vector<std::pair<std::string, std::string>>& emulators = {})
	{
		std::vector<Layer> consoleLayers = { { "catalog", CATALOG, "" } }, emulatorLayers = consoleLayers;
		for (const auto& file : consoles)
			consoleLayers.push_back({ file.first + ".yaml", file.second, file.first });
		for (const auto& file : emulators)
			emulatorLayers.push_back({ file.first + ".yaml", file.second, file.first });

		Config config;
		SystemsConfig::load(consoleLayers, emulatorLayers, config);
		return config;
	}

	using Words = std::vector<std::string>;

	void testCatalog()
	{
		const Config config = read({});
		check(config.warnings.empty(), "nothing is wrong");
		check(config.consoles.size() == 2, "the ones of the desktop alone are not there");

		const Console& nes = *config.findConsole("nes");
		check(nes.fullName == "Nintendo" && nes.release == 1983 && nes.type == "console", "what it is");
		check(nes.extensions == Words({ ".nes", ".zip" }), "the extensions, with the point, in lower case and once");
		check(nes.preferred() == "two_libretro" && nes.emulators.size() == 2, "the first one is the default");
		check(config.findConsole("ps2")->extensions == Words({ ".iso" }), "the extensions of Android go before");
		check(config.findEmulator("two_libretro")->alternatives() == Words({ "start a/two.so", "start b/two.so" }), "a core needs no entry");
		check(config.types == Words({ "console", "arcade" }) && config.apks.at("a.b").url == "https://one", "the types and the apps");
	}

	void testFiles()
	{
		const Config chosen = read({ { "nes", "nes:\n  android_default: one\n" } });
		check(chosen.findConsole("nes")->preferred() == "one" && chosen.findConsole("nes")->fullName == "Nintendo", "a file only changes what it says");

		// (as the ones of retrobox-core are)
		const Config added = read({ { "sonichacks",
			"# mine\nsonichacks:\n  fullname: \"Sonic: hacks\"\n  extension:\n  - .md\n  - .bin\n  platform: [megadrive, genesis]\n"
			"  default: libretro/picodrive\n  emulators:\n    libretro:\n      picodrive: {}\n  bios:\n  - {file: a.bin, md5: [x]}\n  android: [picodrive_libretro]\n" } });
		const Console* sonic = added.findConsole("sonichacks");
		check(sonic != nullptr && sonic->fullName == "Sonic: hacks" && sonic->platform == "megadrive genesis" && sonic->theme == "sonichacks" &&
			sonic->extensions == Words({ ".md", ".bin" }) && sonic->preferred() == "picodrive_libretro", "a system of retrobox-core is read as it is");

		check(read({ { "nes", "nes:\n  deleted: true\n" } }).findConsole("nes") == nullptr, "a console is taken out");
		check(read({ { "nes", "nes:\n  deleted: false\n" } }).findConsole("nes") != nullptr, "or not");
		check(read({ { "nes", "nes:\n  fullname: null\n" } }).findConsole("nes")->fullName == "nes", "null empties a field");

		for (const char* wrong : { "nes: [", "snes:\n  fullname: x\n", "", "text", "nes: 1" })
		{
			const Config config = read({ { "nes", wrong } });
			check(config.warnings.size() == 1 && config.findConsole("nes")->fullName == "Nintendo", std::string("a wrong file changes nothing: ") + wrong);
		}

		const Config commands = read({}, { { "one", "one:\n  features: [cheevos]\n  groups: {GENERAL: {}}\n  android:\n    command:\n    - start x\n    - start y\n" } });
		check(commands.findEmulator("one")->alternatives() == Words({ "start x", "start y" }), "a command can be a list");
		check(commands.findEmulator("one")->label == "One", "a file of an emulator only changes what it says too");

		const Config cores = read({}, { { "libretro", "libretro:\n  android: {command: 'mine %CORE%'}\n" }, { "two_libretro", "two_libretro:\n  android: {label: Two}\n" },
			{ "ares", "ares:\n  features: [cheevos]\n" } });
		check(cores.findEmulator("two_libretro")->alternatives() == Words({ "mine two" }), "all the cores can be started in another way");
		check(cores.findEmulator("two_libretro")->label == "Two" && cores.findEmulator("libretro") == nullptr, "and one of them can have another name");
		check(cores.findEmulator("ares") == nullptr && cores.warnings.empty(), "one of the desktop is not here");
		check(read({}, { { "one", "one:\n  deleted: true\n" } }).findConsole("ps2") == nullptr, "a console goes away with its only emulator");
		check(read({ { "nes", "nes:\n  android: [nobody, one]\n" } }).findConsole("nes")->emulators == Words({ "one" }), "an emulator that is not there is not offered");
	}

	void testWritten()
	{
		const Config config = read({});
		const Console base = *config.findConsole("nes");

		Console console = base;
		console.defaultEmulator = "one";
		check(SystemsConfig::toYaml(console, base) == "nes:\n  android_default: one\n", "only what changes is written: " + SystemsConfig::toYaml(console, base));

		console.fullName = "Nes: \"the\" # one";
		console.extensions = { ".nes" };
		const Config again = read({ { "nes", SystemsConfig::toYaml(console, base) } });
		check(again.findConsole("nes")->fullName == console.fullName && again.findConsole("nes")->extensions == console.extensions, "and it is read back");

		// (the file can be the one of Retrobox too)
		const std::string before = "nes:\n  fullname: Mine\n  deleted: true\n  default: libretro/mesen\n";
		check(SystemsConfig::toYaml(base, base, before) == "nes:\n  default: libretro/mesen\n", "what is not of here is left: " + SystemsConfig::toYaml(base, base, before));

		Emulator one = *config.findEmulator("one");
		one.label = "Uno";
		const std::string file = SystemsConfig::toYaml(one, *config.findEmulator("one"), "one:\n  features: [cheevos]\n");
		check(file == "one:\n  features: [cheevos]\n  android:\n    label: Uno\n", "only what changes of an emulator: " + file);

		const std::string core = SystemsConfig::toYaml(*config.findEmulator("two_libretro"));
		check(core.find("command") == std::string::npos && core.find("core: two") != std::string::npos, "the shared command is not written: " + core);
		check(SystemsConfig::deleted("nes") == "nes:\n  deleted: true\n", "one that is taken out: " + SystemsConfig::deleted("nes"));
	}

	void testShipped(const std::string& path)
	{
		std::ifstream stream(path, std::ios::in | std::ios::binary);
		std::stringstream text;
		text << stream.rdbuf();

		const Layer catalog = { path, text.str(), "" };
		Config config;
		SystemsConfig::load({ catalog }, { catalog }, config);

		for (const std::string& warning : config.warnings)
			std::cerr << "warning: " << warning << std::endl;

		check(config.warnings.empty(), "nothing is wrong with the catalog");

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

		// What RetroArch is known to start with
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
		check(command == expected, "RetroArch is started as it always was: " + command);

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
	}
}

int main(int argc, char** argv)
{
	testCatalog();
	testFiles();
	testWritten();
	testShipped(argc > 1 ? argv[1] : "resources/catalog.xml");

	std::cout << (sChecked - sFailed) << "/" << sChecked << " checks" << std::endl;
	return sFailed == 0 ? 0 : 1;
}
