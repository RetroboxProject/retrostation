#include "SystemConf.h"
#include "Log.h"
#include "utils/StringUtil.h"
#include "utils/FileSystemUtil.h"
#include "Settings.h"
#include "Paths.h"

#include <cstdlib>
#include <fstream>
#include <SDL_locale.h>
#include <SDL_stdinc.h>

static std::string mapSettingsName(const std::string& name)
{
	if (name == "system.language")
		return "Language";

	return name;
}

// "es_ES" of "es_ES.UTF-8@euro"; "" for what is not a language
static std::string languageOf(const std::string& locale)
{
	const std::string code = locale.substr(0, locale.find_first_of(".@"));
	return code == "C" || code == "POSIX" ? "" : code;
}

// The language of the system, which is the one used while none is chosen ("auto")
static std::string detectSystemLanguage()
{
#ifdef __ANDROID__
	std::string language = "en_US";
	if (SDL_Locale* locales = SDL_GetPreferredLocales())
	{
		if (locales[0].language != nullptr)
			language = std::string(locales[0].language) + (locales[0].country != nullptr ? std::string("_") + locales[0].country : "");
		SDL_free(locales);
	}
	return language;
#else
	for (const char* var : { "LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG" })
	{
		// (LANGUAGE is a list, the first one is the preferred)
		const char* value = getenv(var);
		for (const std::string& locale : Utils::String::split(value != nullptr ? value : "", ':'))
			if (!languageOf(locale).empty())
				return languageOf(locale);
	}

	// A session that was started without them (a display manager, a service): what the system is set to
	for (const char* path : { "/etc/locale.conf", "/etc/default/locale" })
	{
		std::ifstream file(path);
		for (std::string line; std::getline(file, line); )
			if (Utils::String::startsWith(line, "LANG="))
			{
				const std::string language = languageOf(Utils::String::replace(line.substr(5), "\"", ""));
				if (!language.empty())
					return language;
			}
	}

	return "en_US";
#endif
}

static bool isAutoLanguage(const std::string& value)
{
	return value.empty() || value == "auto";
}

// What is not an option of the games but of the frontend or of the computer: it is in the settings of the frontend
static bool isFrontendSetting(const std::string& name)
{
	static const std::set<std::string> sections = { "audio", "backglass", "controllers", "display", "dmd", "es", "kodi", "led", "romm",
		"splash", "system", "updates", "vlc", "wifi" };

	const size_t dot = name.find('.');
	return dot == std::string::npos || sections.find(name.substr(0, dot)) != sections.cend();
}

// The names here are psx.core and psx["Game.m3u"].ratio; in the file, they are core in [psx] and ratio in [psx/Game.m3u]
static std::pair<std::string, std::string> toSectionAndKey(const std::string& name)
{
	const std::string system = name.substr(0, name.find_first_of(".["));
	const size_t game = name.find("[\""), end = name.rfind("\"].");
	if (game != std::string::npos && end != std::string::npos && end > game)
		return { system + "/" + name.substr(game + 2, end - game - 2), name.substr(end + 3) };

	return { system, name.substr(name.find('.') + 1) };
}

static std::string toPrefix(const std::string& section)
{
	const size_t slash = section.find('/');
	return slash == std::string::npos ? section + "." : section.substr(0, slash) + "[\"" + section.substr(slash + 1) + "\"].";
}

typedef std::map<std::string, std::string> Options;

static std::string valueOf(const Options& options, const std::string& name)
{
	auto it = options.find(name);
	return it == options.cend() ? "" : it->second;
}

// "auto" is how the file of the menus says that there is no value, when another file has one
static void readOptions(const std::string& path, Options& options)
{
	std::ifstream file(path);
	std::string prefix;

	for (std::string line; std::getline(file, line); )
	{
		line = Utils::String::trim(line);
		if (line.empty() || line[0] == '#' || line[0] == ';')
			continue;

		const size_t equals = line.find('=');
		if (line[0] == '[' && line.back() == ']')
			prefix = toPrefix(line.substr(1, line.size() - 2));
		else if (equals != std::string::npos)
		{
			const std::string value = Utils::String::trim(line.substr(equals + 1));
			options[prefix + Utils::String::trim(line.substr(0, equals))] = value == "auto" ? "" : value;
		}
	}
}

static bool writeOptions(const std::string& path, const Options& options)
{
	std::map<std::string, Options> sections;
	for (const auto& option : options)
	{
		const auto name = toSectionAndKey(option.first);
		sections[name.first][name.second] = option.second.empty() ? "auto" : option.second;
	}

	// (under another name until it is whole: this app may be ended at any moment)
	const std::string temporary = path + ".tmp";
	{
		std::ofstream file(temporary);
		file << "# The options of the games. The menus write this file and do not keep its comments:\n"
			<< "# what is written by hand is better in games.ini.d/*.ini\n";

		for (const auto& section : sections)
		{
			file << "\n[" << section.first << "]\n";
			for (const auto& option : section.second)
				file << option.first << " = " << option.second << "\n";
		}

		if (!file.flush())
			return false;
	}

	return Utils::FileSystem::renameFile(temporary, path);
}

SystemConf* SystemConf::sInstance = nullptr;

SystemConf::SystemConf()
{
	mSystemLanguage = detectSystemLanguage();

	// The files of the system and the ones that the user writes by hand. The one of the menus is over all of them
	const std::string path = Paths::getGamesConfigPath();
	for (const std::string& file : Paths::getConfigFiles(Paths::getSystemConfigPath() + "/games.ini"))
		readOptions(file, mDefaults);
	for (const std::string& file : Paths::getConfigFiles(path))
		if (file != path)
			readOptions(file, mDefaults);

	mOptions = mDefaults;
	readOptions(path, mOptions);

	if (!Utils::FileSystem::exists(path))
		takeOldOptions();
}

// They were with the settings of the frontend, which has some for each system too: psx.ShowFlags, psx.sort...
void SystemConf::takeOldOptions()
{
	const Options old = Settings::getInstance()->take([](const std::string& name)
	{
		if (isFrontendSetting(name) || Utils::String::startsWith(name, "subset."))
			return false;

		const std::string key = toSectionAndKey(name).second;
		return !isupper((unsigned char)key[0]) && key != "defaultView" && key != "gridSize" && key != "sort" && key != "ungroup";
	});

	for (const auto& option : old)
		set(option.first, option.second);

	saveSystemConf();
}

SystemConf* SystemConf::getInstance()
{
	if (sInstance == nullptr)
		sInstance = new SystemConf();

	return sInstance;
}

bool SystemConf::saveSystemConf()
{
	{
		std::unique_lock<std::shared_mutex> lock(mLock);
		if (!mChanged.empty())
		{
			// Over what the file has now, that another program may have written
			const std::string path = Paths::getGamesConfigPath();
			Options options;
			readOptions(path, options);

			for (const std::string& name : mChanged)
			{
				if (valueOf(mOptions, name) == valueOf(mDefaults, name))
					options.erase(name);
				else
					options[name] = valueOf(mOptions, name);
			}

			if (writeOptions(path, options))
				mChanged.clear();
			else
				LOG(LogError) << "Could not save " << path;
		}
	}

	return Settings::getInstance()->saveFile();
}

std::string SystemConf::getStored(const std::string &name)
{
	if (isFrontendSetting(name))
		return Settings::getInstance()->getString(mapSettingsName(name));

	std::shared_lock<std::shared_mutex> lock(mLock);
	return valueOf(mOptions, name);
}

std::string SystemConf::get(const std::string &name) 
{
	std::string value = getStored(name);

	// retrobox: an unset language means "follow the system", not a fixed default
	if (name == "system.language" && isAutoLanguage(value))
	{
		std::shared_lock<std::shared_mutex> lock(mLock);
		return mSystemLanguage;
	}

	return value;
}

void SystemConf::systemLanguageChanged()
{
	const std::string language = detectSystemLanguage();

	std::unique_lock<std::shared_mutex> lock(mLock);
	mSystemLanguage = language;
}

std::vector<std::string> SystemConf::getKeysStartingWith(const std::string &prefix)
{
	std::vector<std::string> keys;
	for (auto it = mOptions.lower_bound(prefix); it != mOptions.cend() && Utils::String::startsWith(it->first, prefix); ++it)
		keys.push_back(it->first);

	return keys;
}

bool SystemConf::set(const std::string &name, const std::string &value) 
{
	const std::string stored = value == "auto" ? "" : value;
	if (isFrontendSetting(name))
		return Settings::getInstance()->setString(mapSettingsName(name), stored);

	std::unique_lock<std::shared_mutex> lock(mLock);
	if (valueOf(mOptions, name) == stored)
		return false;

	mOptions[name] = stored;
	mChanged.insert(name);
	return true;
}

bool SystemConf::getBool(const std::string &name, bool defaultValue)
{
	if (isFrontendSetting(name))
		return Settings::getInstance()->getBool(name);

	const std::string value = get(name);
	return value.empty() ? defaultValue : Utils::String::toBoolean(value);
}

bool SystemConf::setBool(const std::string &name, bool value)
{
	if (isFrontendSetting(name))
		return Settings::getInstance()->setBool(name, value);

	// (what was never chosen is off)
	return getBool(name) != value && set(name, value ? "1" : "0");
}

bool SystemConf::getIncrementalSaveStates()
{
	auto valGSS = SystemConf::getInstance()->get("global.incrementalsavestates");
	return valGSS != "0" && valGSS != "2";
}

bool SystemConf::getIncrementalSaveStatesUseCurrentSlot()
{
	return SystemConf::getInstance()->get("global.incrementalsavestates") == "2";
}
