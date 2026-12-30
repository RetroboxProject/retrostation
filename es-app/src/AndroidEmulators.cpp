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
#include "systems/SystemsConfig.h"
#include "systems/SystemsConfigFiles.h"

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

	// The consoles and the emulators are the ones of config/systems.xml and config/emulators.xml (see
	// SystemsConfigFiles): what each emulator is started with, and which ones exist, is not written here.
	const SystemsConfig::Config& catalog()
	{
		return SystemsConfigFiles::config();
	}

	// The path in the form that the commands of the launcher take (a shell would take it the same way)
	std::string escaped(const std::string& path)
	{
		return Utils::FileSystem::getEscapedPath(path);
	}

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

	// The target of a game of ScummVM, which is what its app starts: it is written in the file of the game (a
	// .scummvm file with the short name that ScummVM knows it by, one per line). Empty without one.
	std::string scummvmTarget(const std::string& path)
	{
		std::ifstream file(path);
		std::string line;

		while (std::getline(file, line))
		{
			line = Utils::String::trim(line);
			if (!line.empty())
				return line;
		}

		return "";
	}

	// The game that was started and whose end has not been seen
	struct Session
	{
		bool active = false;
		std::string systemName;
		std::string path;

		// It is known that it is open (see probeProcess)
		bool confirmed = false;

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
	const long long EVENT_SHUTDOWN = 26; // of the device: nothing else says that what was in front ended (the battery was over)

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
			else if (type == EVENT_SHUTDOWN)
			{
				if (!resumed.empty())
					result.millis += time - resumedAt;
				resumed.clear();
				alive.clear();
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

	// What is open is seen without root: it is a setting, and a permission that can be given or taken at any time
	bool seesRunning()
	{
		if (!Settings::getInstance()->getBool("AndroidDetectOpenGame"))
			return false;

		static time_t checkedAt = 0;
		static bool given = false;

		const time_t now = time(nullptr);
		if (difftime(now, checkedAt) >= CHECK_EVERY_SECONDS)
		{
			checkedAt = now;
			given = AndroidBridge::run("android-permission running") == 0;
		}
		return given;
	}

	// The root manager was asked and has not answered yet
	bool rootAsked()
	{
		return Settings::getInstance()->getBool("AndroidRootMode") && sRoot.load() == ROOT_ASKING;
	}

	// The emulators are seen, or they will be as soon as the root manager answers: it is their processes that say
	// whether the game is over (see probeProcess), and nothing else
	bool followsProcesses()
	{
		return AndroidEmulators::canSee() || rootAsked();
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
		return catalog().supports(emulator);
	}

	std::string label(const std::string& emulator)
	{
		const SystemsConfig::Emulator* found = catalog().findEmulator(emulator);
		return found == nullptr || found->label.empty() ? emulator : found->label;
	}

	std::string version()
	{
		return SystemsConfigFiles::version();
	}

	// What was played until now is added, and the emulator is ended (or asked to, without root). False if it is known that it is not
	static bool askToClose()
	{
		if (sSession.usage)
			refresh();

		const std::string package = sSession.package;
		if (package.empty())
			return true;

		LOG(LogInfo) << "AndroidEmulators: closing " << package << ", the game is over: " << sSession.path;
		if (canClose())
			return AndroidBridge::run("android-stop " + package) == 0;

		AndroidBridge::run("android-kill " + package);
		return true;
	}

	// What both kinds of game have in common: the one that is open is closed, the chain of commands is run and the
	// session of the new one starts. "label" is what the person is told when it cannot be started.
	static bool begin(FileData* source, const std::string& chain, const std::string& label, std::string& error)
	{
		// Another game is open: it is closed first, if it can be (what was played is added)
		if (sSession.active)
		{
			LOG(LogInfo) << "AndroidEmulators: a game is open, it is asked to close before the next one starts";
			askToClose();
		}

		const long long launchedMillis = nowMillis(); // (what the emulator does from here on is of this game)
		const int result = AndroidBridge::run(chain);
		if (result == 0)
		{
			// Looked up again when it ends: the lists may be rebuilt meanwhile
			sSession = Session();
			sSession.systemName = source->getSystem()->getName();
			sSession.path = source->getPath();
			if (Settings::getInstance()->setString("AndroidLastGame", sSession.path))
				Settings::getInstance()->saveFile();
			sSession.package = AndroidBridge::lastLaunchedPackage();
			const bool access = AndroidBridge::hasUsageAccess();
			sSession.usage = !sSession.package.empty() && access;
			LOG(LogInfo) << "AndroidEmulators: package \"" << sSession.package << "\", usage access " << (access ? "given" : "not given");
			sSession.launchedMillis = launchedMillis;
			sSession.checkedAt = time(nullptr);
			sSession.active = true;
			sSession.confirmed = canClose(); // (with root it is taken for granted; without it, only what is seen counts)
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

		for (int waited = 0; !canClose() && rootAsked() && waited < ROOT_WAIT_MILLIS; waited += 50)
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

		// The emulator is the one that the person chose for the game or for its system, and the default of the system
		// when there is none (that is what getEmulator hands out, see FileData). It is checked against the emulators
		// that the system offers: one that is not there any more (the files of the configuration were edited, or the
		// game came from another machine) does not keep a game from starting.
		const std::string chosen = source->getEmulator();
		std::string emulatorName = chosen;

		if (!catalog().supports(emulatorName))
		{
			for (const EmulatorData& offered : system->getEmulators())
				if (catalog().supports(offered.name))
				{
					emulatorName = offered.name;
					break;
				}

			if (!chosen.empty() && !emulatorName.empty())
				LOG(LogWarning) << "AndroidEmulators: " << chosen << " is not one of the emulators of " << system->getName()
					<< " here, " << emulatorName << " is used instead";
		}

		const SystemsConfig::Emulator* emulator = catalog().findEmulator(emulatorName);
		if (emulator == nullptr)
		{
			error = chosen.empty() ? _("THERE IS NO EMULATOR FOR THIS SYSTEM ON ANDROID") :
				_("THERE IS NO WAY TO START THIS EMULATOR ON ANDROID") + ":\n" + chosen;

			error += "\n\n" + _("Choose another one in the options of the game or of the system");
			return false;
		}

		const std::string rom = escaped(source->getPath());

		// RetroArch can be told to quit when it loses the focus (QUITFOCUS, see config/emulators.xml): it is how a game
		// ends without root, as the frontend cannot close it. With root the frontend closes it itself, and it must be able
		// to stay behind to be resumed (see resume).
		const bool keepsRunningBehind = rootForLaunch();

		// The game that was started the last time may still be open. It is not known, but an emulator that gets the game it has goes on
		// with it, unless it is told to start again
		const bool again = Settings::getInstance()->getString("AndroidLastGame") == source->getPath();

		// The command of the emulator is the one that starts it: what the game is given with is in it (%ROM%, %ROMURI%,
		// %TITLEID% and %SYSTEM%), and the alternatives are separated by the separator of the launcher (the 32 bit build
		// and the 64 bit one have different packages, and the one that is installed is the one that starts)
		std::string chain;
		for (std::string one : emulator->alternatives())
		{
			if (keepsRunningBehind)
				one = Utils::String::replace(one, " -e QUITFOCUS true", "");

			if (again)
				for (const char* option : { " --activity-clear-task", " --activity-clear-top" })
					one = Utils::String::replace(one, option, "");

			one = Utils::String::replace(one, "%ROMURI%", "rom-uri:" + rom);
			one = Utils::String::replace(one, "%ROMDOCUMENT%", "rom-document:" + rom);
			one = Utils::String::replace(one, "%ROM%", rom);
			one = Utils::String::replace(one, "%SYSTEM%", system->getName());

			if (one.find("%TITLEID%") != std::string::npos)
			{
				const std::string id = titleId(source->getPath());
				if (id.empty())
				{
					error = _("The title ID of the game is missing. It goes in the name of its file:") + "\n" + "Game [PCSE00000].psvita";
					return false;
				}

				one = Utils::String::replace(one, "%TITLEID%", id);
			}

			if (one.find("%ROMTARGET%") != std::string::npos)
			{
				const std::string target = scummvmTarget(source->getPath());
				if (target.empty())
				{
					error = _("The target of the game of ScummVM is missing. It goes written in its file:") + "\n" + "sky.scummvm";
					return false;
				}

				one = Utils::String::replace(one, "%ROMTARGET%", escaped(target));
			}

			// Whether or not the frontend started it, an emulator that is open does not take the new game: RetroArch closes
			// itself or hangs, depending on its version
			if (keepsRunningBehind)
				one = "android-fresh " + one;

			if (!chain.empty())
				chain += ALTERNATIVE_SEPARATOR;

			chain += one;
		}

		LOG(LogInfo) << "AndroidEmulators: " << emulator->label << " for " << source->getPath() << " (" << emulatorName << ")";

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

	// When the emulator can be seen its process is asked for every few seconds (off the main thread: it
	// takes a moment). When it is gone the game is over, whatever the way it was closed.
	void probeProcess()
	{
		if (!sSession.active || sSession.package.empty() || !canSee())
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

		const std::string package = sSession.package; // (the session may end as what was played is added)
		if (!askToClose())
			return false;

		// Without root the system may not have done it
		if (!canClose() && canSee() && AndroidBridge::run("android-alive " + package) == 0)
			return false;

		endSession();
		return true;
	}

	void openInfo()
	{
		if (sSession.active)
			AndroidBridge::run("android-app-info " + sSession.package);
	}

	bool canSee()
	{
		return canClose() || seesRunning();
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
		return sSession.active && sSession.confirmed && canSee();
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
		const bool seen = followsProcesses(); // (root is asked for now: the answer is there for the first launch)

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
		if (!complete || (!seen && (!session.usage || nowMillis() - session.launchedMillis > RESTORE_MAX_AGE_MILLIS)))
		{
			LOG(LogInfo) << "AndroidEmulators: the game that was open is not picked up again: " << session.path;
			endSession();
			return;
		}

		session.active = true;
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
