// What the app does with the files of the consoles and of the emulators: where the drop-ins go, what they say
// over the ones of stock, what an entry that is taken out leaves, and what the screen of the consoles and of
// the emulators writes.
//
// SystemsConfigFiles is compiled here against a log of its own and against the file system of the machine the
// test runs in, so that the folder of the configuration can be emptied, a file can be deleted, and the app can
// be started again: that is where the files of stock come in.
//
//   tests/systems-config.sh
#include "systems/SystemsConfigFiles.h"

#include "Log.h"
#include "Paths.h"
#include "utils/FileSystemUtil.h"

#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// ---- the log: what the app would write, kept to be looked at ------------------------------------------------

namespace
{
	std::vector<std::string> sLog;
	std::ostringstream sStream;

	bool logged(const std::string& text)
	{
		for (const std::string& line : sLog)
			if (line.find(text) != std::string::npos)
				return true;

		return false;
	}
}

LogLevel Log::mReportingLevel = LogInfo;
bool Log::mEnabled = true;

Log::Log(LogLevel level) : mLevel(level)
{
}

Log::~Log()
{
	sLog.push_back(sStream.str());
	sStream.str("");
}

std::ostringstream& Log::stream()
{
	return sStream;
}

void Log::init(const std::string& name) { }
void Log::flush() { }
void Log::close() { }

// ---- the file system: the one of the machine (the FileSystemUtil of the frontend needs the rest of it) ------

Paths* Paths::_instance = nullptr;

// (of all the paths of the frontend there is only one here: the folder of the app, where config/ is)
Paths::Paths()
{
	const char* home = getenv("RS_TEST_HOME");
	mFrontendPath = std::string(home == nullptr ? "/tmp" : home) + "/retrostation";
}

namespace Utils
{
	namespace FileSystem
	{
		bool exists(const std::string& path, bool enableCache)
		{
			struct stat info;
			return stat(path.c_str(), &info) == 0;
		}

		bool isRegularFile(const std::string& path)
		{
			struct stat info;
			return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
		}

		bool isDirectory(const std::string& path)
		{
			struct stat info;
			return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
		}

		bool createDirectory(const std::string& path)
		{
			if (isDirectory(path))
				return true;

			std::string partial;

			for (size_t i = 0; i <= path.size(); i++)
			{
				if (i == path.size() || path[i] == '/')
				{
					if (!partial.empty() && partial != "/")
						::mkdir(partial.c_str(), 0755);
				}

				if (i < path.size())
					partial += path[i];
			}

			return isDirectory(path);
		}

		bool removeFile(const std::string& path)
		{
			return ::remove(path.c_str()) == 0;
		}

		bool renameFile(const std::string& from, const std::string& to, bool overWrite)
		{
			if (!overWrite && exists(to))
				return false;

			return ::rename(from.c_str(), to.c_str()) == 0;
		}

		void forgetFile(const std::string& path) { }

		std::string getParent(const std::string& path)
		{
			const size_t at = path.find_last_of('/');
			return at == std::string::npos ? "" : path.substr(0, at);
		}

		std::string getFileName(const std::string& path)
		{
			const size_t at = path.find_last_of('/');
			return at == std::string::npos ? path : path.substr(at + 1);
		}

		std::string getExtension(const std::string& path, bool withPoint)
		{
			const std::string name = getFileName(path);
			const size_t at = name.find_last_of('.');

			if (at == std::string::npos)
				return "";

			return withPoint ? name.substr(at) : name.substr(at + 1);
		}

		fileList getDirectoryFiles(const std::string& path)
		{
			fileList files;

			DIR* folder = opendir(path.c_str());
			if (folder == nullptr)
				return files;

			while (struct dirent* entry = readdir(folder))
			{
				const std::string name = entry->d_name;
				if (name == "." || name == "..")
					continue;

				FileInfo info;
				info.path = path + "/" + name;
				info.hidden = !name.empty() && name[0] == '.';
				info.directory = isDirectory(info.path);
				files.push_back(info);
			}

			closedir(folder);
			return files;
		}
	}
}

// ---- the test ----------------------------------------------------------------------------------------------

namespace
{
	int sChecks = 0;
	int sFailures = 0;

	size_t sStockConsoles = 0;
	size_t sStockEmulators = 0;

	void check(bool ok, const std::string& what)
	{
		sChecks++;

		if (!ok)
		{
			sFailures++;
			printf("FAILED: %s\n", what.c_str());
		}
	}

	std::string configurationFolder()
	{
		return Paths::getFrontendPath() + "/config";
	}

	std::string file(const char* name)
	{
		return configurationFolder() + "/" + name;
	}

	std::string readFile(const std::string& path)
	{
		std::ifstream stream(path, std::ios::in | std::ios::binary);
		std::stringstream content;
		content << stream.rdbuf();
		return content.str();
	}

	void writeFile(const std::string& path, const std::string& text)
	{
		Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(path));
		std::ofstream stream(path, std::ios::out | std::ios::trunc | std::ios::binary);
		stream << text;
	}

	void deleteFile(const std::string& path)
	{
		Utils::FileSystem::removeFile(path);
	}

	void removeEverything()
	{
		const std::string command = "rm -rf '" + Paths::getFrontendPath() + "'";
		if (system(command.c_str()) != 0)
			printf("(the folder of the test cannot be removed)\n");
	}

	// A start of the app: what was read is forgotten, the log with it, and the files are read again
	void start()
	{
		SystemsConfigFiles::reload();
		sLog.clear();
		SystemsConfigFiles::config(); // (it is what the app does when it starts)
	}

	size_t consoles()
	{
		return SystemsConfigFiles::config().consoles.size();
	}

	size_t emulators()
	{
		return SystemsConfigFiles::config().emulators.size();
	}

	// A console added by hand, in a file of the folder of the drop-ins
	const char* const ONE_CONSOLE = R"(<system>
	<name>testsystem</name>
	<fullname>Test System</fullname>
	<manufacturer>Test</manufacturer>
	<release>1990</release>
	<type>console</type>
	<extension>.test</extension>
	<emulators>
		<emulator name="snes9x_libretro" default="true"/>
	</emulators>
</system>
)";

	void testNothingAtAll()
	{
		// (the first start of a new installation: there is no folder, and no file)
		start();

		check(consoles() > 0, "a new installation has its consoles");
		check(emulators() > 0, "a new installation has its emulators");

		// (the folder of the configuration and the ones of the drop-ins are made, with what they are for)
		check(Utils::FileSystem::isDirectory(configurationFolder()), "the folder of the configuration is there");
		check(Utils::FileSystem::isDirectory(file("systems.xml.d")), "systems.xml.d is there");
		check(Utils::FileSystem::isDirectory(file("emulators.xml.d")), "emulators.xml.d is there");
		check(Utils::FileSystem::isRegularFile(file("systems.xml.d/README.md")), "systems.xml.d says what it is for");
		check(Utils::FileSystem::isRegularFile(file("emulators.xml.d/README.md")), "emulators.xml.d says what it is for");

		// (nothing of stock is written on the device: it is compiled in)
		check(!Utils::FileSystem::exists(file("systems.xml")), "systems.xml is not written");
		check(!Utils::FileSystem::exists(file("emulators.xml")), "emulators.xml is not written");

		sStockConsoles = consoles();
		sStockEmulators = emulators();
	}

	void testSecondStart()
	{
		const std::string version = SystemsConfigFiles::version();

		start();

		check(consoles() == sStockConsoles && emulators() == sStockEmulators, "the second start has the same consoles");
		check(SystemsConfigFiles::version() == version, "what the files say is the same (es_systems.cfg is not made again)");
		check(!Utils::FileSystem::isRegularFile(file("systems.xml")), "nothing is written on the device on every start");
	}

	void testDropIns()
	{
		// (a console added in a drop-in: it is there, and what the files say changes, which is what makes
		// es_systems.cfg be made again)
		const std::string version = SystemsConfigFiles::version();

		writeFile(file("systems.xml.d/10-mine.xml"), ONE_CONSOLE);
		start();

		check(consoles() == sStockConsoles + 1, "a console added in a drop-in is detected");
		check(SystemsConfigFiles::config().findConsole("testsystem") != nullptr, "and it is the one the file writes");
		check(SystemsConfigFiles::version() != version, "the version changes when a drop-in is added");

		// (and it goes away when the drop-in does)
		deleteFile(file("systems.xml.d/10-mine.xml"));
		start();

		check(consoles() == sStockConsoles, "the console goes away with its drop-in");
		check(SystemsConfigFiles::version() == version, "and the version is the one of before");

		// (a drop-in that cannot be read is left out, and the consoles of stock are there)
		writeFile(file("systems.xml.d/20-broken.xml"), "<systemList><system><name>x</name>");
		start();

		check(consoles() == sStockConsoles, "a drop-in that cannot be read does not take the consoles away");
		check(logged("20-broken.xml"), "and the log says which one was left out");

		deleteFile(file("systems.xml.d/20-broken.xml"));
		start();
	}

	void testTakeOut()
	{
		// (what the screen of the consoles and of the emulators does: an entry of stock is taken out, and the
		// file that is left says so, with its name)
		std::string error;
		check(SystemsConfigFiles::isStock("snes", true), "snes is one of the consoles of the app");
		check(SystemsConfigFiles::remove("snes", true, error), "snes can be taken out: " + error);
		start();

		check(SystemsConfigFiles::config().findConsole("snes") == nullptr, "the console is gone");
		check(consoles() == sStockConsoles - 1, "and only it");
		check(Utils::FileSystem::isRegularFile(file("systems.xml.d/snes.xml")), "the file of the entry is there");
		check(readFile(file("systems.xml.d/snes.xml")).find("<deleted>true</deleted>") != std::string::npos, "and it says it is deleted");

		// (an entry that is written again comes back)
		SystemsConfig::Console console;
		console.name = "snes";
		console.fullName = "Super Nintendo";
		console.type = "console";
		console.extensions = { ".smc" };
		console.emulators = { "snes9x_libretro" };

		check(SystemsConfigFiles::save(console, error), "it can be written again: " + error);
		start();

		const SystemsConfig::Console* back = SystemsConfigFiles::config().findConsole("snes");
		check(back != nullptr, "the console is back");
		check(back != nullptr && back->fullName == "Super Nintendo", "with what the file says");
		check(back != nullptr && back->preferred() == "snes9x_libretro", "and its emulator");

		deleteFile(file("systems.xml.d/snes.xml"));
		start();

		check(SystemsConfigFiles::config().findConsole("snes") != nullptr, "without the file, the one of stock is the one");
	}

	void testEmulatorOfYourOwn()
	{
		// (an emulator added by the screen, with a console that is played with it: the console is not there
		// until the emulator is, and it goes away with it)
		std::string error;

		SystemsConfig::Console console;
		console.name = "testsystem";
		console.fullName = "Test System";
		console.type = "console";
		console.extensions = { ".test" };
		console.emulators = { "myemulator" };

		check(SystemsConfigFiles::save(console, error), "the console can be written: " + error);
		start();

		check(SystemsConfigFiles::config().findConsole("testsystem") == nullptr, "a console that names an emulator that is not there is left out");
		check(logged("myemulator"), "and the log says why");

		SystemsConfig::Emulator emulator;
		emulator.name = "myemulator";
		emulator.label = "My emulator";
		emulator.command = "android-am start -n a.b/c -d %ROMURI%";

		check(SystemsConfigFiles::save(emulator, error), "the emulator can be written: " + error);
		start();

		check(SystemsConfigFiles::config().findEmulator("myemulator") != nullptr, "the emulator is there");
		check(SystemsConfigFiles::config().findConsole("testsystem") != nullptr, "and the console is played with it");
		check(emulators() == sStockEmulators + 1, "and only it was added");

		// (an emulator of stock that is taken out takes its consoles with it: they were only played with it)
		const size_t before = consoles();
		check(SystemsConfigFiles::remove("eden-emu", false, error), "an emulator can be taken out: " + error);
		start();

		check(SystemsConfigFiles::config().findEmulator("eden-emu") == nullptr, "it is gone");
		check(SystemsConfigFiles::config().findConsole("switch") == nullptr, "and the console that was only played with it too");
		check(consoles() == before - 1, "and only it");

		deleteFile(file("emulators.xml.d/eden-emu.xml"));
		deleteFile(file("emulators.xml.d/myemulator.xml"));
		deleteFile(file("systems.xml.d/testsystem.xml"));
		start();

		check(consoles() == sStockConsoles && emulators() == sStockEmulators, "with their files deleted, everything is back");
	}

	void testOrder()
	{
		// (two files that write the same entry: the one that comes first in alphabetical order wins)
		writeFile(file("systems.xml.d/00-mine.xml"), R"(<system>
	<name>testsystem</name>
	<fullname>First</fullname>
	<extension>.test</extension>
	<emulators>
		<emulator name="snes9x_libretro"/>
	</emulators>
</system>
)");

		writeFile(file("systems.xml.d/zz-mine.xml"), R"(<system>
	<name>testsystem</name>
	<fullname>Last</fullname>
	<extension>.test</extension>
	<emulators>
		<emulator name="snes9x_libretro"/>
	</emulators>
</system>
)");

		start();

		const SystemsConfig::Console* console = SystemsConfigFiles::config().findConsole("testsystem");
		check(console != nullptr && console->fullName == "First", "the first file in alphabetical order wins");

		deleteFile(file("systems.xml.d/00-mine.xml"));
		deleteFile(file("systems.xml.d/zz-mine.xml"));
		start();
	}

	void testCannotWrite()
	{
		if (geteuid() == 0)
		{
			printf("(the test of a folder that cannot be written needs a user that is not root: skipped)\n");
			return;
		}

		// (the folder cannot be written: the ones of stock are used as they are, and saving says why)
		removeEverything();
		Utils::FileSystem::createDirectory(Paths::getFrontendPath());
		::mkdir(configurationFolder().c_str(), 0555);
		start();

		check(consoles() == sStockConsoles, "without a folder to write in, the consoles of stock are still there");
		check(emulators() == sStockEmulators, "and the emulators too");

		SystemsConfig::Console console;
		console.name = "testsystem";
		console.fullName = "Test System";
		console.emulators = { "snes9x_libretro" };

		std::string error;
		check(!SystemsConfigFiles::save(console, error), "saving in a folder that cannot be written fails");
		check(!error.empty(), "and it says why: " + error);

		::chmod(configurationFolder().c_str(), 0755);
		removeEverything();
		start();
	}
}

int main()
{
	// (the folder of the test is thrown away, and made again by the app)
	removeEverything();

	testNothingAtAll();

	if (sStockConsoles == 0 || sStockEmulators == 0)
	{
		printf("FAILED: the files of stock give nothing\n");
		return 1;
	}

	testSecondStart();
	testDropIns();
	testTakeOut();
	testEmulatorOfYourOwn();
	testOrder();
	testCannotWrite();

	removeEverything();

	if (sFailures > 0)
	{
		printf("FAILED: %d of %d\n", sFailures, sChecks);
		return 1;
	}

	printf("ok: %d of %d\n", sChecks, sChecks);
	return 0;
}
