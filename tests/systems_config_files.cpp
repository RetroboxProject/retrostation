// What the screen of the consoles and of the emulators does to the files of the user (see SystemsConfigFiles.h), with the
// catalog of the repository.
//
//   RS_TEST_HOME=FOLDER systems_config_files CATALOG
#include "Log.h"
#include "Paths.h"
#include "systems/Catalog.h"
#include "systems/SystemsConfigFiles.h"
#include "utils/FileSystemUtil.h"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace
{
	using SystemsConfig::Console;

	std::string sCatalog;
	int sFailed = 0;
	int sChecked = 0;

	void check(bool condition, const std::string& what)
	{
		sChecked++;
		if (condition)
			return;

		sFailed++;
		printf("FAILED: %s\n", what.c_str());
	}

	std::string readFile(const std::string& path)
	{
		std::ifstream stream(path, std::ios::in | std::ios::binary);
		std::stringstream content;
		content << stream.rdbuf();
		return content.str();
	}

	// A file put there by hand, and the lists read again
	void put(const std::string& path, const std::string& text)
	{
		Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(path));
		std::ofstream(path) << text;
		SystemsConfigFiles::reload();
	}

	const Console* console(const std::string& name)
	{
		return SystemsConfigFiles::config().findConsole(name);
	}
}

// (the log of the frontend needs the rest of it)
LogLevel Log::mReportingLevel = LogError;
bool Log::mEnabled = false;
Log::Log(LogLevel level) : mLevel(level) {}
Log::~Log() {}
std::ostringstream& Log::stream()
{
	static std::ostringstream stream;
	return stream;
}

std::string Catalog::text()
{
	return sCatalog;
}

int main(int, char** argv)
{
	sCatalog = readFile(argv[1]);
	const std::string systems = Paths::getDataPath() + "/systems/";
	const std::string emulators = Paths::getDataPath() + "/emulator_defs/";
	std::string error;

	const size_t shipped = SystemsConfigFiles::config().consoles.size();
	check(shipped > 100, "the consoles of the catalog are there");
	check(Utils::FileSystem::isDirectory(systems), "there is a folder to put them in");

	// by hand, in any folder
	put(systems + "sega/sonichacks.yaml", "sonichacks:\n  fullname: Sonic hacks\n  extension: [.md]\n  android: [picodrive_libretro]\n");
	check(console("sonichacks") != nullptr && SystemsConfigFiles::config().consoles.size() == shipped + 1, "a console is added by hand");

	// from the screen
	check(SystemsConfigFiles::setDefaultEmulator("snes", "bsnes_libretro", error), "the emulator of a console is chosen: " + error);
	check(readFile(systems + "snes.yaml") == "snes:\n  android_default: bsnes_libretro\n", "and it is all that its file says");
	check(!SystemsConfigFiles::setDefaultEmulator("snes", "ppsspp", error), "not one that does not play it");

	Console changed = *console("sonichacks");
	changed.fullName = "Hacks";
	check(SystemsConfigFiles::save(changed, error) && console("sonichacks")->fullName == "Hacks", "a console is changed: " + error);
	check(!Utils::FileSystem::exists(systems + "sonichacks.yaml"), "in the file that it had");

	changed.name = "hacks";
	check(SystemsConfigFiles::rename("sonichacks", changed, error), "a console of the user gets another name: " + error);
	check(console("hacks") != nullptr && console("sonichacks") == nullptr && !Utils::FileSystem::exists(systems + "sega/sonichacks.yaml"), "and the old file goes away");

	changed.name = "a/b";
	check(!SystemsConfigFiles::save(changed, error) && !error.empty(), "a name that is not one of a file");

	// taken out
	check(SystemsConfigFiles::remove("hacks", true, error) && !Utils::FileSystem::exists(systems + "hacks.yaml"), "one of the user is deleted: " + error);
	check(SystemsConfigFiles::remove("snes", true, error) && console("snes") == nullptr, "one of the catalog is hidden: " + error);
	check(readFile(systems + "snes.yaml") == "snes:\n  deleted: true\n", "its file says it");
	Utils::FileSystem::removeFile(systems + "snes.yaml");
	SystemsConfigFiles::reload();
	check(console("snes") != nullptr && console("snes")->preferred() == "snes9x_libretro", "without the file it is as it came");

	SystemsConfigFiles::remove("snes", true, error);
	Console again;
	again.name = "snes";
	again.emulators = { "bsnes_libretro" };
	check(SystemsConfigFiles::save(again, error) && console("snes") != nullptr, "one that was hidden can be added again: " + error);

	// the emulators
	SystemsConfig::Emulator mine;
	mine.name = "mine";
	mine.label = "Mine";
	mine.command = "android-am start -n a.b/.C ;; android-am start -n d.e/.F";
	check(SystemsConfigFiles::save(mine, error) && SystemsConfigFiles::config().findEmulator("mine")->alternatives().size() == 2, "an emulator is added: " + error);
	check(SystemsConfigFiles::remove("mine", false, error) && !Utils::FileSystem::exists(emulators + "mine.yaml"), "and deleted: " + error);
	check(SystemsConfigFiles::remove("snes9x_libretro", false, error) && SystemsConfigFiles::config().findEmulator("snes9x_libretro") == nullptr, "a core is hidden: " + error);

	printf("%d/%d checks\n", sChecked - sFailed, sChecked);
	return sFailed == 0 ? 0 : 1;
}
