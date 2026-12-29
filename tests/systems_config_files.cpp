// What the app does with the files of the consoles and of the emulators: which ones it writes, which ones it
// reads, and what is left when one of them is deleted (or left empty, or half written).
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

// (of all the paths of the frontend there is only one here: the folder of the configuration of the user)
Paths::Paths()
{
	const char* home = getenv("RS_TEST_HOME");
	mUserEmulationStationPath = std::string(home == nullptr ? "/tmp" : home) + "/.emulationstation";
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
		return Paths::getUserEmulationStationPath() + "/config";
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
		const std::string command = "rm -rf '" + Paths::getUserEmulationStationPath() + "'";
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

	// The consoles of stock, as the files that the app writes say them
	const char* const ONE_CONSOLE = R"(
testsystem:
  name: Test System
  manufacturer: Test
  release: 1990
  type: console
  extensions: .test
  emulators:
    libretro:
      default: snes9x
      cores: snes9x
)";

	void testNothingAtAll()
	{
		// (the first start of a new installation: there is no folder, and no file)
		start();

		check(consoles() > 0, "a new installation has its consoles");
		check(emulators() > 0, "a new installation has its emulators");
		check(logged("written from the ones of stock"), "the file was written by the app");
		check(logged("0-broken.yml") == false, "nothing is said about a file that is not there");

		// (the two files are there, and the folders of the drop-ins too)
		check(Utils::FileSystem::isRegularFile(file("systems.yml")), "systems.yml is there");
		check(Utils::FileSystem::isRegularFile(file("emulators.yml")), "emulators.yml is there");
		check(Utils::FileSystem::isDirectory(file("systems.yml.d")), "systems.yml.d is there");
		check(Utils::FileSystem::isDirectory(file("consoles.yml.d")), "consoles.yml.d is there");
		check(Utils::FileSystem::isDirectory(file("emulators.yml.d")), "emulators.yml.d is there");

		// (and what they say is the same as what is compiled in: they are the ones of stock)
		check(readFile(file("systems.yml")).find("Generated by Retrostation") != std::string::npos, "systems.yml says it was written by the app");
		check(readFile(file("emulators.yml")).find("Generated by Retrostation") != std::string::npos, "emulators.yml says it was written by the app");

		sStockConsoles = consoles();
		sStockEmulators = emulators();
	}

	void testSecondStart()
	{
		// (what was written is read and kept: it is not written again on every start)
		const std::string systems = readFile(file("systems.yml"));
		const std::string emulatorsText = readFile(file("emulators.yml"));
		const std::string version = SystemsConfigFiles::version();

		start();

		check(consoles() == sStockConsoles && emulators() == sStockEmulators, "the second start has the same consoles");
		check(!logged("written from the ones of stock"), "the files are not written again on every start");
		check(readFile(file("systems.yml")) == systems, "systems.yml is the same file");
		check(readFile(file("emulators.yml")) == emulatorsText, "emulators.yml is the same file");
		check(SystemsConfigFiles::version() == version, "what the files say is the same (es_systems.cfg is not made again)");
	}

	void testDeleted()
	{
		// (a file that goes away comes back, with the consoles and the emulators of stock)
		deleteFile(file("systems.yml"));
		start();

		check(consoles() == sStockConsoles, "systems.yml comes back when it is deleted");
		check(emulators() == sStockEmulators, "and the emulators are still there");

		deleteFile(file("emulators.yml"));
		start();

		check(emulators() == sStockEmulators, "emulators.yml comes back when it is deleted");
		check(consoles() == sStockConsoles, "and no console is left out for it");

		// (even when the whole folder goes: a new installation again)
		removeEverything();
		start();

		check(consoles() == sStockConsoles && emulators() == sStockEmulators, "the folder itself comes back");
	}

	void testLeftEmpty()
	{
		// (a file that was left empty, or half written, gives nothing: it is written again from the ones of stock)
		writeFile(file("systems.yml"), "");
		start();

		check(consoles() == sStockConsoles, "an empty systems.yml gives the consoles of stock");
		check(readFile(file("systems.yml")).find("Generated by Retrostation") != std::string::npos, "and it is written again");

		writeFile(file("systems.yml"), "snes: [\n");
		start();

		check(consoles() == sStockConsoles, "a systems.yml that cannot be read gives the consoles of stock");
		check(logged("left out"), "and it is said in the log");

		writeFile(file("emulators.yml"), "# nothing\n");
		start();

		check(emulators() == sStockEmulators, "an emulators.yml without emulators is written again");
		check(consoles() == sStockConsoles, "and no console is left out for it");
	}

	void testDropIns()
	{
		// (a console added in a drop-in: it is there, and what the files say changes, which is what makes
		// es_systems.cfg be made again)
		const std::string version = SystemsConfigFiles::version();

		writeFile(file("systems.yml.d/10-mine.yml"), ONE_CONSOLE);
		start();

		check(consoles() == sStockConsoles + 1, "a console added in a drop-in is detected");
		check(SystemsConfigFiles::version() != version, "the version changes when a drop-in is added");

		// (and it goes away when the drop-in does)
		deleteFile(file("systems.yml.d/10-mine.yml"));
		start();

		check(consoles() == sStockConsoles, "the console goes away with its drop-in");
		check(SystemsConfigFiles::version() == version, "and the version is the one of before");

		// (a drop-in that cannot be read is left out, and the consoles of the others are there)
		writeFile(file("systems.yml.d/20-broken.yml"), "snes:\n  name: x\n   bad: indent\n");
		start();

		check(consoles() == sStockConsoles, "a drop-in that cannot be read does not take the consoles away");
		check(logged("20-broken.yml"), "and the log says which one was left out");

		deleteFile(file("systems.yml.d/20-broken.yml"));
	}

	// A systems.yml written by the person (it does not say it was written by the app)
	const char* const MINE = R"(# mine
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

	void testFileOfThePerson()
	{
		// (a file that the app did not write is of the person: it is read as it is, and it is not written over)
		const std::string mine = MINE;

		writeFile(file("systems.yml"), mine);
		start();

		check(consoles() == 1, "the file of the person is the one that says what consoles there are");
		check(SystemsConfigFiles::config().consoles[0].name == "snes", "and it is the console it writes");
		check(readFile(file("systems.yml")) == mine, "the file of the person is not written over");
		check(emulators() == sStockEmulators, "the emulators are the ones of stock");

		// (an old stock: the app was updated, and the file that it wrote is the one of the version before)
		writeFile(file("systems.yml"), "# Generated by Retrostation: stock=\"0000000000000000\"\n" + mine.substr(7));
		start();

		check(readFile(file("systems.yml")).find("stock=\"0000000000000000\"") == std::string::npos, "a file of an older version of the app is written again");

		// (and the file of stock is the one that is left)
		deleteFile(file("systems.yml"));
		start();
		check(consoles() == sStockConsoles, "and the consoles of stock are back");

		// (what is wrong is the file of the emulators: the one of the person is kept as it is, and it is read with the
		// emulators of stock, which is what makes its console be there)
		writeFile(file("systems.yml"), mine);
		writeFile(file("emulators.yml"), "# nothing\n");
		start();

		check(readFile(file("systems.yml")) == mine, "the systems.yml of the person is not written over for the emulators");
		check(emulators() == sStockEmulators, "the emulators come back");
		check(consoles() == 1, "and the console of the person is read with them");
	}

	void testCannotWrite()
	{
		if (geteuid() == 0)
		{
			printf("(the test of a folder that cannot be written needs a user that is not root: skipped)\n");
			return;
		}

		// (the folder cannot be written and the files are not there: the ones of stock are used as they are)
		removeEverything();
		Utils::FileSystem::createDirectory(Paths::getUserEmulationStationPath());
		::mkdir(configurationFolder().c_str(), 0555);
		start();

		check(consoles() == sStockConsoles, "without a folder to write in, the consoles of stock are still there");
		check(emulators() == sStockEmulators, "and the emulators too");
		check(logged("cannot be written"), "and the log says why");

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
	testDeleted();
	testLeftEmpty();
	testDropIns();
	testFileOfThePerson();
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
