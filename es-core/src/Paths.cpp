#include "Paths.h"
#include "Log.h"
#include <iostream>
#include <fstream>
#include <map>

#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

Paths* Paths::_instance = nullptr;

#ifdef WIN32
#define SETTINGS_FILENAME "emulatorLauncher.cfg"
#else
#define SETTINGS_FILENAME "emulationstation.ini"
#endif




Paths::Paths()
{	

#ifdef BATOCERA
	LOG(LogInfo) << "BATOCERA is defined";
#else
	LOG(LogInfo) << "BATOCERA is NOT defined";
#endif

	mEmulationStationPath = getExePath();
	mUserEmulationStationPath = Utils::FileSystem::getCanonicalPath(getHomePath() + "/.emulationstation");
	mRootPath = Utils::FileSystem::getParent(getHomePath());

	// (Retrobox starts the frontend with a home of its own, for its settings: the data are in the one of the person)
	const char* userHome = isRetrobox() ? getenv("HOME") : nullptr;
	mDataPath = (userHome != nullptr ? std::string(userHome) : getHomePath()) + "/.local/share/" + getFolderName();

#ifdef __ANDROID__
	// (Android keeps the frontend in its folder of the storage of the device, which comes with --root (see Storage.kt):
	// what it makes for itself and the consoles of config/ hang directly from it, with no other name in between. Until
	// that one arrives, this one, which is in the private storage of the app)
	mDataPath = getHomePath();
#endif
	mLogPath = mUserEmulationStationPath;
	mThemesPath = mUserEmulationStationPath + "/themes";
	mMusicPath = mUserEmulationStationPath + "/music";
	mKeyboardMappingsPath = mUserEmulationStationPath + "/padtokey";
	mUserManualPath = mUserEmulationStationPath + "/notice.pdf";
	mTimeZonesPath = "/usr/share/zoneinfo";

	mGamesConfigPath = mUserEmulationStationPath + "/games.ini";

	loadCustomConfiguration(false); // Try to detect alternate paths ( Decorations, Shaders... ) without loading overrides

	// Here, BATOCERA & Forks can define their own paths

#if BATOCERA
	mRootPath = "/userdata";
	mEmulationStationPath = "/usr/share/emulationstation";
	mUserEmulationStationPath = "/userdata/system/configs/emulationstation";

	mLogPath = "/userdata/system/logs";
	mScreenShotsPath = "/userdata/screenshots";
	mSaveStatesPath = "/userdata/saves";
	mMusicPath = "/usr/share/batocera/music";
	mUserMusicPath = "/userdata/music";
	mThemesPath = "/usr/share/emulationstation/themes";
	mUserThemesPath = "/userdata/themes";
	mKeyboardMappingsPath = "/usr/share/evmapy";
	mUserKeyboardMappingsPath = "/userdata/system/configs/evmapy";
	mDecorationsPath = "/usr/share/batocera/datainit/decorations";
	mUserDecorationsPath = "/userdata/decorations";
	mShadersPath = "/usr/share/batocera/shaders/configs";
	mUserShadersPath = "/userdata/shaders/configs";
	mRetroachivementSounds = "/usr/share/libretro/assets/sounds";
	mUserRetroachivementSounds = "/userdata/sounds/retroachievements";
	
	mUserManualPath = "/usr/share/batocera/doc/notice.pdf";
	mVersionInfoPath = "/usr/share/batocera/batocera.version";
	mKodiPath = "/usr/bin/kodi";
#endif

/* EmuElec sample locations.
#ifdef _ENABLEEMUELEC
	mRootPath = "/storage/roms"; // ?
	mEmulationStationPath = Utils::FileSystem::getExePath();
	mUserEmulationStationPath = Utils::FileSystem::getCanonicalPath(Utils::FileSystem::getHomePath() + "/.emulationstation");
	mLogPath = "/storage/.config/emuelec/logs";
	mThemesPath = mEmulationStationPath + "/themes";
	mUserThemesPath = "/emuelec/themes";
	mMusicPath = "/storage/roms/BGM";
	mUserMusicPath = "/storage/.config/emuelec/BGM";
	mDecorationsPath = "/storage/roms/bezels";
	mUserDecorationsPath = "/tmp/overlays/bezels";
	mVersionInfoPath = "/usr/config/EE_VERSION";
#endif
*/
	loadCustomConfiguration(true); // Load paths overrides from emulationstation.ini file

	// (the frontend has a folder of its own among the data that it shares with the rest of Retrobox)
	mFrontendPath = mDataPath;
#ifndef __ANDROID__
	if (isRetrobox())
		mFrontendPath += "/frontend";
#endif
}

void Paths::loadCustomConfiguration(bool overridesOnly)
{
	// Files
	std::map<std::string, std::string*> files =
	{
		{ "config", &mGamesConfigPath },
		{ "manual", &mUserManualPath },
		{ "versioninfo", &mVersionInfoPath },
		{ "kodi", &mKodiPath }
	};

	std::map<std::string, std::string*> folders = 
	{
		// Folders
		{ "root", &mRootPath },
		{ "userdata", &mDataPath },
		{ "log", &mLogPath },
		{ "screenshots", &mScreenShotsPath },
		{ "saves", &mSaveStatesPath },
		{ "system.music", &mMusicPath },
		{ "music", &mUserMusicPath },
		{ "system.themes", &mThemesPath },
		{ "themes", &mUserThemesPath },
		{ "system.padtokey", &mKeyboardMappingsPath },
		{ "padtokey", &mUserKeyboardMappingsPath },
		{ "system.decorations", &mDecorationsPath },
		{ "decorations", &mUserDecorationsPath },
		{ "system.shaders", &mShadersPath },
		{ "shaders", &mUserShadersPath },
		{ "system.videofilters", &mVideoFiltersPath },
		{ "videofilters", &mUserVideoFiltersPath },
		{ "system.retroachievementsounds", &mRetroachivementSounds },
		{ "retroachievementsounds", &mUserRetroachivementSounds },
		{ "timezones", &mTimeZonesPath },
#if WIN32
		{ "kodi", &mKodiPath }
#endif
	};

	std::map<std::string, std::string*> urls =
	{
		{ "bezels.url", &mBezelsUpdateUrl }
	};

	std::map<std::string, std::string> ret;

	std::string path = mEmulationStationPath + std::string("/") + SETTINGS_FILENAME;
	if (!Utils::FileSystem::exists(path))
		path = mUserEmulationStationPath + std::string("/") + SETTINGS_FILENAME;
	if (!Utils::FileSystem::exists(path))
		path = Utils::FileSystem::getParent(mUserEmulationStationPath) + std::string("/") + SETTINGS_FILENAME;

	if (!Utils::FileSystem::exists(path))
		return;
		
	std::string relativeTo = Utils::FileSystem::getParent(path);

	if (!overridesOnly)
	{
		for (auto var : folders)
		{
			std::string variable = var.first;

			if (variable == "root")
			{
				ret[variable] = Utils::FileSystem::getParent(relativeTo);
				continue;
			}

			if (variable == "log")
			{
				ret[variable] = mUserEmulationStationPath;
				continue;
			}

#if WIN32
			if (variable == "kodi")
			{
				if (Utils::FileSystem::exists("C:\\Program Files\\Kodi\\kodi.exe"))
					ret[variable] = "C:\\Program Files\\Kodi\\kodi.exe";
				else if (Utils::FileSystem::exists("C:\\Program Files (x86)\\Kodi\\kodi.exe"))
					ret[variable] = "C:\\Program Files (x86)\\Kodi\\kodi.exe";
				else if (Utils::FileSystem::exists(Utils::FileSystem::combine(Utils::FileSystem::getParent(relativeTo), "kodi\\kodi.exe")))
					ret[variable] = Utils::FileSystem::combine(Utils::FileSystem::getParent(relativeTo), "kodi\\kodi.exe");

				continue;
			}
#endif

			if (Utils::String::startsWith(variable, "system."))
			{
				auto name = Utils::FileSystem::getGenericPath(variable.substr(7));

				auto dir = Utils::FileSystem::getCanonicalPath(mUserEmulationStationPath + "/" + name);
				if (Utils::FileSystem::isDirectory(dir))
					ret[variable] = dir;
				else
				{
					auto dir = Utils::FileSystem::getCanonicalPath(relativeTo + "/../system/" + name);
					if (Utils::FileSystem::isDirectory(dir))
						ret[variable] = dir;
				}
			}
			else
			{
				auto dir = Utils::FileSystem::getCanonicalPath(relativeTo + "/../" + variable);
				if (Utils::FileSystem::isDirectory(dir))
					ret[variable] = dir;
				else
				{
					auto dir = Utils::FileSystem::getCanonicalPath(relativeTo + "/../system/" + variable);
					if (Utils::FileSystem::isDirectory(dir))
						ret[variable] = dir;
				}
			}
		}

		for (auto var : files)
		{
			auto file = Utils::FileSystem::resolveRelativePath(var.first, relativeTo, true);
			if (Utils::FileSystem::exists(file) && !Utils::FileSystem::isDirectory(file))
				ret[var.first] = file;
		}
	}
	else
	{
		std::string line;
		std::ifstream systemConf(path);
		if (systemConf && systemConf.is_open())
		{
			while (std::getline(systemConf, line))
			{
				int idx = line.find("=");
				if (idx == std::string::npos || line.find("#") == 0 || line.find(";") == 0)
					continue;

				std::string key = line.substr(0, idx);

				if (urls.find(key) != urls.cend())
				{
					std::string url = Utils::String::trim(line.substr(idx + 1));
					if (!url.empty())
						ret[key] = url;

					continue;
				}

				std::string value = Utils::String::replace(line.substr(idx + 1), "\\", "/");
				if (!key.empty() && !value.empty())
				{
					auto dir = Utils::FileSystem::resolveRelativePath(value, relativeTo, true);
					// (it may not be there yet: what is downloaded, or the filters of an emulator that is not installed)
					if (files.find(key) == files.cend() || !Utils::FileSystem::isDirectory(dir))
						ret[key] = dir;
				}
			}

			systemConf.close();
		}
	}

	for (auto vv : folders)
	{
		auto it = ret.find(vv.first);
		if (it == ret.cend())
			continue;

		(*vv.second) = it->second;
	}

	for (auto vv : files)
	{
		auto it = ret.find(vv.first);
		if (it == ret.cend())
			continue;

		(*vv.second) = it->second;
	}

	for (auto vv : urls)
	{
		auto it = ret.find(vv.first);
		if (it == ret.cend())
			continue;

		(*vv.second) = it->second;
	}
}

bool Paths::isRetrobox()
{
#ifdef __ANDROID__
	return false;
#else
	// Retrobox exports its folder, and installs to /opt/retrobox by default
	const char* root = getenv("RETROBOX_ROOTDIR");
	return (root != nullptr && *root != '\0') || Utils::FileSystem::exists("/opt/retrobox/bin");
#endif
}

std::string Paths::getFolderName()
{
	return isRetrobox() ? "retrobox" : "retrostation";
}

std::string Paths::getSystemConfigPath()
{
	const char* path = getenv("RETROBOX_SYSCONFDIR");
	return path != nullptr ? path : "/etc/" + getFolderName();
}

std::vector<std::string> Paths::getConfigFiles(const std::string& path)
{
	std::vector<std::string> files;
	if (Utils::FileSystem::isRegularFile(path))
		files.push_back(path);

	auto others = Utils::FileSystem::getDirContent(path + ".d");
	others.sort();
	for (const std::string& other : others)
		if (Utils::FileSystem::getExtension(other) == Utils::FileSystem::getExtension(path) && Utils::FileSystem::isRegularFile(other))
			files.push_back(other);

	return files;
}

static std::string homePath;

std::string& Paths::getHomePath()
{
	if (homePath.length())
		return homePath;

#ifdef WIN32
	// Is it a portable installation ? Check if ".emulationstation/es_systems.cfg" exists in the exe's path
	if (!homePath.length())
	{
		std::string portableCfg = getExePath() + "/.emulationstation/es_systems.cfg";
		if (Utils::FileSystem::exists(portableCfg))
			homePath = getExePath();
	}
#endif

	// HOME has different usages in Linux & Windows
	// On Windows,  "HOME" is not a system variable but a user's environment variable that can be defined by users in batch files. 
	// If defined : The environment variable has priority over all
	char* envHome = getenv("HOME");
	if (envHome)
		homePath = Utils::FileSystem::getGenericPath(envHome);

#ifdef WIN32
	// On Windows, getenv("HOME") is not the system's user path but a user environment variable.
	// Instead we get the home user's path using %HOMEDRIVE%/%HOMEPATH% which are system variables.
	if (!homePath.length())
	{
		char* envHomeDrive = getenv("HOMEDRIVE");
		char* envHomePath = getenv("HOMEPATH");
		if (envHomeDrive && envHomePath)
			homePath = Utils::FileSystem::getGenericPath(std::string(envHomeDrive) + "/" + envHomePath);
	}
#endif // _WIN32

	// no homepath found, fall back to current working directory
	if (!homePath.length())
		homePath = Utils::FileSystem::getCWDPath();

	homePath = Utils::FileSystem::getGenericPath(homePath);

	// return constructed homepath
	return homePath;

} // getHomePath


void Paths::setHomePath(const std::string& _path)
{
	homePath = Utils::FileSystem::getGenericPath(_path);
}

#ifdef __ANDROID__
void Paths::setFrontendPath(const std::string& path)
{
	if (path.empty())
		return;

	Paths* paths = getInstance();
	paths->mFrontendPath = Utils::FileSystem::getGenericPath(path);
}
#endif

void Paths::setDataPath(const std::string& path)
{
	Paths* paths = getInstance();
	paths->mDataPath = Utils::FileSystem::getGenericPath(path);
	paths->mUserThemesPath = paths->mDataPath + "/themes";
	paths->mUserMusicPath = paths->mDataPath + "/music";
}

static std::string resourcesPath;

std::string& Paths::getResourcesPath()
{
	return resourcesPath;
}

void Paths::setResourcesPath(const std::string& _path)
{
	resourcesPath = Utils::FileSystem::getGenericPath(_path);
}

static std::string exePath;

std::string& Paths::getExePath()
{
	return exePath;
}

void Paths::setExePath(const std::string& _path)
{
	std::string path = Utils::FileSystem::getCanonicalPath(_path);
	if (Utils::FileSystem::isRegularFile(path))
		path = Utils::FileSystem::getParent(path);

	exePath = Utils::FileSystem::getGenericPath(path);
}

std::string Paths::findEmulationStationFile(const std::string& fileName)
{
	std::string localVersionFile = Paths::getEmulationStationPath() + "/" + fileName;
	if (Utils::FileSystem::exists(localVersionFile))
		return localVersionFile;

	localVersionFile = Paths::getUserEmulationStationPath() + "/" + fileName;
	if (Utils::FileSystem::exists(localVersionFile))
		return localVersionFile;

	localVersionFile = Utils::FileSystem::getParent(Paths::getUserEmulationStationPath()) + "/" + fileName;
	if (Utils::FileSystem::exists(localVersionFile))
		return localVersionFile;

	return std::string();
}
