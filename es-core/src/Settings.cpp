#include "Settings.h"

#include "utils/FileSystemUtil.h"
#include "Log.h"
#include "Scripting.h"
#include "utils/Platform.h"
#include <pugixml.hpp>
#include <algorithm>
#include <vector>
#include "utils/StringUtil.h"
#include "Paths.h"

Settings* Settings::sInstance = NULL;
bool Settings::sSystemAnimationsOff = false;
static std::string mEmptyString = "";
Delegate<ISettingsChangedEvent> Settings::settingChanged;

IMPLEMENT_STATIC_BOOL_SETTING(DebugText, false)
IMPLEMENT_STATIC_BOOL_SETTING(DebugImage, false)
IMPLEMENT_STATIC_BOOL_SETTING(DebugGrid, false)
IMPLEMENT_STATIC_BOOL_SETTING(DebugMouse, false)
IMPLEMENT_STATIC_BOOL_SETTING(ShowControllerActivity, true)
IMPLEMENT_STATIC_BOOL_SETTING(ShowControllerBattery, true)
IMPLEMENT_STATIC_BOOL_SETTING(DrawClock, true)
IMPLEMENT_STATIC_BOOL_SETTING(ClockMode12, false)
IMPLEMENT_STATIC_BOOL_SETTING(ClockSeconds, false)
IMPLEMENT_STATIC_BOOL_SETTING(DrawFramerate, false)
IMPLEMENT_STATIC_BOOL_SETTING(UseFileCache, true)
IMPLEMENT_STATIC_BOOL_SETTING(VolumePopup, true)
IMPLEMENT_STATIC_BOOL_SETTING(BackgroundMusic, true)
IMPLEMENT_STATIC_BOOL_SETTING(VSync, true)
IMPLEMENT_STATIC_BOOL_SETTING(ForceRTL, false)
IMPLEMENT_STATIC_BOOL_SETTING(PreloadMedias, false)
IMPLEMENT_STATIC_BOOL_SETTING(IgnoreLeadingArticles, false)
IMPLEMENT_STATIC_BOOL_SETTING(ShowFoldersFirst, true)
IMPLEMENT_STATIC_BOOL_SETTING(ScrollLoadMedias, false)
#ifdef __ANDROID__
// (there is none: it is the system that dims the screen, turns it off and has screensavers)
IMPLEMENT_STATIC_INT_SETTING(ScreenSaverTime, 0)
#else
IMPLEMENT_STATIC_INT_SETTING(ScreenSaverTime, 5 * 60 * 1000)
#endif
IMPLEMENT_STATIC_INT_SETTING(FpsLimit, 0)

#if WIN32
IMPLEMENT_STATIC_BOOL_SETTING(ShowNetworkIndicator, false)
#else
IMPLEMENT_STATIC_BOOL_SETTING(ShowNetworkIndicator, true)
#endif

void Settings::updateCachedSetting(const std::string& name)
{
	UPDATE_STATIC_BOOL_SETTING_EX("audio.bgmusic", BackgroundMusic)
	UPDATE_STATIC_BOOL_SETTING(DebugText)
	UPDATE_STATIC_BOOL_SETTING(DebugImage)
	UPDATE_STATIC_BOOL_SETTING(DebugGrid)
	UPDATE_STATIC_BOOL_SETTING(DebugMouse)
	UPDATE_STATIC_BOOL_SETTING(ShowControllerActivity)
	UPDATE_STATIC_BOOL_SETTING(ShowControllerBattery)
	UPDATE_STATIC_BOOL_SETTING(ShowNetworkIndicator)
	UPDATE_STATIC_BOOL_SETTING(DrawClock)
	UPDATE_STATIC_BOOL_SETTING(ClockMode12)
	UPDATE_STATIC_BOOL_SETTING(ClockSeconds)
	UPDATE_STATIC_BOOL_SETTING(DrawFramerate)
	UPDATE_STATIC_BOOL_SETTING(UseFileCache)
	UPDATE_STATIC_BOOL_SETTING(ScrollLoadMedias)
	UPDATE_STATIC_BOOL_SETTING(VolumePopup)
	UPDATE_STATIC_BOOL_SETTING(VSync)
	UPDATE_STATIC_BOOL_SETTING(ForceRTL)
	UPDATE_STATIC_BOOL_SETTING(PreloadMedias)
	UPDATE_STATIC_BOOL_SETTING(IgnoreLeadingArticles)		
	UPDATE_STATIC_BOOL_SETTING(ShowFoldersFirst)
	UPDATE_STATIC_INT_SETTING(ScreenSaverTime)
	UPDATE_STATIC_INT_SETTING(FpsLimit)

	if (name == "HiddenSystems")
	{
		mHiddenSystems.clear();

		for (auto hiddenSystem : Utils::String::split(mStringMap["HiddenSystems"], ';'))
			if (mHiddenSystems.find(hiddenSystem) == mHiddenSystems.cend())
				mHiddenSystems.insert(hiddenSystem);
	}

	if (mLoaded)
		settingChanged.invoke([name](ISettingsChangedEvent* c) { c->onSettingChanged(name); });
}

// these values are NOT saved to es_settings.xml
// since they're set through command-line arguments, and not the in-program settings menu
std::vector<const char*> settings_dont_save {
	{ "Debug" },
	{ "DebugText" },
	{ "DebugImage" },
	{ "DebugGrid" },
	{ "DebugMouse" },
	{ "ForceKid" },
	{ "ForceKiosk" },
	{ "IgnoreGamelist" },
	{ "HideConsole" },
	{ "ShowExit" },
	{ "ExitOnRebootRequired" },
	{ "HomeViewByDefault" },
	{ "AlternateSplashScreen" },
	{ "SplashScreen" },
	{ "SplashScreenProgress" },
	// { "VSync" },
	{ "FullscreenBorderless" },
	{ "Windowed" },
	{ "WindowWidth" },
	{ "WindowHeight" },
	{ "ScreenWidth" },
	{ "ScreenHeight" },
	{ "ScreenOffsetX" },
	{ "ScreenOffsetY" },
	{ "ScreenRotate" },
	{ "MonitorID" },
	{ "PackGamelists" },
	{ "BuildMultiDiskContentCache" }
};

Settings::Settings() : mLoaded(false)
{
	setDefaults();
	loadFile();
	mLoaded = true;
}

Settings* Settings::getInstance()
{
	if(sInstance == NULL)
		sInstance = new Settings();

	return sInstance;
}

void Settings::setDefaults()
{
	mBoolMap.clear();
	mIntMap.clear();

	mBoolMap["BackgroundJoystickInput"] = false;
	mBoolMap["ParseGamelistOnly"] = false;
	mBoolMap["ShowHiddenFiles"] = false;
	mBoolMap["ShowParentFolder"] = true;
	mBoolMap["IgnoreLeadingArticles"] = Settings::_IgnoreLeadingArticles;
	mBoolMap["ShowFoldersFirst"] = Settings::_ShowFoldersFirst;
	mBoolMap["DrawFramerate"] = false;
	mBoolMap["ScrollLoadMedias"] = false;	
#ifdef __ANDROID__
	mBoolMap["ShowExit"] = false; // (it is the home app: there is nowhere to go out to)
#else
	mBoolMap["ShowExit"] = true;
#endif
	mBoolMap["ExitOnRebootRequired"] = false;
	mBoolMap["Windowed"] = false;
	mBoolMap["SplashScreen"] = true;
	mStringMap["AlternateSplashScreen"] = "";
	mBoolMap["SplashScreenProgress"] = true;
	mBoolMap["StartupOnGameList"] = false;
	mStringMap["StartupSystem"] = "lastsystem";
	mStringMap["ShowTags"] = "";
	mBoolMap["UseFileCache"] = true;

#if WIN32
	mBoolMap["HidJoysticks"] = true;
	mBoolMap["ShowOnlyExit"] = true;
	mBoolMap["FullscreenBorderless"] = true;
#else
	mBoolMap["ShowOnlyExit"] = true;
	mBoolMap["FullscreenBorderless"] = false;
#endif
	mBoolMap["TTS"] = false;

	mIntMap["MonitorID"] = -1;

	// on screen keyboard (Android has its own; the option is for what has no touch screen, as a TV box)
#ifdef __ANDROID__
	mBoolMap["UseOSK"] = false;
#else
	mBoolMap["UseOSK"] = true;
#endif
    mBoolMap["DrawClock"] = Settings::_DrawClock;
	mBoolMap["ClockMode12"] = Settings::_ClockMode12;
	mBoolMap["ClockSeconds"] = Settings::_ClockSeconds;
	mBoolMap["ForceRTL"] = Settings::_ForceRTL;
	mBoolMap["ShowControllerNotifications"] = true;	
	mBoolMap["AskForController"] = true; // when there is none (see GuiControllerWait)
	mBoolMap["ShowGunsNotifications"] = true;
	mBoolMap["ShowControllerActivity"] = Settings::_ShowControllerActivity;
	mBoolMap["ShowControllerBattery"] = Settings::_ShowControllerBattery;
    mIntMap["SystemVolume"] = 95;
	mIntMap["OverlayDpi"] = 237; // the density the status line (as the overlay's menu) is sized for; 0: by the height of the screen
    mBoolMap["Overscan"] = false;
    mStringMap["Language"] = ""; // retrobox: empty = auto (system language)
    mStringMap["RetroboxSystemSettings"] = ""; // retrobox: console mode's system settings program, set by Retrobox
    mStringMap["INPUT P1"] = "DEFAULT";
    mStringMap["INPUT P2"] = "DEFAULT";
    mStringMap["INPUT P3"] = "DEFAULT";
    mStringMap["INPUT P4"] = "DEFAULT";
    mStringMap["INPUT P5"] = "DEFAULT";
    mStringMap["Overclock"] = "none";

	mBoolMap["VSync"] = Settings::_VSync;
	mStringMap["FolderViewMode"] = "never";
	mStringMap["HiddenSystems"] = "";

	mBoolMap["FirstJoystickOnly"] = false;
    mBoolMap["EnableSounds"] = true;
	mBoolMap["ShowHelpPrompts"] = true;
	mStringMap["ButtonGlyphs"] = ""; // (a folder of resources/help; none: the theme decides)
	mBoolMap["ScrapeRatings"] = true;
	mBoolMap["ScrapeNames"] = true;	
	mBoolMap["ScrapeDescription"] = true;
	mBoolMap["ScrapePadToKey"] = true;
	mBoolMap["ScrapeOverWrite"] = true;	
	mBoolMap["ScrapePauseInGame"] = false;
	mIntMap["ScrapeInGameRest"] = 1000; // ms between two games of the scraper while one is being played
	mBoolMap["ScrapeAskOnConflict"] = false;
	mBoolMap["IgnoreGamelist"] = false;
	mBoolMap["HideConsole"] = true;
	mBoolMap["QuickSystemSelect"] = false;
	mStringMap["HomeView"] = ""; // Home and its sections: on, off, or what the machine asks for (see HomeViewByDefault)
	mBoolMap["HomeViewByDefault"] = false; // (for the settings of the machine, see setDefaults)
	mBoolMap["HomeAppsList"] = false;
	mStringMap["DockStyle"] = ""; // the colors of the buttons of the dock: empty, as the theme (see HomeViewRender)
	mBoolMap["AppsShowHidden"] = false;
	mBoolMap["AppsShowGames"] = false;
	mStringMap["TopBarMode"] = "indicators"; // what is at the top of the main screens: indicators (of the frontend), none, or (Android) system: its bar
	mStringMap["AppsSort"] = "name"; // order of the drawer: name, name-desc, category, last, most
	mStringMap["AppsColumns"] = "0"; // apps in a row of the grid of the apps ("0": as many as fit)
	mStringMap["HomeTiles"] = "";
#ifdef __ANDROID__
	mStringMap["WallpaperMode"] = "system"; // a launcher shows the wallpaper of the phone
#else
	mStringMap["WallpaperMode"] = "default";
#endif
	mStringMap["WallpaperFixed"] = "";
#ifdef __ANDROID__
	mStringMap["LogLevel"] = "information"; // (for now: the log is also in logcat, adb logcat -s RetroStation)
#endif
#ifdef __ANDROID__
	mStringMap["DataFolder"] = ""; // the one of Paths::setDataPath, when the user has chosen one
	mStringMap["CatalogUrl"] = "https://raw.githubusercontent.com/RetroboxProject/retrobox-core/catalog/catalog.xml"; // (see Catalog.h)
	mBoolMap["SystemSetup"] = false; // whether the first screen of a console was gone through (see GuiSystemSetup)
	mStringMap["AndroidSetup"] = ""; // what was missing when the setup was confirmed (see GuiAndroidSetup)
	mBoolMap["AndroidNotifications"] = true; // the downloads and the other tasks, in the notifications of Android
#endif
	mStringMap["RomsFolder"] = ""; // without Retrobox: where the folders of the ROMs are (see RomsFolder.h)
	mStringMap["WallpaperColor"] = "auto"; // white or black, as the menu, or the id of a color of ImagoPalette.h
	mStringMap["WallpaperPattern"] = "squares";
	mStringMap["StartupSection"] = "home";
#ifdef __ANDROID__
	mStringMap["MinimizedSection"] = "home"; // (it is its button that does it)
#else
	mStringMap["MinimizedSection"] = "now-playing"; // what is seen when a game or an app is minimized: home or now-playing
#endif
	mStringMap["WallpaperFade"] = "1000";
	mStringMap["StatsSystem"] = "";
	mStringMap["StatsTop"] = "5";
	mStringMap["WallpaperInterval"] = "60";
	mBoolMap["WallpaperKenBurns"] = false;
	mBoolMap["MoveCarousel"] = true;
	mBoolMap["SaveGamelistsOnExit"] = true;
	mStringMap["ShowBattery"] = "text";
	mBoolMap["CheckBiosesAtLaunch"] = true;
	mBoolMap["RemoveMultiDiskContent"] = true;
	mBoolMap["PackGamelists"] = false;
	mBoolMap["BuildMultiDiskContentCache"] = false;	

	mBoolMap["ShowNetworkIndicator"] = Settings::_ShowNetworkIndicator;

	mBoolMap["Debug"] = false;

	mBoolMap["InvertButtons"] = false;
#ifdef __ANDROID__
	mStringMap["MenuFontScale"] = "1.25"; // (to be touched)
#else
	mStringMap["MenuFontScale"] = "1.0";
#endif
#ifdef __ANDROID__
	mBoolMap["SelectOpensMenu"] = true;
#else
	mBoolMap["SelectOpensMenu"] = false; // as in Batocera; the sessions of retrobox-console-settings turn it on
#endif

	mBoolMap["GameOptionsAtNorth"] = false;
	mBoolMap["GameInfo"] = true;
	mBoolMap["GameInfoHeader"] = false;
#ifdef __ANDROID__
	// (the game that is open is managed from its info: resume, close; and the game is not started by a slip of the thumb)
	mBoolMap["GameInfoOnPress"] = true;
	mBoolMap["AndroidRootMode"] = false;
	mBoolMap["AndroidDetectOpenGame"] = false; // (without root)
#else
	mBoolMap["GameInfoOnPress"] = false;
#endif
	mBoolMap["LoadEmptySystems"] = false;
	mBoolMap["HideUniqueGroups"] = true;
	mBoolMap["DrawGunCrosshair"] = true;
	
	mIntMap["RecentlyScrappedFilter"] = 3;
	mIntMap["ScraperMediaFilter"] = 1;
	mIntMap["IndexDirectoryDepth"] = 0; // 0 = unlimited
	
	mIntMap["ScreenSaverTime"] = Settings::_ScreenSaverTime;
	mIntMap["TouchSlop"] = 20; // (see Renderer::getTouchSlop)
	mIntMap["FpsLimit"] = 0;
	mIntMap["UpdateChordTime"] = 750; // ms that a game that starts waits, in black, for L1+R1 (its emulator is updated). 0: they have to be held already
	mIntMap["AntiAliasing"] = 0;
	mIntMap["ScraperResizeWidth"] = 640;
	mIntMap["ScraperResizeHeight"] = 0;

	// Dynamically scale MaxVRAM based on total system RAM
	// getTotalSystemMemory returns bytes, divide by 1024^2 for MB
	unsigned long long totalRamBytes = Utils::Platform::getTotalSystemMemory();
	int totalRamMB = static_cast<int>(totalRamBytes / (1024ULL * 1024ULL));

	// Fallback to 128MB VRAM if RAM detection fails (returns 0)
	if (totalRamMB == 0 || totalRamMB <= 1024) {
		mIntMap["MaxVRAM"] = 128;
	} else if (totalRamMB <= 2048) {
		mIntMap["MaxVRAM"] = 256;
	} else if (totalRamMB <= 4096) {
		mIntMap["MaxVRAM"] = 384;
	} else {
		mIntMap["MaxVRAM"] = 512;
	}

	mStringMap["TransitionStyle"] = "auto";
	mStringMap["GameTransitionStyle"] = "auto";

	mStringMap["ThemeSet"] = "";
	mStringMap["ScreenSaverBehavior"] = "dim";
	mStringMap["GamelistViewStyle"] = "automatic";

	mStringMap["Scraper"] = "ScreenScraper";
	mStringMap["ScrapperImageSrc"] = "ss";
	mStringMap["ScrapperThumbSrc"] = "box-2D";
	mStringMap["ScrapperLogoSrc"] = "wheel";
	mBoolMap["ScrapeVideos"] = false;
	mStringMap["SteamGridDBApiKey"] = "";
	mBoolMap["ScrapeShortTitle"] = false;

	mBoolMap["ScreenSaverDateTime"] = false;
	mStringMap["ScreenSaverDateFormat"] = "%Y-%m-%d";
	mStringMap["ScreenSaverTimeFormat"] = "%H:%M:%S";
	mBoolMap["ScreenSaverMarquee"] = true;
	mBoolMap["ScreenSaverControls"] = true;
	mStringMap["ScreenSaverGameInfo"] = "never";
	mBoolMap["StretchVideoOnScreenSaver"] = false;
	mStringMap["PowerSaverMode"] = "default"; 

	mBoolMap["StopMusicOnScreenSaver"] = true;

	mIntMap["ScreenSaverSwapImageTimeout"] = 10000;
	mBoolMap["SlideshowScreenSaverStretch"] = false;
	mBoolMap["SlideshowScreenSaverCustomImageSource"] = false;
	mStringMap["SlideshowScreenSaverImageFilter"] = ".png,.jpg";
	mBoolMap["SlideshowScreenSaverRecurse"] = false;
	mBoolMap["SlideshowScreenSaverGameName"] = true;
	mStringMap["ScreenSaverDecorations"] = "systems";

	mBoolMap["ShowCheevosIcon"] = true;

	mBoolMap["ShowWheelIconOnGames"] = true;
	mBoolMap["ShowGunIconOnGames"] = true;
	mBoolMap["ShowTrackballIconOnGames"] = true;
	mBoolMap["ShowSpinnerIconOnGames"] = true;
	mBoolMap["ShowMultiDiscIcon"] = true;

	mBoolMap["SlideshowScreenSaverCustomVideoSource"] = false;
	mStringMap["SlideshowScreenSaverVideoFilter"] = ".mp4,.avi";
	mBoolMap["SlideshowScreenSaverVideoRecurse"] = false;

	// This setting only applies to raspberry pi but set it for all platforms so
	// we don't get a warning if we encounter it on a different platform
	mBoolMap["VideoOmxPlayer"] = false;

	#if defined(_RPI_)
		// we're defaulting to OMX Player for full screen video on the Pi
		mBoolMap["ScreenSaverOmxPlayer"] = true;
	#else
		mBoolMap["ScreenSaverOmxPlayer"] = false;
	#endif

	mIntMap["ScreenSaverSwapVideoTimeout"] = 30000;

	mBoolMap["VideoAudio"] = true;
	mBoolMap["ScreenSaverVideoMute"] = false;
	mBoolMap["VideoLowersMusic"] = true;
	mBoolMap["VolumePopup"] = Settings::_VolumePopup;
	mBoolMap["RightStickVolume"] = true;

	mIntMap["MusicVolume"] = 128;
	mIntMap["audio.ingame_volume"] = 70;
	mBoolMap["audio.stream_in_games"] = false;

	// Audio out device for Video playback using OMX player.
	mStringMap["OMXAudioDev"] = "both";
	mStringMap["CollectionSystemsAuto"] = "all,favorites"; // 2players,4players,favorites,recent
	mStringMap["CollectionSystemsCustom"] = "";
	mBoolMap["SortAllSystems"] = true; 
	mStringMap["SortSystems"] = "manufacturer";
	
	mStringMap["UseCustomCollectionsSystemEx"] = "";
	
	mBoolMap["HiddenSystemsShowGames"] = true;
	mBoolMap["CollectionShowSystemInfo"] = true;
	mBoolMap["FavoritesFirst"] = false;

	mBoolMap["LocalArt"] = false;
	mBoolMap["OwnLibrary"] = true; // (see MediaLibrary)
	mBoolMap["WebServices"] = false;

	// Audio out device for volume control
	#ifdef _RPI_
		mStringMap["AudioDevice"] = "PCM";
	#else
		mStringMap["AudioDevice"] = "Master";
	#endif

	mStringMap["AudioCard"] = "default";
	mStringMap["UIMode"] = "Full";
	mStringMap["UIMode_passkey"] = "aaaba"; 
	mBoolMap["ForceKiosk"] = false;
	mBoolMap["ForceKid"] = false;
	mBoolMap["ForceDisableFilters"] = false;

	mStringMap["ThemeColorSet"] = "";
	mStringMap["ThemeIconSet"] = "";
	mStringMap["ThemeMenu"] = "";
	mStringMap["ThemeSystemView"] = "";
	mStringMap["ThemeGamelistView"] = "";
	mStringMap["ThemeRegionName"] = "";
	mStringMap["DefaultGridSize"] = "";

	mBoolMap["CheckUpdatesAtStart"] = true;
	mBoolMap["DeveloperOptions"] = false;

	mBoolMap["AsyncImages"] = true;
	mBoolMap["PreloadMedias"] = Settings::_PreloadMedias;
	mBoolMap["OptimizeVRAM"] = true;
	mBoolMap["SmoothImages"] = true;
	mBoolMap["OptimizeVideo"] = true;

	mBoolMap["ShowFilenames"] = false;

#if defined(RK3128)
	// no compositor, so the emulator needs the display ES would keep
	mBoolMap["HideWindow"] = true;
#else
	mBoolMap["HideWindow"] = false;
#endif

	mBoolMap["HideWindowFullReinit"] = false;

	// Home mode: ES stays alive behind the running game and can be brought back to the front
	// (see GameSession). Off: the game blocks ES, as it always did.
	// With it on, home_mode = 0 in games.ini leaves a game or a system out
	mBoolMap["HomeMode"] = false;
	mStringMap["HomeHomeButton"] = "a"; // with the hotkey, to go to Home from ES
	mStringMap["GalleryGroup"] = "none"; // how the screenshots are grouped: none, game or date
	mStringMap["OsdPosition"] = "topright"; // corner of the screen for notifications: topright or topleft
	mStringMap["HomeNowPlayingButton"] = "b"; // with the hotkey, to go to the Now playing screen from ES
	mStringMap["HomePauseCommand"] = "retrobox-suspend sync"; // pauses the game while ES is in front
	mStringMap["HomeResumeCommand"] = "retrobox-resume"; // brings the game's window to the front

	mIntMap["WindowWidth"]   = 0;
	mIntMap["WindowHeight"]  = 0;
	mIntMap["ScreenWidth"]   = 0;
	mIntMap["ScreenHeight"]  = 0;
	mIntMap["ScreenOffsetX"] = 0;
	mIntMap["ScreenOffsetY"] = 0;
	mIntMap["ScreenRotate"]  = 0;

	mStringMap["INPUT P1NAME"] = "DEFAULT";
	mStringMap["INPUT P2NAME"] = "DEFAULT";
	mStringMap["INPUT P3NAME"] = "DEFAULT";
	mStringMap["INPUT P4NAME"] = "DEFAULT";
	mStringMap["INPUT P5NAME"] = "DEFAULT";
	mStringMap["INPUT P6NAME"] = "DEFAULT";
	mStringMap["INPUT P7NAME"] = "DEFAULT";
	mStringMap["INPUT P8NAME"] = "DEFAULT";

	// Audio settings
	mBoolMap["audio.bgmusic"] = Settings::_BackgroundMusic;
	mBoolMap["audio.persystem"] = false;
	mBoolMap["audio.display_titles"] = true;
	mBoolMap["audio.thememusics"] = true;
	mIntMap["audio.display_titles_time"] = 10;

	mBoolMap["NetPlayCheckIndexesAtStart"] = false;
	mBoolMap["NetPlayAutomaticallyCreateLobby"] = false;
	mBoolMap["NetPlayShowOnlyRelayServerGames"] = false;
	mBoolMap["NetPlayShowMissingGames"] = false;
	
	mBoolMap["CheevosCheckIndexesAtStart"] = false;	

	mBoolMap["AllImagesAsync"] = true;

#if WIN32
	mBoolMap["updates.enabled"] = true;
	mBoolMap["kodi.enabled"] = false;
	mBoolMap["wifi.enabled"] = false;
#endif

	mFloatMap["GunMoveTolerence"] = 2.5;

	// What the machine asks for when the frontend is all its interface, that is, in the sessions of retrobox-console-settings (which
	// has the file; others can be in retrostation.cfg.d). It is what there is until the user chooses another thing
	if (Utils::Platform::isRetroboxSession())
		for (const std::string& path : Paths::getConfigFiles(Paths::getSystemConfigPath() + "/retrostation.cfg"))
			readFile(path);

	mWasChanged = false;
	mDefaultBoolMap = mBoolMap;
	mDefaultIntMap = mIntMap;
	mDefaultFloatMap = mFloatMap;
	mDefaultStringMap = mStringMap;
}

template <typename K, typename V>
void saveMap(pugi::xml_node &node, std::map<K, V>& map, const char* type, std::map<K, V>& defaultMap, V defaultValue)
{
	for(auto iter = map.cbegin(); iter != map.cend(); iter++)
	{
		// key is on the "don't save" list, so don't save it
		if(std::find(settings_dont_save.cbegin(), settings_dont_save.cend(), iter->first) != settings_dont_save.cend())
			continue;

		auto def = defaultMap.find(iter->first);
		if (def != defaultMap.cend() && def->second == iter->second)
			continue;

		if (def == defaultMap.cend() && iter->second == defaultValue)
			continue;

		pugi::xml_node parent_node= node.append_child(type);
		parent_node.append_attribute("name").set_value(iter->first.c_str());
		parent_node.append_attribute("value").set_value(iter->second);
	}
}

bool Settings::saveFile()
{
	if (!mWasChanged)
		return false;

	mWasChanged = false;

	LOG(LogDebug) << "Settings::saveFile() : Saving Settings to file.";

	const std::string path = Paths::getUserEmulationStationPath() + "/es_settings.cfg";

	pugi::xml_document doc;

	pugi::xml_node config = doc.append_child("config"); // root element

	saveMap<std::string, bool>(config, mBoolMap, "bool", mDefaultBoolMap, false);
	saveMap<std::string, int>(config, mIntMap, "int", mDefaultIntMap, 0);
	saveMap<std::string, float>(config, mFloatMap, "float", mDefaultFloatMap, 0);

	//saveMap<std::string, std::string>(config, mStringMap, "string");
	for(auto iter = mStringMap.cbegin(); iter != mStringMap.cend(); iter++)
	{
		// key is on the "don't save" list, so don't save it
		if (std::find(settings_dont_save.cbegin(), settings_dont_save.cend(), iter->first) != settings_dont_save.cend())
			continue;

		// Value is not known, and empty, don't save it
		auto def = mDefaultStringMap.find(iter->first);
		if (def == mDefaultStringMap.cend() && iter->second.empty())
			continue;

		// Value is know and has default value, don't save it
		if (def != mDefaultStringMap.cend() && def->second == iter->second)
			continue;

		pugi::xml_node node = config.append_child("string");
		node.append_attribute("name").set_value(iter->first.c_str());
		node.append_attribute("value").set_value(iter->second.c_str());
	}

	// (under another name until it is whole: this app may be ended at any moment)
	const std::string temporary = path + ".tmp";
	if (!doc.save_file(WINSTRINGW(temporary).c_str()) || !Utils::FileSystem::renameFile(temporary, path))
		LOG(LogError) << "Could not save " << path;

	Scripting::fireEvent("config-changed");
	Scripting::fireEvent("settings-changed");

	if (mSavedCallback)
		mSavedCallback();

	return true;
}

// Takes the values of a file of settings: false if there is none that can be read
bool Settings::readFile(const std::string& path)
{
	if(!Utils::FileSystem::exists(path))
		return false;

	pugi::xml_document doc;
	pugi::xml_parse_result result = doc.load_file(WINSTRINGW(path).c_str());
	if(!result)
	{
		LOG(LogError) << "Could not parse " << path << "!\n   " << result.description();
		return false;
	}

	pugi::xml_node root = doc;

	pugi::xml_node config = doc.child("config");
	if (config)
		root = config;

	for(pugi::xml_node node = root.child("bool"); node; node = node.next_sibling("bool"))
		setBool(node.attribute("name").as_string(), node.attribute("value").as_bool());
	for(pugi::xml_node node = root.child("int"); node; node = node.next_sibling("int"))
		setInt(node.attribute("name").as_string(), node.attribute("value").as_int());
	for(pugi::xml_node node = root.child("float"); node; node = node.next_sibling("float"))
		setFloat(node.attribute("name").as_string(), node.attribute("value").as_float());
	for(pugi::xml_node node = root.child("string"); node; node = node.next_sibling("string"))
		setString(node.attribute("name").as_string(), node.attribute("value").as_string());

	return true;
}

void Settings::loadFile()
{
	if (!readFile(Paths::getUserEmulationStationPath() + "/es_settings.cfg"))
		return;

	// Migrate old preferences
	auto it = mBoolMap.find("UseCustomCollectionsSystem");
	if (it != mBoolMap.cend())
	{
		if (it->second == false)
			mStringMap["UseCustomCollectionsSystemEx"] = "false";

		mBoolMap.erase(it);
	}

#ifdef __ANDROID__
	setInt("ScreenSaverTime", 0); // (from when there was one)
#endif

	mWasChanged = false;
}

//Print a warning message if the setting we're trying to get doesn't already exist in the map, then return the value in the map.
#define SETTINGS_GETSET(type, mapName, getMethodName, setMethodName, defaultValue) type Settings::getMethodName(const std::string& name) \
{ \
	std::shared_lock<std::shared_mutex> lock(mMapsLock); \
	auto it = mapName.find(name); \
	if (it == mapName.cend()) \
		return defaultValue; \
\
	return it->second; \
} \
bool Settings::setMethodName(const std::string& name, type value) \
{ \
	std::unique_lock<std::shared_mutex> lock(mMapsLock); \
	if (mapName.count(name) == 0 || mapName[name] != value) { \
		mapName[name] = value; \
		lock.unlock(); \
		if (std::find(settings_dont_save.cbegin(), settings_dont_save.cend(), name) == settings_dont_save.cend()) \
			mWasChanged = true; \
		updateCachedSetting(name); \
		return true; \
	} \
	return false; \
}

SETTINGS_GETSET(bool, mBoolMap, getBool, setBool, false);
SETTINGS_GETSET(int, mIntMap, getInt, setInt, 0);
SETTINGS_GETSET(float, mFloatMap, getFloat, setFloat, 0.0f);

std::string Settings::getDefaultString(const std::string& name)
{
	auto it = mDefaultStringMap.find(name);
	return it == mDefaultStringMap.cend() ? "" : it->second;
}

std::string Settings::getString(const std::string& name)
{
	std::shared_lock<std::shared_mutex> lock(mMapsLock);
	auto it = mStringMap.find(name);
	if (it == mStringMap.cend())
		return mEmptyString;

	return it->second;
}

bool Settings::setString(const std::string& name, const std::string& value)
{
	std::unique_lock<std::shared_mutex> lock(mMapsLock);
	if (mStringMap.count(name) == 0 || mStringMap[name] != value)
	{
		if (value == "" && mStringMap.count(name) == 0)
			return false;

		mStringMap[name] = value;
		lock.unlock();

		if (std::find(settings_dont_save.cbegin(), settings_dont_save.cend(), name) == settings_dont_save.cend())
			mWasChanged = true;

		updateCachedSetting(name);
		return true;
	}

	return false;
}

void Settings::clearStrings(const std::string& prefix, const std::string& suffix)
{
	for (const auto& setting : mStringMap)
		if (!setting.second.empty() && Utils::String::startsWith(setting.first, prefix) && Utils::String::endsWith(setting.first, suffix))
			setString(setting.first, "");
}

std::map<std::string, std::string> Settings::take(const std::function<bool(const std::string&)>& isTaken)
{
	std::unique_lock<std::shared_mutex> lock(mMapsLock);
	std::map<std::string, std::string> taken;

	for (auto it = mStringMap.cbegin(); it != mStringMap.cend(); )
	{
		const auto setting = it++;
		if (isTaken(setting->first))
		{
			taken.insert(*setting);
			mStringMap.erase(setting);
		}
	}

	for (auto it = mBoolMap.cbegin(); it != mBoolMap.cend(); )
	{
		const auto setting = it++;
		if (isTaken(setting->first))
		{
			taken[setting->first] = setting->second ? "1" : "0";
			mBoolMap.erase(setting);
		}
	}

	if (!taken.empty())
		mWasChanged = true;

	return taken;
}

SettingType Settings::getSettingType(const std::string& name)
{
	std::shared_lock<std::shared_mutex> lock(mMapsLock);
	if (mStringMap.find(name) != mStringMap.cend())
		return SettingType::String;

	if (mBoolMap.find(name) != mBoolMap.cend())
		return SettingType::Bool;

	if (mIntMap.find(name) != mIntMap.cend())
		return SettingType::Int;

	if (mFloatMap.find(name) != mFloatMap.cend())
		return SettingType::Float;

	return SettingType::Unknown;
}

std::vector<std::string> Settings::getSettingsNames()
{
	std::vector<std::string> ret;
	std::shared_lock<std::shared_mutex> lock(mMapsLock);

	for (auto item : mStringMap)
		ret.push_back(item.first);

	for (auto item : mBoolMap)
		ret.push_back(item.first);

	for (auto item : mIntMap)
		ret.push_back(item.first);

	for (auto item : mFloatMap)
		ret.push_back(item.first);

	return ret;
}
