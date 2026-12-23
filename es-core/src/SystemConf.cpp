#include "SystemConf.h"
#include <iostream>
#include <fstream>
#include "Log.h"
#include "utils/StringUtil.h"
#include "utils/FileSystemUtil.h"
#include "Settings.h"
#include "Paths.h"

#include <cstdlib>
#include <set>
#include <regex>
#include <string>
#include <iostream>
#include <SDL_locale.h>
#include <SDL_stdinc.h>
#include <SDL_timer.h>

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

SystemConf *SystemConf::sInstance = NULL;

static std::set<std::string> dontRemoveValue
{
	{ "audio.device" }
};

static std::map<std::string, std::string> defaults =
{
	{ "kodi.enabled", "1" },
	{ "audio.bgmusic", "1" },
	{ "wifi.enabled", "0" },
	{ "system.hostname", "BATOCERA" }, // batocera
	{ "global.retroachievements", "0" },
	{ "global.retroachievements.hardcore", "0" },
	{ "global.retroachievements.leaderboards", "0" },
	{ "global.retroachievements.verbose", "0" },
	{ "global.retroachievements.screenshot", "0" },
	{ "global.retroachievements.username", "" },
	{ "global.retroachievements.password", "" },
	{ "global.netplay_public_announce", "1" },
	{ "global.ai_service_enabled", "0" },
};

SystemConf::SystemConf() 
{
	mSystemLanguage = detectSystemLanguage();
	mSystemConfFile = Paths::getSystemConfFilePath();
	if (mSystemConfFile.empty())
		return;
	
	mSystemConfFileTmp = mSystemConfFile + ".tmp";
	loadSystemConf();	
}

SystemConf *SystemConf::getInstance() 
{
    if (sInstance == NULL)
        sInstance = new SystemConf();

    return sInstance;
}

bool SystemConf::loadSystemConf()
{
	if (mSystemConfFile.empty())
		return true;

	changedConf.clear();

	std::string line;
	std::ifstream systemConf(mSystemConfFile);
	if (systemConf && systemConf.is_open()) 
	{
		while (std::getline(systemConf, line)) 
		{

			int idx = line.find("=");
			if (idx == std::string::npos || line.find("#") == 0 || line.find(";") == 0)
				continue;

			std::string key = line.substr(0, idx);
			std::string value = line.substr(idx + 1);
			if (!key.empty() && !value.empty())
				confMap[key] = value;

		}
		systemConf.close();
	}
	else
	{
		LOG(LogError) << "Unable to open " << mSystemConfFile;
		return false;
	}

	return true;
}

bool SystemConf::saveSystemConf()
{
	if (mSystemConfFile.empty())
		return Settings::getInstance()->saveFile();	

	if (changedConf.empty())
		return false;

	std::ifstream filein(mSystemConfFile); //File to read from

#ifndef WIN32
	if (!filein)
	{
		LOG(LogError) << "Unable to open for saving :  " << mSystemConfFile << "\n";
		return false;
	}
#endif

	/* Read all lines in a vector */
	std::vector<std::string> fileLines;
	std::string line;

	if (filein)
	{
		while (std::getline(filein, line))
			fileLines.push_back(line);

		filein.close();
	}

	static std::string removeID = "$^é(p$^mpv$êrpver$^vper$vper$^vper$vper$vper$^vperv^pervncvizn";

	int lastTime = SDL_GetTicks();

	/* Save new value if exists */
	for (auto& it : changedConf)
	{
		std::string key = it + "=";
		char key0 = key[0];

		bool lineFound = false;

		for (auto& currentLine : fileLines)
		{
			if (currentLine.size() < 3)
				continue;

			char fc = currentLine[0];
			if (fc != key0 && currentLine[1] != key0)
				continue;

			int idx = currentLine.find(key);
			if (idx == std::string::npos)
				continue;

			if (idx == 0 || (idx == 1 && (fc == ';' || fc == '#')))
			{
				std::string val = confMap[it];
				if ((!val.empty() && val != "auto") || dontRemoveValue.find(it) != dontRemoveValue.cend())
				{
					auto defaultValue = defaults.find(key);
					if (defaultValue != defaults.cend() && defaultValue->second == val)
						currentLine = removeID;
					else
						currentLine = key + val;
				}
				else 
					currentLine = removeID;

				lineFound = true;
			}
		}

		if (!lineFound)
		{
			std::string val = confMap[it];
			if (!val.empty() && val != "auto")
				fileLines.push_back(key + val);
		}
	}

	lastTime = SDL_GetTicks() - lastTime;

	LOG(LogDebug) << "saveSystemConf :  " << lastTime;

	std::ofstream fileout(mSystemConfFileTmp); //Temporary file
	if (!fileout)
	{
		LOG(LogError) << "Unable to open for saving :  " << mSystemConfFileTmp << "\n";
		return false;
	}
	for (int i = 0; i < fileLines.size(); i++) 
	{
		if (fileLines[i] != removeID)
			fileout << fileLines[i] << "\n";
	}

	fileout.close();
	
	std::ifstream  src(mSystemConfFileTmp, std::ios::binary);
	std::ofstream  dst(mSystemConfFile, std::ios::binary);
	dst << src.rdbuf();

	remove(mSystemConfFileTmp.c_str());
	changedConf.clear();

	return true;
}

std::string SystemConf::getStored(const std::string &name)
{
	if (mSystemConfFile.empty())
		return Settings::getInstance()->getString(mapSettingsName(name));

	{
		std::shared_lock<std::shared_mutex> lock(mLock);
		auto it = confMap.find(name);
		if (it != confMap.cend())
			return it->second;
	}

	auto dit = defaults.find(name);
	if (dit != defaults.cend())
		return dit->second;

	return "";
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
	for (auto it = confMap.lower_bound(prefix); it != confMap.cend() && Utils::String::startsWith(it->first, prefix); ++it)
		keys.push_back(it->first);

	return keys;
}

bool SystemConf::set(const std::string &name, const std::string &value) 
{
	if (mSystemConfFile.empty())
		return Settings::getInstance()->setString(mapSettingsName(name), value == "auto" ? "" : value);

	std::unique_lock<std::shared_mutex> lock(mLock);
	if (confMap.count(name) == 0 || confMap[name] != value)
	{
		confMap[name] = value;
		changedConf.insert(name);
		return true;
	}

	return false;
}

bool SystemConf::getBool(const std::string &name, bool defaultValue)
{
	if (mSystemConfFile.empty())
		return Settings::getInstance()->getBool(mapSettingsName(name));

	if (defaultValue)
		return get(name) != "0";

	return get(name) == "1";
}

bool SystemConf::setBool(const std::string &name, bool value)
{
	if (mSystemConfFile.empty())
		return Settings::getInstance()->setBool(mapSettingsName(name), value);

	return set(name, value  ? "1" : "0");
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