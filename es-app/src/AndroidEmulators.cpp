#ifdef __ANDROID__

#include "AndroidEmulators.h"

#include "FileData.h"
#include "Gamelist.h"
#include "LocaleES.h"
#include "Log.h"
#include "Paths.h"
#include "SystemData.h"
#include "CollectionSystemManager.h"
#include "romm/RommPlaySessions.h"
#include "platform/android/AndroidBridge.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <pugixml.hpp>

#include <ctime>
#include <vector>

namespace
{
	const char* const COMMAND = "android-emulator";
	const char* const ALTERNATIVE_SEPARATOR = " ;; ";

	// What the Android launcher answers (IntentLauncher.kt)
	const int RESULT_NOT_FOUND = 2;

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
			sCatalog.preferences.push_back({ node.attribute("system").as_string(), node.attribute("emulator").as_string(), node.attribute("core").as_string() });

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

	// The game that was started and has not given the focus back yet
	struct Session
	{
		bool active = false;
		std::string systemName;
		std::string path;
		time_t leftAt = 0; // when this app went behind the emulator; 0 while it has not
	};

	Session sSession;

	// Under this the session is a launch that did not work, not a game
	const double MINIMUM_PLAYED_SECONDS = 10.0;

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

	bool preferred(const std::string& system, std::string& emulator, std::string& core)
	{
		for (const Preference& preference : catalog().preferences)
		{
			if (preference.system == system)
			{
				emulator = preference.emulator;
				core = preference.core;
				return true;
			}
		}

		return false;
	}

	std::string version()
	{
		return catalog().version;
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

		std::string chain;
		for (const std::string& launch : emulator->launches)
		{
			std::string one = launch;
			one = Utils::String::replace(one, "%ROMURI%", "rom-uri:" + rom);
			one = Utils::String::replace(one, "%ROM%", rom);
			one = Utils::String::replace(one, "%COREFILE%", file);
			one = Utils::String::replace(one, "%CORE%", core);
			one = Utils::String::replace(one, "%SYSTEM%", system->getName());

			if (!chain.empty())
				chain += ALTERNATIVE_SEPARATOR;
			chain += one;
		}

		LOG(LogInfo) << "AndroidEmulators: " << emulator->label << " for " << source->getPath() << " (" << emulatorName << "/" << core << ")";

		const int result = AndroidBridge::run(chain);
		if (result == 0)
		{
			// Looked up again when it ends: the lists may be rebuilt meanwhile
			sSession.systemName = source->getSystem()->getName();
			sSession.path = source->getPath();
			sSession.leftAt = 0;
			sSession.active = true;
			return true;
		}

		if (result == RESULT_NOT_FOUND)
			error = emulator->label + " " + _("IS NOT INSTALLED");
		else
			error = _("THE EMULATOR COULD NOT BE STARTED") + ": " + emulator->label;

		return false;
	}

	void onBackground()
	{
		if (sSession.active && sSession.leftAt == 0)
		{
			sSession.leftAt = time(nullptr);
			LOG(LogInfo) << "AndroidEmulators: behind another app, the game is on: " << sSession.path;
		}
	}

	void onForeground()
	{
		if (!sSession.active)
			return;

		if (sSession.leftAt == 0)
		{
			LOG(LogInfo) << "AndroidEmulators: in front again, but it never went behind (the game was started, nothing to count)";
			return;
		}

		const time_t start = sSession.leftAt;
		const time_t end = time(nullptr);
		sSession.active = false;
		sSession.leftAt = 0;

		const long seconds = static_cast<long>(difftime(end, start));
		if (seconds < MINIMUM_PLAYED_SECONDS)
		{
			LOG(LogInfo) << "AndroidEmulators: back after " << seconds << " seconds, under the minimum: not counted";
			return;
		}

		SystemData* system = SystemData::getSystem(sSession.systemName);
		FileData* game = (system != nullptr && system->getRootFolder() != nullptr) ? system->getRootFolder()->FindByPath(sSession.path) : nullptr;
		if (game == nullptr || game->getType() != GAME)
		{
			LOG(LogWarning) << "AndroidEmulators: the game is not in the list anymore: " << sSession.path;
			return;
		}

		LOG(LogInfo) << "AndroidEmulators: " << sSession.path << " played for " << seconds << " seconds";

		const long total = game->getMetadata().getInt(MetaDataId::GameTime) + seconds;
		game->setMetadata(MetaDataId::GameTime, std::to_string(total));
		Romm::RommPlaySessions::record(game->getPath(), start, end);
		CollectionSystemManager::get()->refreshCollectionSystems(game);
		saveToGamelistRecovery(game);
	}
}

#endif // __ANDROID__
