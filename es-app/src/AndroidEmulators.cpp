#ifdef __ANDROID__

#include <sstream>
#include "AndroidEmulators.h"
#include "AndroidApps.h"

#include "FileData.h"
#include "Gamelist.h"
#include "LocaleES.h"
#include "Log.h"
#include "Paths.h"
#include "Settings.h"
#include "SystemData.h"
#include "CollectionSystemManager.h"
#include "romm/RommPlaySessions.h"
#include "platform/android/AndroidBridge.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "Library.h"

#include <pugixml.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <ctime>
#include <map>
#include <regex>
#include <set>
#include <thread>
#include <vector>

namespace
{
	const char* const COMMAND = "android-emulator";
	const char* const ALTERNATIVE_SEPARATOR = " ;; ";

	struct Rename
	{
		std::string core;
		std::string hardware; // empty: any
		std::string file;
	};

	struct AndroidEmulator
	{
		std::string name;
		std::string label;
		std::vector<std::string> launches;
		std::vector<Rename> renames;

		// an alias: it plays with the launches of another emulator, with this core
		std::string aliasOf;
		std::string aliasCore;
	};

	struct Preference
	{
		std::string system;
		std::string emulator;
		std::string core;
		std::string extension; // empty: the ones the system has
	};

	struct Catalog
	{
		std::string version;
		std::vector<AndroidEmulator> emulators;
		std::vector<Preference> preferences;

		const AndroidEmulator* find(const std::string& name) const
		{
			for (const AndroidEmulator& emulator : emulators)
				if (emulator.name == name)
					return &emulator;

			return nullptr;
		}
	};

	// The one in the configuration folder, if there is, or the one that ships with the app
	std::string catalogPath()
	{
		const std::string user = Paths::getUserEmulationStationPath() + "/android_emulators.xml";
		if (Utils::FileSystem::exists(user))
			return user;

		return ResourceManager::getInstance()->getResourcePath(":/android_emulators.xml");
	}

	const Catalog& catalog()
	{
		static Catalog sCatalog;
		static bool sLoaded = false;
		if (sLoaded)
			return sCatalog;

		sLoaded = true;

		const std::string path = catalogPath();
		pugi::xml_document doc;
		if (path.empty() || !doc.load_file(path.c_str()))
		{
			LOG(LogError) << "AndroidEmulators: cannot read " << path;
			return sCatalog;
		}

		pugi::xml_node root = doc.child("androidEmulators");
		sCatalog.version = root.attribute("version").as_string();

		for (pugi::xml_node node = root.child("emulator"); node; node = node.next_sibling("emulator"))
		{
			AndroidEmulator emulator;
			emulator.name = node.attribute("name").as_string();
			emulator.label = node.attribute("label").as_string(emulator.name.c_str());

			for (pugi::xml_node launch = node.child("launch"); launch; launch = launch.next_sibling("launch"))
				emulator.launches.push_back(Utils::String::trim(launch.text().get()));

			for (pugi::xml_node rename = node.child("rename"); rename; rename = rename.next_sibling("rename"))
				emulator.renames.push_back({ rename.attribute("core").as_string(), rename.attribute("hardware").as_string(), rename.attribute("file").as_string() });

			if (!emulator.name.empty() && !emulator.launches.empty())
				sCatalog.emulators.push_back(emulator);
		}

		for (pugi::xml_node node = root.child("alias"); node; node = node.next_sibling("alias"))
		{
			AndroidEmulator alias;
			alias.name = node.attribute("name").as_string();
			alias.aliasOf = node.attribute("emulator").as_string();
			alias.aliasCore = node.attribute("core").as_string();

			if (!alias.name.empty() && sCatalog.find(alias.aliasOf) != nullptr)
				sCatalog.emulators.push_back(alias);
		}

		for (pugi::xml_node node = root.child("prefer"); node; node = node.next_sibling("prefer"))
			sCatalog.preferences.push_back({ node.attribute("system").as_string(), node.attribute("emulator").as_string(), node.attribute("core").as_string(), node.attribute("extension").as_string() });

		LOG(LogInfo) << "AndroidEmulators: " << sCatalog.emulators.size() << " emulators from " << path;
		return sCatalog;
	}

	// The file of the core in the Android build of the emulator that plays libretro cores
	std::string coreFile(const AndroidEmulator& emulator, const std::string& core, const std::string& hardware)
	{
		for (const Rename& rename : emulator.renames)
			if (rename.core == core && (rename.hardware.empty() || rename.hardware == hardware))
				return rename.file;

		return core;
	}

	// The path in the form that the commands of the launcher take (a shell would take it the same way)
	std::string escaped(const std::string& path)
	{
		return Utils::FileSystem::getEscapedPath(path);
	}

	// The text as one word of a command line (ShellWords on the Kotlin side takes it back)
	// The title ID of a game of PS Vita (PCSE00000), which is what its emulator starts: in the name, as Retrobox has it, or
	// written in the file, as ES-DE has it. Empty without one.
	std::string titleId(const std::string& path)
	{
		char start[256] = {};
		std::ifstream(path, std::ios::binary).read(start, sizeof(start) - 1);

		for (const std::string& text : { Utils::FileSystem::getFileName(path), std::string(start, sizeof(start)) })
		{
			std::smatch match;
			if (std::regex_search(text, match, std::regex("[A-Z]{4}[0-9]{5}")))
				return match.str();
		}

		return "";
	}

	// The game that was started and whose end has not been seen
	struct Session
	{
		bool active = false;
		std::string systemName;
		std::string path;

		// Whether it is known that it is open: it was started now, or its process was seen (see probeProcess)
		bool confirmed = true;

		// With the usage access: when the emulator was in front and whether it is still there is read
		// from the system, by the package of the emulator
		bool usage = false;
		std::string package;
		long long launchedMillis = 0;
		long countedSeconds = 0; // what has been added to the time played of the game
		time_t checkedAt = 0;

		// Without it: the time this app was behind another one
		bool goingToGame = true; // the next app that takes the screen is the emulator
		time_t leftAt = 0; // when this app went behind the emulator; 0 while it has not
	};

	Session sSession;

	const double PROBE_EVERY_SECONDS = 3.0;
	const long long PROBE_AFTER_LAUNCH_MILLIS = 5000; // the emulator takes a while to have its process
	std::atomic<bool> sProbing(false);
	std::atomic<long long> sProbeLaunch(0); // the launch the answer is about
	std::atomic<int> sProbeResult(-1);	  // -1: no answer yet
	time_t sProbedAt = 0;

	// A game that is open outlives this process: the system ends the frontend when it likes (and this app ends it
	// itself when its activity is destroyed), while the emulator keeps going. What identifies the session is kept in
	// a file, and the next start finds the game again and adds what the emulator was in front in the meantime.
	// Only with the usage access or the root mode: without them nothing is known about the emulator.
	const char* SESSION_FILE = "android_session.txt";

	// A session older than this is not picked up again: after that long the emulator has most likely been used for
	// something else, and the time in front would not be of this game (with root it is seen whether it is still open)
	const long long RESTORE_MAX_AGE_MILLIS = 12LL * 60 * 60 * 1000;

	std::string sessionFile()
	{
		return Paths::getUserEmulationStationPath() + "/" + SESSION_FILE;
	}

	void saveSession()
	{
		if (!sSession.active)
			return;

		std::ofstream out(sessionFile(), std::ios::trunc);
		out << sSession.systemName << '\n' << sSession.path << '\n' << sSession.package << '\n'
			<< sSession.launchedMillis << '\n' << sSession.countedSeconds << '\n';
	}

	// Under this the session is a launch that did not work, not a game
	const long MINIMUM_PLAYED_SECONDS = 10;

	// How often the system is asked while the frontend is in front and a game is open
	const double CHECK_EVERY_SECONDS = 5.0;

	// The types of the events of the system (UsageEvents.Event)
	const long long EVENT_RESUMED = 1;
	const long long EVENT_PAUSED = 2;
	const long long EVENT_STOPPED = 23;
	const long long EVENT_DESTROYED = 24; // not in the public list of constants

	long long nowMillis()
	{
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	}

	struct Foreground
	{
		long long millis = 0; // time in front
		bool inFront = false;
		bool gone = false; // it had activities, and all of them were ended
		std::string types; // what was seen, for the log
	};

	// The events are (type, time, activity), oldest first. An emulator can have several activities, and the end of one that is
	// already behind another (the first screen, the list of games) says nothing about the game
	Foreground readForeground(const std::vector<long long>& events, long long now)
	{
		Foreground result;
		long long resumedAt = -1;
		std::set<long long> resumed, alive;
		std::map<long long, int> seen;

		for (size_t i = 0; i + 2 < events.size(); i += 3)
		{
			const long long type = events[i];
			const long long time = events[i + 1];
			const long long activity = events[i + 2];
			seen[type]++;

			if (type == EVENT_RESUMED)
			{
				if (resumed.empty())
					resumedAt = time;
				resumed.insert(activity);
				alive.insert(activity);
			}
			else if (type == EVENT_PAUSED || type == EVENT_STOPPED || type == EVENT_DESTROYED)
			{
				if (resumed.erase(activity) > 0 && resumed.empty())
					result.millis += time - resumedAt;
				if (type == EVENT_DESTROYED)
					alive.erase(activity);
			}
		}

		result.inFront = !resumed.empty();
		result.gone = alive.empty() && seen.count(EVENT_RESUMED) > 0;
		if (result.inFront)
			result.millis += now - resumedAt;

		for (const auto& one : seen)
			result.types += (result.types.empty() ? "" : ", ") + std::to_string(one.first) + "x" + std::to_string(one.second);

		return result;
	}

	FileData* findGame(const Session& session)
	{
		SystemData* system = SystemData::getSystem(session.systemName);
		FileData* game = (system != nullptr && system->getRootFolder() != nullptr) ? system->getRootFolder()->FindByPath(session.path) : nullptr;
		return (game != nullptr && game->getType() == GAME) ? game : nullptr;
	}

	struct Played
	{
		Session session;
		long seconds;
		time_t start, end;
	};

	std::vector<Played> sToAdd; // what was played before the library was read, which is where it goes (see update)

	// Adds time played to the game (and tells RomM). The lists may have been rebuilt since the launch, so the
	// game is looked for again.
	void addPlayTime(const Session& session, long seconds, time_t start, time_t end)
	{
		if (Library::pending())
		{
			sToAdd.push_back({ session, seconds, start, end });
			return;
		}

		FileData* game = findGame(session);
		if (game == nullptr)
		{
			LOG(LogWarning) << "AndroidEmulators: the game is not in the list anymore: " << session.path;
			return;
		}

		LOG(LogInfo) << "AndroidEmulators: " << session.path << " played for " << seconds << " seconds";

		const long total = game->getMetadata().getInt(MetaDataId::GameTime) + seconds;
		game->setMetadata(MetaDataId::GameTime, std::to_string(total));
		Romm::RommPlaySessions::record(game->getPath(), start, end);
		CollectionSystemManager::get()->refreshCollectionSystems(game);
		saveToGamelistRecovery(game);
	}

	const int ROOT_UNKNOWN = 0, ROOT_ASKING = 1, ROOT_GIVEN = 2, ROOT_REFUSED = 3;
	std::atomic<int> sRoot(ROOT_UNKNOWN);
	std::atomic<int> sRootGeneration(0); // a switch of the mode while the answer is awaited makes it stale

	// How long a launch waits for the answer of the root manager
	const int ROOT_WAIT_MILLIS = 3000;

	// The emulators are seen with root, or they will be as soon as the root manager answers: it is their processes that say
	// whether the game is over (see probeProcess), and nothing else
	bool followsProcesses()
	{
		return AndroidEmulators::canClose() || (Settings::getInstance()->getBool("AndroidRootMode") && sRoot.load() == ROOT_ASKING);
	}

	void endSession()
	{
		sSession = Session();
		std::remove(sessionFile().c_str());
	}

	// With the usage access: adds what the emulator was in front since the last time, and (without root) ends the session if
	// the emulator is gone.
	void refresh()
	{
		sSession.checkedAt = time(nullptr);

		const long long now = nowMillis();
		const Foreground front = readForeground(AndroidBridge::usageEvents(sSession.package, sSession.launchedMillis), now);
		// It is read every few seconds: only a change is worth a line
		static std::string lastReport;
		std::ostringstream report;
		report << sSession.package << " was in front " << (front.millis / 1000) << " seconds (events: "
			<< (front.types.empty() ? "none" : front.types) << (front.inFront ? "; in front now" : "") << (front.gone ? "; gone" : "") << ")";
		if (report.str() != lastReport)
		{
			lastReport = report.str();
			LOG(LogInfo) << "AndroidEmulators: " << lastReport;
		}

		// Under the minimum nothing is added: it may be a launch that did not work
		const long seconds = static_cast<long>(front.millis / 1000);
		if (seconds >= MINIMUM_PLAYED_SECONDS && seconds > sSession.countedSeconds)
		{
			const long extra = seconds - sSession.countedSeconds;
			addPlayTime(sSession, extra, static_cast<time_t>(now / 1000 - extra), static_cast<time_t>(now / 1000));
			sSession.countedSeconds = seconds;
			saveSession();
		}

		if (front.gone && !followsProcesses())
		{
			LOG(LogInfo) << "AndroidEmulators: " << sSession.package << " is closed, the game is over: " << sSession.path;
			endSession();
		}
	}
}

namespace AndroidEmulators
{
	const char* command()
	{
		return COMMAND;
	}

	bool isCommand(const std::string& launchCommand)
	{
		return Utils::String::startsWith(launchCommand, COMMAND);
	}

	bool supports(const std::string& emulator, const std::string& /*core*/)
	{
		return catalog().find(emulator) != nullptr;
	}

	std::string label(const std::string& emulator)
	{
		const AndroidEmulator* found = catalog().find(emulator);
		return found == nullptr || found->label.empty() ? emulator : found->label;
	}

	bool preferred(const std::string& system, std::string& emulator, std::string& core, std::string& extension)
	{
		for (const Preference& preference : catalog().preferences)
		{
			if (preference.system == system)
			{
				emulator = preference.emulator;
				core = preference.core;
				extension = preference.extension;
				return true;
			}
		}

		return false;
	}

	std::string version()
	{
		return catalog().version;
	}

	// What both kinds of game have in common: the one that is open is closed, the chain of commands is run and the
	// session of the new one starts. "label" is what the person is told when it cannot be started.
	static bool begin(FileData* source, const std::string& chain, const std::string& label, std::string& error)
	{
		// Another game is open: it is closed first (what was played is added)
		if (sSession.active)
		{
			LOG(LogInfo) << "AndroidEmulators: a game is open, it is closed before the next one starts";
			close();
		}

		const long long launchedMillis = nowMillis(); // (what the emulator does from here on is of this game)
		const int result = AndroidBridge::run(chain);
		if (result == 0)
		{
			// Looked up again when it ends: the lists may be rebuilt meanwhile
			sSession = Session();
			sSession.systemName = source->getSystem()->getName();
			sSession.path = source->getPath();
			sSession.package = AndroidBridge::lastLaunchedPackage();
			const bool access = AndroidBridge::hasUsageAccess();
			sSession.usage = !sSession.package.empty() && access;
			LOG(LogInfo) << "AndroidEmulators: package \"" << sSession.package << "\", usage access " << (access ? "given" : "not given");
			sSession.launchedMillis = launchedMillis;
			sSession.checkedAt = time(nullptr);
			sSession.active = true;
			LOG(LogInfo) << "AndroidEmulators: play time from " << (sSession.usage ? "the usage of " + sSession.package : std::string("the time away from the frontend"));

			// (without them the game does not outlive the return to the frontend)
			if (sSession.usage || followsProcesses())
				saveSession();
			return true;
		}

		if (result == AndroidBridge::RESULT_NOT_FOUND)
			error = label + " " + _("IS NOT INSTALLED");
		else
			error = _("THE EMULATOR COULD NOT BE STARTED") + ": " + label;

		return false;
	}

	// Whether there is root for a launch: the answer is waited for if it is on its way, and it is asked for again if it was no
	// (when the device starts, this app is there before the root manager is ready)
	static bool rootForLaunch()
	{
		int refused = ROOT_REFUSED;
		sRoot.compare_exchange_strong(refused, ROOT_UNKNOWN);

		for (int waited = 0; !canClose() && followsProcesses() && waited < ROOT_WAIT_MILLIS; waited += 50)
			std::this_thread::sleep_for(std::chrono::milliseconds(50));

		return canClose();
	}

	bool launch(FileData* game, std::string& error)
	{
		FileData* source = game->getSourceFileData();
		SystemData* system = source != nullptr ? source->getSystem() : nullptr;
		if (system == nullptr)
		{
			error = _("THE GAME HAS NO SYSTEM");
			return false;
		}

		// An app that is a game: started like any app, and followed like the game of an emulator
		if (AndroidApps::isMarkedGame(source))
		{
			const std::string component = AndroidApps::componentOfMarked(source);
			LOG(LogInfo) << "AndroidEmulators: the app " << component << " as a game";
			return begin(source, "android-launch " + component, source->getName(), error);
		}

		const std::string emulatorName = source->getEmulator();
		std::string core = source->getCore();
		const AndroidEmulator* emulator = catalog().find(emulatorName);

		if (emulator == nullptr)
		{
			error = _("THERE IS NO WAY TO START THIS EMULATOR ON ANDROID") + ":\n" + emulatorName + "\n\n" + _("CHOOSE ANOTHER ONE IN THE OPTIONS OF THE GAME OR OF THE SYSTEM");
			return false;
		}

		// an alias plays with the launches of another emulator, and with its own core
		if (!emulator->aliasOf.empty())
		{
			core = emulator->aliasCore;
			emulator = catalog().find(emulator->aliasOf);
		}

		const std::string hardware = system->getSystemMetadata().hardwareType;
		const std::string file = coreFile(*emulator, core, hardware);
		const std::string rom = escaped(source->getPath());

		// RetroArch can be told to quit when it loses the focus (QUITFOCUS): it is how a game ends without root, as the
		// frontend cannot close it. With root the frontend closes it itself, and it must be able to stay behind to be
		// resumed (see resume).
		const bool keepsRunningBehind = rootForLaunch();

		std::string chain;
		for (const std::string& launch : emulator->launches)
		{
			std::string one = launch;
			if (keepsRunningBehind)
				one = Utils::String::replace(one, " -e QUITFOCUS true", "");
			one = Utils::String::replace(one, "%ROMURI%", "rom-uri:" + rom);
			one = Utils::String::replace(one, "%ROM%", rom);
			one = Utils::String::replace(one, "%COREFILE%", file);
			one = Utils::String::replace(one, "%CORE%", core);
			one = Utils::String::replace(one, "%SYSTEM%", system->getName());
			if (one.find("%TITLEID%") != std::string::npos)
			{
				const std::string id = titleId(source->getPath());
				if (id.empty())
				{
					error = _("THE TITLE ID OF THE GAME IS MISSING. IT GOES IN THE NAME OF ITS FILE:") + "\n" + "Game [PCSE00000].psvita";
					return false;
				}
				one = Utils::String::replace(one, "%TITLEID%", id);
			}

			// Whether or not the frontend started it, an emulator that is open does not take the new game: RetroArch closes
			// itself or hangs, depending on its version
			if (keepsRunningBehind)
				one = "android-fresh " + one;

			if (!chain.empty())
				chain += ALTERNATIVE_SEPARATOR;
			chain += one;
		}

		LOG(LogInfo) << "AndroidEmulators: " << emulator->label << " for " << source->getPath() << " (" << emulatorName << "/" << core << ")";

		return begin(source, chain, emulator->label, error);
	}

	void onBackground()
	{
		if (sSession.active && sSession.goingToGame)
		{
			sSession.goingToGame = false;
			sSession.leftAt = time(nullptr);
			LOG(LogInfo) << "AndroidEmulators: behind another app, the game is on: " << sSession.path;
		}
	}

	void onForeground()
	{
		if (!sSession.active)
			return;

		sProbedAt = 0; // (it is asked for now)

		// The emulator may be in front or gone: the system says
		if (sSession.usage)
		{
			refresh();
			return;
		}

		if (sSession.leftAt == 0)
		{
			LOG(LogInfo) << "AndroidEmulators: in front again, but it never went behind (the game was started, nothing to count)";
			return;
		}

		// Without the usage access what counts is the time away, and without root the session ends here
		const time_t start = sSession.leftAt;
		const time_t end = time(nullptr);
		const long seconds = static_cast<long>(difftime(end, start));
		const Session session = sSession;
		sSession.leftAt = 0;
		if (!followsProcesses())
			endSession();

		if (seconds < MINIMUM_PLAYED_SECONDS)
		{
			LOG(LogInfo) << "AndroidEmulators: back after " << seconds << " seconds, under the minimum: not counted";
			return;
		}

		addPlayTime(session, seconds, start, end);
	}

	// With root the emulator can be seen: its process is asked for every few seconds (off the main thread: "su"
	// takes a moment). When it is gone the game is over, whatever the way it was closed.
	void probeProcess()
	{
		if (!sSession.active || sSession.package.empty() || !canClose())
			return;

		// The answer of the last probe
		const int result = sProbeResult.load();
		if (result != -1 && !sProbing.load())
		{
			sProbeResult = -1;
			if (sProbeLaunch.load() == sSession.launchedMillis)
			{
				if (result == 0)
					sSession.confirmed = true;
				else if (result == AndroidBridge::RESULT_NOT_FOUND)
				{
					LOG(LogInfo) << "AndroidEmulators: " << sSession.package << " is not open, the game is over: " << sSession.path;
					if (sSession.usage)
						refresh(); // what was played until now
					endSession();
					return;
				}
			}
		}

		if (sProbing.load() || nowMillis() - sSession.launchedMillis < PROBE_AFTER_LAUNCH_MILLIS ||
			difftime(time(nullptr), sProbedAt) < PROBE_EVERY_SECONDS)
			return;

		sProbedAt = time(nullptr);
		sProbing = true;
		const std::string package = sSession.package;
		const long long launch = sSession.launchedMillis;
		std::thread([package, launch]
		{
			const int answer = AndroidBridge::run("android-alive " + package);
			sProbeLaunch = launch;
			sProbeResult = answer;
			sProbing = false;
		}).detach();
	}

	void update()
	{
		if (!sToAdd.empty() && !Library::pending())
		{
			for (const Played& played : sToAdd)
				addPlayTime(played.session, played.seconds, played.start, played.end);
			sToAdd.clear();
		}

		probeProcess();

		if (sSession.active && sSession.usage && difftime(time(nullptr), sSession.checkedAt) >= CHECK_EVERY_SECONDS)
			refresh();
	}

	bool close()
	{
		if (!sSession.active)
			return false;

		const std::string package = sSession.package;

		// What was played until now counts
		if (sSession.usage)
			refresh();

		if (!package.empty())
		{
			LOG(LogInfo) << "AndroidEmulators: closing " << package << ", the game is over: " << sSession.path;
			if (!canClose())
				AndroidBridge::run("android-kill " + package);
			else if (AndroidBridge::run("android-stop " + package) != 0)
				return false;
		}

		endSession();
		return true;
	}

	bool canClose()
	{
		if (!Settings::getInstance()->getBool("AndroidRootMode"))
			return false;

		int state = sRoot.load();
		if (state == ROOT_UNKNOWN && sRoot.compare_exchange_strong(state, ROOT_ASKING))
		{
			// "su" waits for the user: not on the thread of the interface
			const int generation = sRootGeneration.load();
			std::thread([generation]
			{
				const int answer = AndroidBridge::run("android-root-test") == 0 ? ROOT_GIVEN : ROOT_REFUSED;
				if (generation == sRootGeneration.load())
					sRoot = answer;
			}).detach();
		}

		return sRoot.load() == ROOT_GIVEN;
	}

	void rootModeChanged()
	{
		sRootGeneration++;
		sRoot = ROOT_UNKNOWN;
	}

	bool isOpen()
	{
		return sSession.active && sSession.confirmed && canClose();
	}

	bool current(std::string& systemName, std::string& path)
	{
		if (!isOpen())
			return false;

		systemName = sSession.systemName;
		path = sSession.path;
		return true;
	}

	bool resume()
	{
		if (!isOpen() || sSession.package.empty())
			return false;

		LOG(LogInfo) << "AndroidEmulators: bringing " << sSession.package << " back to the front";
		sSession.goingToGame = true;
		if (AndroidBridge::run("android-resume " + sSession.package) == 0)
			return true;

		// (there is nothing to go back to)
		endSession();
		return false;
	}

	bool isRunning(FileData* game)
	{
		if (!isOpen() || game == nullptr)
			return false;

		FileData* source = game->getSourceFileData();
		return source != nullptr && source->getSystem() != nullptr &&
			source->getSystem()->getName() == sSession.systemName && source->getPath() == sSession.path;
	}

	void restore()
	{
		const bool root = followsProcesses(); // (root is asked for now: the answer is there for the first launch)

		std::ifstream in(sessionFile());
		if (!in)
			return;

		Session session;
		std::getline(in, session.systemName);
		std::getline(in, session.path);
		std::getline(in, session.package);
		in >> session.launchedMillis >> session.countedSeconds;

		const bool complete = !in.fail() && !session.systemName.empty() && !session.path.empty() && !session.package.empty();
		in.close();

		session.usage = AndroidBridge::hasUsageAccess();
		if (!complete || (!root && (!session.usage || nowMillis() - session.launchedMillis > RESTORE_MAX_AGE_MILLIS)))
		{
			LOG(LogInfo) << "AndroidEmulators: the game that was open is not picked up again: " << session.path;
			endSession();
			return;
		}

		session.active = true;
		session.confirmed = false; // (its process says it: the emulator may have ended too)
		session.goingToGame = false;
		session.checkedAt = time(nullptr);
		sSession = session;
		LOG(LogInfo) << "AndroidEmulators: the game that was open is picked up again: " << session.path << " (" << session.countedSeconds << " seconds counted)";

		// What the emulator was in front while this app was gone
		if (sSession.usage)
			refresh();
	}
}

#endif // __ANDROID__
