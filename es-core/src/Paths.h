#pragma once

#include <string>
#include <vector>

class Paths
{
public:
	Paths();

	// Root storage
	static std::string& getRootPath() { return getInstance()->mRootPath; }

	// The options of the games
	static std::string& getGamesConfigPath() { return getInstance()->mGamesConfigPath; }

	// Whether the frontend is the one of Retrobox, and the name of the folders it uses: "retrobox" then, "retrostation"
	// on its own
	static bool isRetrobox();
	static std::string getFolderName();

	// The folder of the configuration for all the users of the computer
	static std::string getSystemConfigPath();

	// A file of configuration and the ones of its folder ("<file>.d", with the same extension), in the order in which they are
	// read: the ones that there are
	static std::vector<std::string> getConfigFiles(const std::string& path);

	// Logs
	static std::string& getLogPath() { return getInstance()->mLogPath; }

	// Screenshots
	static std::string& getScreenShotPath() { return getInstance()->mScreenShotsPath; } 
																		
	// Savestates
	static std::string& getSavesPath() { return getInstance()->mSaveStatesPath; } 
																   
	// Music
	static std::string& getMusicPath() { return getInstance()->mMusicPath; }
	static std::string& getUserMusicPath() { return getInstance()->mUserMusicPath; }

	// Themes
	static std::string& getThemesPath() { return getInstance()->mThemesPath; }
	static std::string& getUserThemesPath() { return getInstance()->mUserThemesPath; }

	// Keyboard mappings
	static std::string& getKeyboardMappingsPath() { return getInstance()->mKeyboardMappingsPath; } 
	static std::string& getUserKeyboardMappingsPath() { return getInstance()->mUserKeyboardMappingsPath; } 

	// Decorations
	static std::string& getDecorationsPath() { return getInstance()->mDecorationsPath; } 
	static std::string& getUserDecorationsPath() { return getInstance()->mUserDecorationsPath; } 

	// Shaders
	static std::string& getShadersPath() { return getInstance()->mShadersPath; } 
	static std::string& getUserShadersPath() { return getInstance()->mUserShadersPath; }

	// Video Filters
	static std::string& getVideoFilters() { return getInstance()->mVideoFiltersPath; }
	static std::string& getUserVideoFilters() { return getInstance()->mUserVideoFiltersPath; }
																						
	// Retroachivement sounds
	static std::string& getRetroachivementSounds() { return getInstance()->mRetroachivementSounds; } 
	static std::string& getUserRetroachivementSounds() { return getInstance()->mUserRetroachivementSounds; } 

	// Emulationstation
	static std::string& getEmulationStationPath() { return getInstance()->mEmulationStationPath; }
	static std::string& getUserEmulationStationPath() { return getInstance()->mUserEmulationStationPath; }

	static std::string& getTimeZonesPath() { return getInstance()->mTimeZonesPath; }
		
	static std::string& getVersionInfoPath() { return getInstance()->mVersionInfoPath; }
	static std::string& getUserManualPath() { return getInstance()->mUserManualPath; }

	static std::string& getBezelsUpdateUrl() { return getInstance()->mBezelsUpdateUrl; }
	
	static std::string& getHomePath();
	static void setHomePath(const std::string& _path);

	// What the user puts in: the wallpapers... It is ~/.local/share/<getFolderName()> while no other is set; one that is set
	// has the themes and the music too
	static std::string& getDataPath() { return getInstance()->mDataPath; }
	static void setDataPath(const std::string& path);

	// What the frontend makes for itself: the tiles of Home, the pictures it scrapes for them, and the consoles of config/
	// (the drop-ins of systems.xml and emulators.xml). It stays where it is whatever the data path is.
	static std::string& getFrontendPath() { return getInstance()->mFrontendPath; }
#ifdef __ANDROID__
	// (Android) The folder of the app in the storage of the device ("retrostation", see Storage.kt), from --root: what the
	// frontend makes for itself and the consoles hang directly from it. It is not the folder of the data, which is chosen
	// apart (themes, music, wallpapers).
	static void setFrontendPath(const std::string& path);
#endif

	static std::string& getExePath();
	static void setExePath(const std::string& _path);

	// An extra folder searched for ":/name" resources (--resources). Android uses it: the
	// resources travel inside the APK and are unpacked there, since no folder sits beside the binary.
	static std::string& getResourcesPath();
	static void setResourcesPath(const std::string& _path);

	static std::string findEmulationStationFile(const std::string& fileName);

private:
	static Paths* getInstance() 
	{
		if (_instance == nullptr)
			_instance = new Paths();

		return _instance;
	}

	static Paths* _instance;

	void loadCustomConfiguration(bool overridesOnly);

	std::string mRootPath;
	std::string mGamesConfigPath;
	std::string mLogPath;
	std::string mScreenShotsPath;
	std::string mSaveStatesPath;
	std::string mMusicPath;
	std::string mUserMusicPath;
	std::string mDataPath;
	std::string mFrontendPath;
	std::string mThemesPath;
	std::string mUserThemesPath;
	std::string mKeyboardMappingsPath;
	std::string mUserKeyboardMappingsPath;
	std::string mDecorationsPath;
	std::string mUserDecorationsPath;
	std::string mShadersPath;
	std::string mUserShadersPath;
	std::string mVideoFiltersPath;
	std::string mUserVideoFiltersPath;
	std::string mEmulationStationPath;
	std::string mUserEmulationStationPath;

	std::string mTimeZonesPath;
	std::string mRetroachivementSounds;
	std::string mUserRetroachivementSounds;

	std::string mUserManualPath;
	std::string mVersionInfoPath;
	std::string mKodiPath;
	std::string mBezelsUpdateUrl;
};
