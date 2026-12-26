#include "guis/GuiMenu.h"
#include "GameSession.h"
#include "guis/GuiMobileConfig.h"
#include "guis/GuiRommSettings.h"
#include "romm/RommConfig.h"

#include "components/OptionListComponent.h"
#include "components/SliderComponent.h"
#include "components/SwitchComponent.h"
#include "guis/GuiCollectionSystemsOptions.h"
#include "guis/GuiDetectDevice.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiScraperStart.h"
#include "guis/GuiHashStart.h"
#include "guis/GuiThemeInstaller.h"
#include "guis/GuiBezelInstaller.h"
#include "guis/GuiBatoceraStore.h"
#include "guis/GuiSettings.h"
#include "guis/GuiRetroAchievements.h"
#include "guis/GuiGamelistOptions.h"
#include "guis/GuiImageViewer.h"
#include "guis/GuiNetPlaySettings.h"
#include "guis/GuiRetroAchievementsSettings.h"
#include "guis/GuiSystemInformation.h"
#include "guis/GuiCalendar.h"
#include "guis/GuiClock.h"
#include "guis/GuiControllersSettings.h"
#include "views/UIModeController.h"
#include "views/ViewController.h"
#include "CollectionSystemManager.h"
#include "EmulationStation.h"
#include "Scripting.h"
#include "SystemData.h"
#include "VolumeControl.h"
#include <SDL_events.h>
#include <algorithm>
#include "utils/Platform.h"
#include "utils/FileSystemUtil.h"
#include "resources/Font.h"
#include "LocaleES.h"
#ifdef __ANDROID__
#include "guis/GuiAndroidSetup.h"
#endif
#include "guis/GuiDisplayTrial.h"

#include "SystemConf.h"
#include "ApiSystem.h"
#include "tasks/TaskProcess.h"
#include "views/TaskView.h"
#include "views/HomeView.h"
#include "views/AppsView.h"
#include "InputManager.h"
#include "AudioManager.h"
#include "FavoriteMusicManager.h"
#include "guis/GuiFavoriteMusicSelector.h"
#include "guis/GuiMusicServicePairing.h"
#include "streaming/MusicService.h"

#include <LibretroRatio.h>
#include "guis/GuiUpdate.h"
#include "guis/GuiInstallStart.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "guis/GuiBackupStart.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiWifi.h"
#include "guis/GuiBluetoothPair.h"
#if defined(HAVE_NETWORKMANAGER)
#include "guis/GuiNetworkSettings.h"
#include "NetworkManagerClient.h"
#endif
#include "guis/GuiBluetoothDevices.h"
#include "scrapers/ThreadedScraper.h"
#include "FileSorts.h"
#include "ThreadedHasher.h"
#include "ThreadedBluetooth.h"
#include "views/gamelist/IGameListView.h"
#include "components/MultiLineMenuEntry.h"
#include "components/BatteryIndicatorComponent.h"
#include "GuiLoading.h"
#include "guis/GuiBios.h"
#include "guis/GuiKeyMappingEditor.h"
#include "Gamelist.h"
#include "TextToSpeech.h"
#include "Paths.h"
#include <set>

#if !WIN32
#include <vector>
#include <string>
#include <utility>
#include <array>
#include "tasks/SystemUpdate.h"
#include <memory>
#include <sstream>
#include <cstdio>
#endif

#if WIN32
#include "Win32ApiSystem.h"
#endif


void GuiMenu::openServicesSettings()
{
	auto s = new GuiSettings(mWindow, _("SERVICES").c_str());

	auto services = ApiSystem::getInstance()->getServices();
	for(unsigned int i = 0; i < services.size(); i++) {
	  auto service_enabled = std::make_shared<SwitchComponent>(mWindow);
	  service_enabled->setState(services[i].enabled);
	  s->addWithLabel(services[i].name, service_enabled);
	  service_enabled->setOnChangedCallback([services, i, service_enabled]()
	  {
	    ApiSystem::getInstance()->enableService(services[i].name, service_enabled->getState());
	  });
	}

	mWindow->pushGui(s);
}

void GuiMenu::openDmdSettings()
{
	auto s = new GuiSettings(mWindow, _("DMD").c_str());
	Window* window = mWindow;

	// server
	auto services = ApiSystem::getInstance()->getServices();
	std::string current_server = "";
	for(unsigned int i = 0; i < services.size(); i++) {
	  if(services[i].enabled) {
	    if(services[i].name == "dmd_real")      current_server = "dmd_real";
	    if(services[i].name == "dmd_simulator") current_server = "dmd_simulator";
	  }
	}
	auto server = std::make_shared< OptionListComponent<std::string> >(window, _("SERVER"), false);
	server->addRange({ { _("DISABLED"), "" }, { _("DMDSERVER (for real DMD)"), "dmd_real" }, { _("SIMULATOR (for web DMD)"), "dmd_simulator" } }, current_server);
	s->addWithDescription(_("SERVER"), _("DMD server"), server);

	// format
	auto format = std::make_shared< OptionListComponent<std::string> >(window, _("FORMAT"), false);
	std::string current_format = SystemConf::getInstance()->get("dmd.format");
	format->addRange({ { _("AUTO"), "" }, { "SD", "sd" }, { "HD", "hd" } }, current_format);
	s->addWithDescription(_("FORMAT"), _("DMD matrix size"), format);

	s->addGroup("ZEDMD");

	// zedmd.brightness
	auto zedmd_brightness = std::make_shared< OptionListComponent<std::string> >(window, _("BRIGHTNESS"), false);
	std::string current_zedmd_brightness = SystemConf::getInstance()->get("dmd.zedmd.brightness");
	zedmd_brightness->addRange({ { _("AUTO"), "" }, { "0", "0" }, { "1", "1" }, { "2", "2" }, { "3", "3" }, { "4", "4" }, { "5", "5" }, { "6", "6" }, { "7", "7" }, { "8", "8" }, { "9", "9" }, { "10", "10" }, { "11", "11" }, { "12", "12" }, { "13", "13" }, { "14", "14" }, { "15", "15" } }, current_zedmd_brightness);
	s->addWithLabel(_("BRIGHTNESS"), zedmd_brightness);

	s->addSaveFunc([window, server, format, zedmd_brightness, current_server, current_format, current_zedmd_brightness] {
	  bool needRestart = false;
	  bool needSave    = false;

	  if(current_format != format->getSelected()) {
	    SystemConf::getInstance()->set("dmd.format", format->getSelected());
	    needSave = true;
	  }
	  if(current_zedmd_brightness != zedmd_brightness->getSelected()) {
	    SystemConf::getInstance()->set("dmd.zedmd.brightness", zedmd_brightness->getSelected());
	    needRestart = true;
	    needSave = true;
	  }

	  if(server->getSelected() != current_server) {
	    needRestart = true;
	  }

	  if(needSave) {
	    SystemConf::getInstance()->saveSystemConf();
	  }

	  if(needRestart) {
	    bool stopped = false;
	    bool started = false;

	    // stop the existing server
	    if(current_server != "") {
	      ApiSystem::getInstance()->enableService(current_server, false);
	      stopped = true;
	    }
	    // start the new server
	    if(server->getSelected() != "") {
	      ApiSystem::getInstance()->enableService(server->getSelected(), true);
	      started = true;
	    }

	    if(stopped && !started) {
	      window->displayNotificationMessage(_U("\uF011  ") + _("DMDSERVER stopped"));
	    } else if(stopped && started) {
	      window->displayNotificationMessage(_U("\uF011  ") + _("DMDSERVER restarted"));
	    } else if(!stopped && started) {
	      window->displayNotificationMessage(_U("\uF011  ") + _("DMDSERVER started"));
	    }
	  }
	});

	window->pushGui(s);
}

void GuiMenu::openMultiScreensSettings()
{
	auto s = new GuiSettings(mWindow, _("MULTISCREENS").c_str());
	Window* window = mWindow;

#ifdef BATOCERA
	s->addGroup(_("BACKGLASS / INFORMATION SCREEN"));

	// video device2
	std::vector<std::string> availableVideo2 = ApiSystem::getInstance()->getAvailableVideoOutputDevices();
	if (availableVideo2.size())
	{
	        if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BACKGLASS)) {
			// theme
			auto themes = ApiSystem::getInstance()->backglassThemes();
			auto selectedTheme = SystemConf::getInstance()->get("backglass.theme");
			auto theme = std::make_shared<OptionListComponent<std::string> >(mWindow, _("THEME"), false);

			std::vector<std::string> themeList;
			for (auto it = themes.begin(); it != themes.end(); it++)
			  themeList.push_back(*it);
			std::sort(themeList.begin(), themeList.end(), [](const std::string& a, const std::string& b) -> bool { return Utils::String::toLower(a).compare(Utils::String::toLower(b)) < 0; });

			theme->add(_("AUTO"), "auto", selectedTheme == "" || selectedTheme == "auto");
			for (auto themeName : themeList)
			  theme->add(themeName, themeName, themeName == selectedTheme);

			s->addWithLabel(_("THEME"), theme);
			s->addSaveFunc([theme]
			{
			  std::string oldTheme = SystemConf::getInstance()->get("backglass.theme");
			  if (oldTheme != theme->getSelected()) {
			    SystemConf::getInstance()->set("backglass.theme", theme->getSelected());
			    SystemConf::getInstance()->saveSystemConf();
			    ApiSystem::getInstance()->restartBackglass();
			  }
			});
		}

		auto optionsVideo2 = std::make_shared<OptionListComponent<std::string> >(mWindow, _("VIDEO OUTPUT"), false);
		std::string currentDevice2 = SystemConf::getInstance()->get("global.videooutput2");
		std::string currentDevice = SystemConf::getInstance()->get("global.videooutput");
		if (currentDevice2.empty()) currentDevice2 = "auto";

		bool vfound = false;
		for (auto it = availableVideo2.begin(); it != availableVideo2.end(); it++)
		{
		        if(currentDevice == (*it)) continue; // ignore the device of the first screen
			optionsVideo2->add((*it), (*it), currentDevice2 == (*it));
			if (currentDevice2 == (*it))
				vfound = true;
		}

		if (!vfound && currentDevice2 != "none")
			optionsVideo2->add(currentDevice2, currentDevice2, true);
		// add the none value
		optionsVideo2->add(_("NONE"), "none", currentDevice2 == "none");

		s->addWithLabel(_("VIDEO OUTPUT"), optionsVideo2);
		s->addSaveFunc([this, optionsVideo2, currentDevice2, s]
		{
			if (optionsVideo2->changed())
			{
				SystemConf::getInstance()->set("global.videooutput2", optionsVideo2->getSelected());
				SystemConf::getInstance()->saveSystemConf();
				s->setVariable("exitreboot", true);
			}
		});

		// video resolution2
		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::RESOLUTION)) {
		  auto videoModeOptionList2 = createVideoResolutionModeOptionList(mWindow, "es", "resolution2", optionsVideo2->getSelected() == "auto" ? "none" : optionsVideo2->getSelected());
		  s->addWithDescription(_("VIDEO MODE"), _("Sets the display's resolution."), videoModeOptionList2);
		  s->addSaveFunc([this, videoModeOptionList2, s] {
		    if(videoModeOptionList2->changed()) {
		      SystemConf::getInstance()->set("es.resolution2", videoModeOptionList2->getSelected());
		      SystemConf::getInstance()->saveSystemConf();
		      s->setVariable("exitreboot", true);
		    }
		  });
		}

		// video rotation2
		auto optionsRotation2 = std::make_shared<OptionListComponent<std::string> >(mWindow, _("ROTATION"), false);

		std::string selectedRotation2 = SystemConf::getInstance()->get("display.rotate2");
		if (selectedRotation2.empty())
		  selectedRotation2 = "auto";

		optionsRotation2->add(_("AUTO"),          "auto", selectedRotation2 == "auto");
		optionsRotation2->add(_("0 DEGREES"),        "0", selectedRotation2 == "0");
		optionsRotation2->add(_("90 DEGREES"),       "1", selectedRotation2 == "1");
		optionsRotation2->add(_("180 DEGREES"),      "2", selectedRotation2 == "2");
		optionsRotation2->add(_("270 DEGREES"),      "3", selectedRotation2 == "3");

		s->addWithLabel(_("SCREEN ROTATION"), optionsRotation2);

		s->addSaveFunc([this, optionsRotation2, selectedRotation2, s]
		{
		  if (optionsRotation2->changed()) {
		    SystemConf::getInstance()->set("display.rotate2", optionsRotation2->getSelected());
		    SystemConf::getInstance()->saveSystemConf();
		    s->setVariable("exitreboot", true);
		  }
		});
	}

	s->addGroup(_("DMD SCREEN"));

	// video device3
	std::vector<std::string> availableVideo3 = ApiSystem::getInstance()->getAvailableVideoOutputDevices();
	if (availableVideo3.size())
	{
		auto optionsVideo3 = std::make_shared<OptionListComponent<std::string> >(mWindow, _("VIDEO OUTPUT"), false);
		std::string currentDevice3 = SystemConf::getInstance()->get("global.videooutput3");
		std::string currentDevice = SystemConf::getInstance()->get("global.videooutput");
		if (currentDevice3.empty()) currentDevice3 = "auto";

		bool vfound = false;
		for (auto it = availableVideo3.begin(); it != availableVideo3.end(); it++)
		{
		        if(currentDevice == (*it)) continue; // ignore the device of the first screen
			optionsVideo3->add((*it), (*it), currentDevice3 == (*it));
			if (currentDevice3 == (*it))
				vfound = true;
		}

		if (!vfound)
			optionsVideo3->add(currentDevice3, currentDevice3, true);

		s->addWithLabel(_("VIDEO OUTPUT"), optionsVideo3);
		s->addSaveFunc([this, optionsVideo3, currentDevice3, s]
		{
			if (optionsVideo3->changed())
			{
				SystemConf::getInstance()->set("global.videooutput3", optionsVideo3->getSelected());
				SystemConf::getInstance()->saveSystemConf();
				s->setVariable("exitreboot", true);
			}
		});

		// video resolution3
		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::RESOLUTION)) {
		  auto videoModeOptionList3 = createVideoResolutionModeOptionList(mWindow, "es", "resolution3", optionsVideo3->getSelected() == "auto" ? "none" : optionsVideo3->getSelected());
		  s->addWithDescription(_("VIDEO MODE"), _("Sets the display's resolution."), videoModeOptionList3);
		  s->addSaveFunc([this, videoModeOptionList3, s] {
		    if(videoModeOptionList3->changed()) {
		      SystemConf::getInstance()->set("es.resolution3", videoModeOptionList3->getSelected());
		      SystemConf::getInstance()->saveSystemConf();
		      s->setVariable("exitreboot", true);
		    }
		  });
		}

		// video rotation3
		auto optionsRotation3 = std::make_shared<OptionListComponent<std::string> >(mWindow, _("ROTATION"), false);

		std::string selectedRotation3 = SystemConf::getInstance()->get("display.rotate3");
		if (selectedRotation3.empty())
		  selectedRotation3 = "auto";

		optionsRotation3->add(_("AUTO"),          "auto", selectedRotation3 == "auto");
		optionsRotation3->add(_("0 DEGREES"),        "0", selectedRotation3 == "0");
		optionsRotation3->add(_("90 DEGREES"),       "1", selectedRotation3 == "1");
		optionsRotation3->add(_("180 DEGREES"),      "2", selectedRotation3 == "2");
		optionsRotation3->add(_("270 DEGREES"),      "3", selectedRotation3 == "3");

		s->addWithLabel(_("SCREEN ROTATION"), optionsRotation3);

		s->addSaveFunc([this, optionsRotation3, selectedRotation3, s]
		{
		  if (optionsRotation3->changed())
		    {
		      SystemConf::getInstance()->set("display.rotate3", optionsRotation3->getSelected());
		      SystemConf::getInstance()->saveSystemConf();
		      s->setVariable("exitreboot", true);
		    }
		});
	}
#endif

	s->onFinalize([s, window]
	{
	  if (s->getVariable("exitreboot") && Settings::getInstance()->getBool("ExitOnRebootRequired"))
	    {
	      Utils::Platform::quitES(Utils::Platform::QuitMode::QUIT);
	      return;
	    }
	});

	window->pushGui(s);
}

void GuiMenu::addDeveloperVideoSettings(GuiSettings* s)
{
	Window* window = mWindow;

	s->addGroup(_("VIDEO OPTIONS"));

	// maximum vram
	auto max_vram = std::make_shared<SliderComponent>(mWindow, 40.f, 1000.f, 10.f, "Mb");
	max_vram->setValue((float)(Settings::getInstance()->getInt("MaxVRAM")));
	s->addWithLabel(_("VRAM LIMIT"), max_vram);
	s->addSaveFunc([max_vram] { Settings::getInstance()->setInt("MaxVRAM", (int)round(max_vram->getValue())); });

	s->addSwitch(_("SHOW FRAMERATE"), _("Also turns on the emulator's native FPS counter, if available."), "DrawFramerate", true, nullptr);
	s->addSwitch(_("VSYNC"), "VSync", true, [] { Renderer::setSwapInterval(); });

	// Antialiasing (solves flickering issues with AMD on Windows in some cases)
	auto antiAliasing = std::make_shared<OptionListComponent<int>>(mWindow, _("ANTI-ALIASING (MSAA)"), false);
	antiAliasing->add(_("DISABLED"), 0, Settings::getInstance()->getInt("AntiAliasing") == 0);
	antiAliasing->add("2X", 2, Settings::getInstance()->getInt("AntiAliasing") == 2);
	antiAliasing->add("4X", 4, Settings::getInstance()->getInt("AntiAliasing") == 4);
	if (!antiAliasing->hasSelection())
		antiAliasing->selectFirstItem();
	s->addWithLabel(_("ANTI-ALIASING (MSAA)"), antiAliasing);
	s->addSaveFunc([s, antiAliasing]
		{
			if (Settings::getInstance()->setInt("AntiAliasing", antiAliasing->getSelected()))
				s->setVariable("reboot", true);
		});

	s->addSwitch(_("SMOOTH IMAGES (BILINEAR FILTERING)"), _("When this is off, the pictures are drawn with nearest neighbour, unless the theme says otherwise."), "SmoothImages", true, [s] { s->setVariable("reloadAll", true); });

	auto fpsLimit = std::make_shared<OptionListComponent<int>>(mWindow, _("FPS LIMIT"), false);
	fpsLimit->add(_("NO"), 0, Settings::FpsLimit() == 0);
	fpsLimit->add("25", 25, Settings::FpsLimit() == 25);
	fpsLimit->add("30", 30, Settings::FpsLimit() == 30);
	fpsLimit->add("50", 50, Settings::FpsLimit() == 50);
	fpsLimit->add("60", 60, Settings::FpsLimit() == 60);
	fpsLimit->add("75", 75, Settings::FpsLimit() == 75);
	fpsLimit->add("90", 90, Settings::FpsLimit() == 90);
	fpsLimit->add("100", 100, Settings::FpsLimit() == 100);
	fpsLimit->add("120", 120, Settings::FpsLimit() == 120);
	fpsLimit->add("144", 144, Settings::FpsLimit() == 144);
	s->addWithLabel(_("FPS LIMIT"), fpsLimit);
	s->addSaveFunc([fpsLimit] { Settings::setFpsLimit(fpsLimit->getSelected()); });

	auto isSmallScreen = std::make_shared< OptionListComponent<std::string> >(mWindow, _("FORCE SMALL SCREEN THEMING"), false);
	isSmallScreen->addRange({ { _("AUTO"), "" },{ _("YES"), "true" },{ _("NO"), "false" } }, Settings::getInstance()->getString("ForceSmallScreen"));
	s->addWithLabel(_("FORCE SMALL SCREEN THEMING"), isSmallScreen);
	s->addSaveFunc([s, isSmallScreen] { if (Settings::getInstance()->setString("ForceSmallScreen", isSmallScreen->getSelected())) s->setVariable("reboot", true); });

#ifdef BATOCERA
	// overscan
	auto overscan_enabled = std::make_shared<SwitchComponent>(mWindow);
	overscan_enabled->setState(Settings::getInstance()->getBool("Overscan"));
	s->addWithLabel(_("OVERSCAN"), overscan_enabled);
	s->addSaveFunc([overscan_enabled]
	{
		if (Settings::getInstance()->getBool("Overscan") != overscan_enabled->getState())
		{
			Settings::getInstance()->setBool("Overscan", overscan_enabled->getState());
			ApiSystem::getInstance()->setOverscan(overscan_enabled->getState());
		}
	});

	auto gpus = ApiSystem::getInstance()->getGpus();
	if (gpus.size() > 1)
	{
		std::string selectedGpu = SystemConf::getInstance()->get("display.gpu");

		auto optionsGpu = std::make_shared<OptionListComponent<std::string> >(mWindow, _("GRAPHICS CARD"), false);
		optionsGpu->add(_("AUTO"), "", selectedGpu.empty());
		for (auto gpu : gpus)
		{
			auto pos = gpu.find(' ');
			if (pos != std::string::npos)
				optionsGpu->add(gpu.substr(pos + 1), gpu.substr(0, pos), selectedGpu == gpu.substr(0, pos));
		}
		if (!optionsGpu->hasSelection())
			optionsGpu->selectFirstItem();

		s->addWithDescription(_("GRAPHICS CARD"), _("The card that EmulationStation and games render on. The screen stays on the card it is plugged into."), optionsGpu);
		s->addSaveFunc([optionsGpu, s]
		{
			if (optionsGpu->changed())
			{
				SystemConf::getInstance()->set("display.gpu", optionsGpu->getSelected());
				s->setVariable("reboot", true);
			}
		});
	}
#endif

#ifdef _RPI_
	// Video Player - VideoOmxPlayer
	auto omx_player = std::make_shared<SwitchComponent>(mWindow);
	omx_player->setState(Settings::getInstance()->getBool("VideoOmxPlayer"));
	s->addWithLabel(_("USE OMX PLAYER (HARDWARE ACCELERATED)"), omx_player);
	s->addSaveFunc([omx_player, window]
	{
		// need to reload all views to re-create the right video components
		bool needReload = false;
		if (Settings::getInstance()->getBool("VideoOmxPlayer") != omx_player->getState())
			needReload = true;

		Settings::getInstance()->setBool("VideoOmxPlayer", omx_player->getState());

		if (needReload)
		{
			ViewController::get()->reloadAll(window);
			window->closeSplashScreen();
		}
	});
#endif
}

void GuiMenu::addDeveloperToolSettings(GuiSettings* s)
{
	Window* window = mWindow;

	s->addGroup(_("TOOLS"));

#ifndef WIN32
	// GAME AT STARTUP
	if (!SystemConf::getInstance()->get("global.bootgame.path").empty())
	{
		std::string gamelabel = SystemConf::getInstance()->get("global.bootgame.path");
		gamelabel = Utils::FileSystem::getStem(gamelabel) + " [" + Utils::FileSystem::getStem(Utils::FileSystem::getParent(gamelabel)) + "]";

		s->addWithDescription(_("STOP LAUNCHING THIS GAME AT STARTUP"), gamelabel, nullptr, [s]
		{
			SystemConf::getInstance()->set("global.bootgame.path", "");
			SystemConf::getInstance()->set("global.bootgame.cmd", "");

			s->close();
		});
	}
#endif

	// WEB ACCESS
	auto hostName = Utils::String::toLower(ApiSystem::getInstance()->getHostsName());

	auto webAccess = std::make_shared<SwitchComponent>(mWindow);
	webAccess->setState(Settings::getInstance()->getBool("PublicWebAccess"));
	s->addWithDescription(_("ENABLE PUBLIC WEB API ACCESS"), Utils::String::format(_("Allow public web access API using %s").c_str(), std::string("http://" + hostName + ":1234").c_str()), webAccess);
	s->addSaveFunc([webAccess, window, s]
	{
	  if (Settings::getInstance()->setBool("PublicWebAccess", webAccess->getState()))
	  {
		  s->setVariable("reboot", true);
		  s->setVariable("exitreboot", true);
	  }
	});

	// log level
	auto logLevel = std::make_shared< OptionListComponent<std::string> >(mWindow, _("LOG LEVEL"), false);
	std::vector<std::string> modes;
	modes.push_back("default");
	modes.push_back("disabled");
	modes.push_back("warning");
	modes.push_back("error");
	modes.push_back("information");
	modes.push_back("debug");

	auto level = Settings::getInstance()->getString("LogLevel");
	if (level.empty())
		level = "default";

	for (auto it = modes.cbegin(); it != modes.cend(); it++)
		logLevel->add(_(it->c_str()), *it, level == *it, false);

	// Preserve an unrecognized configured value until the user chooses another one.
	if (!logLevel->hasSelection())
		logLevel->add(level, level, true, false);

	s->addWithLabel(_("LOG LEVEL"), logLevel);
	s->addSaveFunc([this, logLevel]
	{
		if (Settings::getInstance()->setString("LogLevel", logLevel->getSelected() == "default" ? "" : logLevel->getSelected()))
		{
			Log::init();
		}
	});

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::SUPPORTFILE))
	{
		// support
		s->addEntry(_("CREATE A SUPPORT FILE"), true, [window]
		{
#if WIN32
			std::string question = _("Create a support file? It includes logs, configuration files and system information (passwords are masked).");
#else
			std::string question = _("Create a support file? This includes all data in your system folder.");
#endif
			window->pushGui(new GuiMsgBox(window, question, _("YES"),
			[window]
			{
				window->pushGui(new GuiLoading<bool>(window, _("PLEASE WAIT"),
					[](auto gui) { return ApiSystem::getInstance()->generateSupportFile(); },
					[window](bool created)
					{
						window->pushGui(new GuiMsgBox(window, created ? _("SUPPORT FILE CREATED IN SAVES FOLDER") : _("SUPPORT FILE CREATION FAILED"), _("OK")));
					}));
			},
			_("NO"), nullptr));
		});
	}

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::DISKFORMAT))
		s->addEntry(_("FORMAT A DISK"), true, [this] { openFormatDriveSettings(); });

	s->addEntry(_("CLEAR CACHES"), true, [this, s]
		{
			auto rootPath = Utils::FileSystem::getGenericPath(Paths::getUserEmulationStationPath());

			Utils::FileSystem::deleteDirectoryFiles(rootPath + "/tmp/");
			Utils::FileSystem::deleteDirectoryFiles(Utils::FileSystem::getTempPath());
			Utils::FileSystem::deleteDirectoryFiles(Utils::FileSystem::getPdfTempPath());

			ViewController::reloadAllGames(mWindow, false);
		});
}

void GuiMenu::addDeveloperDataSettings(GuiSettings* s)
{
	s->addGroup(_("DATA MANAGEMENT"));

	// ExcludeMultiDiskContent
	auto excludeMultiDiskContent = std::make_shared<SwitchComponent>(mWindow);
	excludeMultiDiskContent->setState(Settings::getInstance()->getBool("RemoveMultiDiskContent"));
	s->addWithLabel(_("IGNORE MULTI-FILE DISK CONTENT (CUE/GDI/CCD/M3U)"), excludeMultiDiskContent);
	s->addSaveFunc([excludeMultiDiskContent] { Settings::getInstance()->setBool("RemoveMultiDiskContent", excludeMultiDiskContent->getState()); });

	// enable filters (ForceDisableFilters)
	auto enable_filter = std::make_shared<SwitchComponent>(mWindow);
	enable_filter->setState(!Settings::getInstance()->getBool("ForceDisableFilters"));
	s->addWithDescription(_("ENABLE GAME FILTERING"), _("Whether to show or hide game filtering related settings in the view options."), enable_filter);
	s->addSaveFunc([this, enable_filter]
	{
		Settings::getInstance()->setBool("ForceDisableFilters", !enable_filter->getState());
	});

	// gamelist saving
	auto save_gamelists = std::make_shared<SwitchComponent>(mWindow);
	save_gamelists->setState(Settings::getInstance()->getBool("SaveGamelistsOnExit"));
	s->addWithLabel(_("SAVE METADATA ON EXIT"), save_gamelists);
	s->addSaveFunc([save_gamelists] { Settings::getInstance()->setBool("SaveGamelistsOnExit", save_gamelists->getState()); });

	// gamelist
	auto parse_gamelists = std::make_shared<SwitchComponent>(mWindow);
	parse_gamelists->setState(Settings::getInstance()->getBool("ParseGamelistOnly"));
	s->addWithDescription(_("PARSE GAMELISTS ONLY"), _("Debug tool: Don't check if the ROMs actually exist. Can cause problems!"), parse_gamelists);
	s->addSaveFunc([parse_gamelists] { Settings::getInstance()->setBool("ParseGamelistOnly", parse_gamelists->getState()); });

	// Local Art
	auto local_art = std::make_shared<SwitchComponent>(mWindow);
	local_art->setState(Settings::getInstance()->getBool("LocalArt"));
	s->addWithDescription(_("SEARCH FOR LOCAL ART"), _("If no image is specified in the gamelist, try to find media with the same filename to use."), local_art);
	s->addSaveFunc([local_art] { Settings::getInstance()->setBool("LocalArt", local_art->getState()); });
}

void GuiMenu::addDeveloperInterfaceSettings(GuiSettings* s)
{
	Window* window = mWindow;

	s->addGroup(_("HOME"));
#ifndef __ANDROID__ // (a home app has it always)
	auto homeView = std::make_shared<SwitchComponent>(mWindow);
	const std::string chosen = Settings::getInstance()->getString("HomeView");
	homeView->setState(chosen.empty() ? ViewController::homeEnabled() : chosen == "on");
	s->addWithDescription(_("HOME VIEW"), _("A first screen with tiles, the apps, the screenshots and the statistics."), homeView);
	s->addSaveFunc([s, homeView, before = homeView->getState()]
	{
		if (homeView->getState() == before)
			return;

		Settings::getInstance()->setString("HomeView", homeView->getState() ? "on" : "off");
		s->setVariable("reboot", true);
	});
#endif
	if (ViewController::homeEnabled())
		s->addEntry(_("RESET TILES"), false, [window]
		{
			window->pushGui(new GuiMsgBox(window, _("The tiles will go back to the initial ones. Are you sure?"), _("YES"), [] { HomeView::resetTiles(); }, _("NO"), nullptr));
		});

	s->addGroup(_("USER INTERFACE"));

	// carousel transition option
	auto move_carousel = std::make_shared<SwitchComponent>(mWindow);
	move_carousel->setState(Settings::getInstance()->getBool("MoveCarousel"));
	s->addWithLabel(_("CAROUSEL TRANSITIONS"), move_carousel);
	s->addSaveFunc([move_carousel] { Settings::getInstance()->setBool("MoveCarousel", move_carousel->getState()); });

	s->addSwitch(_("RIGHT TO LEFT TEXT"), _("With any language, not only with those that are written that way."), "ForceRTL", true, [s] { s->setVariable("reloadAll", true); });

#if defined(_WIN32) || defined(X86) || defined(X86_64)
	// Hide EmulationStation Window when running a game ( windows only )
	auto hideWindowScreen = std::make_shared<SwitchComponent>(mWindow);
	hideWindowScreen->setState(Settings::getInstance()->getBool("HideWindow"));
	s->addWithLabel(_("HIDE EMULATIONSTATION WHEN RUNNING A GAME"), hideWindowScreen);
	s->addSaveFunc([hideWindowScreen] { Settings::getInstance()->setBool("HideWindow", hideWindowScreen->getState()); });
#endif

#ifndef WIN32
	// Home mode: ES stays alive behind the running game (needs retrobox-resume to come back to it);
	// only in Retrobox's own sessions, where a window can be brought to the front
	if (Utils::Platform::isRetroboxSession())
	{
		auto homeMode = std::make_shared<SwitchComponent>(mWindow);
		homeMode->setState(Settings::getInstance()->getBool("HomeMode"));
		s->addWithLabel(_("KEEP EMULATIONSTATION OPEN BEHIND THE GAME"), homeMode);
		s->addSaveFunc([homeMode] { Settings::getInstance()->setBool("HomeMode", homeMode->getState()); });
	}
#endif

#if defined(WIN32) && !defined(_DEBUG)
	// full exit
	auto fullExitMenu = std::make_shared<SwitchComponent>(mWindow);
	fullExitMenu->setState(!Settings::getInstance()->getBool("ShowOnlyExit"));
	s->addWithLabel(_("COMPLETE QUIT MENU"), fullExitMenu);
	s->addSaveFunc([fullExitMenu] { Settings::getInstance()->setBool("ShowOnlyExit", !fullExitMenu->getState()); });
#endif

#if defined(BATOCERA)
	// PS3 controller enable
	auto enable_ps3 = std::make_shared<SwitchComponent>(mWindow);
	enable_ps3->setState(SystemConf::getInstance()->getBool("controllers.ps3.enabled"));
	s->addWithDescription(_("ENABLE PS3 CONTROLLER SUPPORT"), _("Might have negative impact on security."), enable_ps3);
	s->addSaveFunc([enable_ps3] {
		bool ps3Enabled = enable_ps3->getState();
		if (ps3Enabled != SystemConf::getInstance()->getBool("controllers.ps3.enabled"))
		{
			SystemConf::getInstance()->setBool("controllers.ps3.enabled", ps3Enabled);
			SystemConf::getInstance()->saveSystemConf();
			if(SystemConf::getInstance()->getBool("controllers.bluetooth.enabled"))
				ApiSystem::getInstance()->enableBluetooth();
		}
	});
#endif

#if defined(WIN32)

	auto hidJoysticks = std::make_shared<SwitchComponent>(mWindow);
	hidJoysticks->setState(Settings::getInstance()->getBool("HidJoysticks"));
	s->addWithLabel(_("ENABLE HID JOYSTICK DRIVERS"), hidJoysticks);
	s->addSaveFunc([this, hidJoysticks] { Settings::getInstance()->setBool("HidJoysticks", hidJoysticks->getState()); });
#endif
}

void GuiMenu::addDeveloperOptimizationSettings(GuiSettings* s)
{
	s->addGroup(_("OPTIMIZATIONS"));

	// preload Medias
	auto preloadMedias = std::make_shared<SwitchComponent>(mWindow);
	preloadMedias->setState(Settings::getInstance()->getBool("PreloadMedias"));
	s->addWithDescription(_("PRELOAD METADATA MEDIA ON BOOT"), _("Reduces lag when scrolling through a fully scraped gamelist, increases boot time"), preloadMedias);
	s->addSaveFunc([preloadMedias] { Settings::getInstance()->setBool("PreloadMedias", preloadMedias->getState()); });

	// directory depth to index
	int curDepth = Settings::IndexDirectoryDepth();
	auto dirDepth = std::make_shared<OptionListComponent<int>>(mWindow, _("DIRECTORY DEPTH TO INDEX"), false);
	dirDepth->add(_("UNLIMITED"), 0, curDepth <= 0);
	for (int i = 1; i <= 10; i++)
		dirDepth->add(std::to_string(i), i, curDepth == i);
	if (curDepth > 10)
		dirDepth->add(std::to_string(curDepth), curDepth, true);
	s->addWithDescription(_("DIRECTORY DEPTH TO INDEX"), _("Maximum depth scanned inside each ROM folder, to ignore subfolders with many files."), dirDepth);
	s->addSaveFunc([s, dirDepth]
	{
		if (Settings::setIndexDirectoryDepth(dirDepth->getSelected()))
			s->setVariable("reloadGames", true);
	});

	// async images
	auto asyncImages = std::make_shared<SwitchComponent>(mWindow);
	asyncImages->setState(Settings::getInstance()->getBool("AsyncImages"));
	s->addWithLabel(_("ASYNC IMAGE LOADING"), asyncImages);
	s->addSaveFunc([asyncImages] { Settings::getInstance()->setBool("AsyncImages", asyncImages->getState()); });

	// optimizeVram
	auto optimizeVram = std::make_shared<SwitchComponent>(mWindow);
	optimizeVram->setState(Settings::getInstance()->getBool("OptimizeVRAM"));
	s->addWithLabel(_("OPTIMIZE IMAGES VRAM USE"), optimizeVram);
	s->addSaveFunc([optimizeVram] { Settings::getInstance()->setBool("OptimizeVRAM", optimizeVram->getState()); });

	// optimizeVideo
	auto optimizeVideo = std::make_shared<SwitchComponent>(mWindow);
	optimizeVideo->setState(Settings::getInstance()->getBool("OptimizeVideo"));
	s->addWithLabel(_("OPTIMIZE VIDEO VRAM USAGE"), optimizeVideo);
	s->addSaveFunc([optimizeVideo] { Settings::getInstance()->setBool("OptimizeVideo", optimizeVideo->getState()); });

	s->addSwitch(_("USE FILESYSTEM CACHE"), "UseFileCache", true, [s] { Utils::FileSystem::FileSystemCache::reset(); });
}

void GuiMenu::askForReboot(Window* window)
{
	window->displayNotificationMessage(_U("\uF011  ") + _("REBOOT REQUIRED TO APPLY THE NEW CONFIGURATION"));
}

void GuiMenu::openDeveloperSettings()
{
	Window *window = mWindow;

	auto s = new GuiSettings(mWindow, _("FRONTEND DEVELOPER OPTIONS").c_str());

	addDeveloperVideoSettings(s);
	addDeveloperToolSettings(s);
	addDeveloperDataSettings(s);
	addDeveloperInterfaceSettings(s);
	addDeveloperOptimizationSettings(s);

	s->onFinalize([s, window]
	{
		if (s->getVariable("reboot"))
			askForReboot(window);

		if (s->getVariable("reloadGames"))
			ViewController::reloadAllGames(window, false);
		else if (s->getVariable("reloadAll"))
		{
			ViewController::get()->reloadAll(window);
			window->closeSplashScreen();
		}
	});

	mWindow->pushGui(s);
}
#if !WIN32

// Keyboard helper function that parses output "code Description" into a pair { "code", "Description" }
static std::vector<std::pair<std::string, std::string>> getScriptOutput(const std::string& command)
{
	std::vector<std::pair<std::string, std::string>> results;
	std::array<char, 128> buffer;
	std::string result;
	std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(command.c_str(), "r"), pclose);
	if (!pipe) return results;

	while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
		result += buffer.data();
	}

	std::stringstream ss(result);
	std::string line;
	while (std::getline(ss, line))
	{
		// Trim newline chars
		if (!line.empty() && line.back() == '\n') line.pop_back();
		if (!line.empty() && line.back() == '\r') line.pop_back();
		if (line.empty()) continue;

		// Find first space: split "code" and "Description"
		size_t splitPos = line.find(' ');
		if (splitPos != std::string::npos)
		{
			std::string code = line.substr(0, splitPos);
			std::string name = line.substr(splitPos + 1);

			// Trim potential leading whitespace from name
			size_t first = name.find_first_not_of(' ');
			if (first != std::string::npos) name = name.substr(first);

			results.push_back({ code, name });
		}
	}
	return results;
}
#endif

// The languages that there is a translation for, each one with its own name
static const std::vector<std::pair<std::string, std::string>> LANGUAGES =
{
	{ "العربية", "ar_YE" },
	{ "CATALÀ", "ca_ES" },
	{ "ČEŠTINA", "cs_CZ" },
	{ "CYMRAEG", "cy_GB" },
	{ "DEUTSCH", "de_DE" },
	{ "ΕΛΛΗΝΙΚΆ", "el_GR" },
	{ "ENGLISH (US)", "en_US" },
	{ "ENGLISH (UK)", "en_GB" },
	{ "ESPAÑOL", "es_ES" },
	{ "ESPAÑOL MEXICANO", "es_MX" },
	{ "EUSKARA", "eu_ES" },
	{ "SUOMI", "fi_FI" },
	{ "FRANÇAIS", "fr_FR" },
	{ "GALEGO", "gl_ES" },
	{ "עברית", "he_IL" },
	{ "MAGYAR", "hu_HU" },
	{ "BAHASA INDONESIA", "id_ID" },
	{ "ITALIANO", "it_IT" },
	{ "日本語", "ja_JP" },
	{ "한국어", "ko_KR" },
	{ "NORSK BOKMÅL", "nb_NO" },
	{ "NEDERLANDS", "nl_NL" },
	{ "NORSK NYNORSK", "nn_NO" },
	{ "OCCITAN", "oc_FR" },
	{ "POLSKI", "pl_PL" },
	{ "PORTUGUÊS BRASILEIRO", "pt_BR" },
	{ "PORTUGUÊS", "pt_PT" },
	{ "ROMÂNĂ", "ro_RO" },
	{ "РУССКИЙ", "ru_RU" },
	{ "SLOVENČINA", "sk_SK" },
	{ "SVENSKA", "sv_SE" },
	{ "TÜRKÇE", "tr_TR" },
	{ "УКРАЇНСЬКА", "uk_UA" },
	{ "TIẾNG VIỆT", "vi_VN" },
	{ "简体中文", "zh_CN" },
	{ "正體中文", "zh_TW" }
};

// The name of a language, or its code when it is not one of those
static std::string languageName(const std::string& code)
{
	const std::string base = code.substr(0, code.find('_')) + "_";
	for (const std::string& wanted : { code, base })
		for (const auto& language : LANGUAGES)
			if (Utils::String::startsWith(language.second, wanted))
				return EsLocale::isRTL() ? language.first : Font::processRTLText(language.first);

	return code;
}

void GuiMenu::addLanguageSettings(GuiSettings* s)
{
	Window* window = mWindow;

	// The one of the frontend: the one of the system while no other is chosen
	const std::string chosen = SystemConf::getInstance()->getStored("system.language");
	const bool automatic = chosen.empty() || chosen == "auto";

	auto language = std::make_shared<OptionListComponent<std::string>>(window, _("LANGUAGE"), false);
	language->add(_("LANGUAGE OF THE SYSTEM") + (automatic ? " (" + languageName(SystemConf::getInstance()->get("system.language")) + ")" : ""), "auto", automatic);
	for (const auto& item : LANGUAGES)
		language->add(languageName(item.second), item.second, !language->hasSelection() && Utils::String::startsWith(item.second + "_", chosen + "_"));
	if (!language->hasSelection())
		language->add(chosen, chosen, true);

	s->addWithLabel(_("LANGUAGE"), language);
	s->addSaveFunc([window, language]
	{
		if (language->changed() && SystemConf::getInstance()->set("system.language", language->getSelected()))
			ViewController::languageChanged(window);
	});

}

// The one that the session starts with: any that there is a translation for, whether the system has its locale already or not
std::shared_ptr<OptionListComponent<std::string>> GuiMenu::addSystemLanguages(Window* window, GuiSettings* s, const std::string& current)
{
	auto system = std::make_shared<OptionListComponent<std::string>>(window, _("LANGUAGE OF THE SYSTEM"), false);
	for (const auto& language : LANGUAGES)
		system->add(languageName(language.second), language.second, language.second == current);
	if (!system->hasSelection())
		system->add(languageName(current), current, true);

	s->addWithLabel(_("LANGUAGE OF THE SYSTEM"), system, false, nullptr, ":/icons/translate-2.svg");
	return system;
}

void GuiMenu::addSystemLanguageSettings(GuiSettings* s)
{
#if !WIN32
	Window* window = mWindow;
	const auto system = addSystemLanguages(window, s, ApiSystem::getInstance()->getSystemLanguage());
	s->addSaveFunc([window, system]
	{
		if (system->changed()) // (once the menu is gone)
			window->postToUiThread([window, language = system->getSelected()] { setSystemLanguage(window, language, [window] { restartSession(window); }); });
	});
#endif
}

#if !WIN32
void GuiMenu::setSystemLanguage(Window* window, const std::string& language, const std::function<void()>& done)
{
	const std::vector<std::string> generated = ApiSystem::getInstance()->getSystemLanguages();
	if (std::find(generated.cbegin(), generated.cend(), language) != generated.cend())
	{
		const auto result = ApiSystem::getInstance()->setSystemLanguage(language);
		if (result.second == 0)
			done();
		else
			window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
		return;
	}

	// Its locale has to be made, which takes a while: the same command, where it can be seen
	TaskView::Options options;
	options.title = _("LANGUAGE OF THE SYSTEM");
	options.doing = Utils::String::replace(_("ADDING %s TO THE SYSTEM..."), "%s", languageName(language));
	options.failed = Utils::String::replace(_("COULD NOT ADD %s TO THE SYSTEM"), "%s", languageName(language));
	options.command = { Settings::getInstance()->getString("RetroboxSystemSettings"), "locale", "set", language };
	options.log = TaskProcess::logPath("locale");
	options.confirmed = true;

	// (it is over what asked for it, which can be there before the main screens are; and it goes away when it is done with itself)
	auto task = std::make_shared<TaskView*>();
	options.onClose = [window, task, done](int status)
	{
		window->postToUiThread([task, done, status]
		{
			delete *task;
			if (status == TaskView::EXIT_INSTALLED)
				done();
		});
	};
	*task = new TaskView(window, options);
	window->pushGui(*task);
}

void GuiMenu::restartSession(Window* window, const std::function<void()>& failed)
{
	const auto restart = [window, failed]
	{
		window->pushGui(new GuiLoading<std::pair<std::string, int>>(window, _("PLEASE WAIT"),
			[](IGuiLoadingHandler*) { return ApiSystem::getInstance()->restartSession(); },
			[window, failed](const std::pair<std::string, int>& result)
			{
				if (result.second == 0) // (the session is ending, and this goes with it)
					return;

				if (failed)
					failed();
				window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
			}));
	};
	if (!GameSession::quitThen(restart, nullptr)) // (the game that is open is closed first, to save what it has to)
		restart();
}
#endif

// (in a menu of its own: its lists take a while to be read)
void GuiMenu::openKeyboardSettings(Window* window)
{
#if !WIN32
	auto s = new GuiSettings(window, _("KEYBOARD"));

	const std::string keyboardCmd = ApiSystem::getInstance()->getRetroboxSystemCommand() + " keyboard";

	std::string curLayout = "us";
	std::string curVariant = "none";
	for (const auto& current : getScriptOutput(keyboardCmd + " get"))
	{
		curLayout = current.first;
		if (!current.second.empty()) curVariant = current.second;
		break;
	}

	auto keyboard_layout = std::make_shared<OptionListComponent<std::string>>(window, _("KEYBOARD LAYOUT"), false);
	auto keyboard_variant = std::make_shared<OptionListComponent<std::string>>(window, _("KEYBOARD VARIANT"), false);

	// Populate Layouts
	auto layouts = getScriptOutput(keyboardCmd + " list-layouts");
	bool layoutFound = false;

	for (const auto& l : layouts)
	{
		bool isSelected = (l.first == curLayout);
		if (isSelected) layoutFound = true;
		keyboard_layout->add(l.second, l.first, isSelected);
	}
	if (!layoutFound) {
		keyboard_layout->add(curLayout, curLayout, true);
	}

	// Populate Variants
	auto populateVariants = [keyboard_variant, curVariant, keyboardCmd](std::string layoutCode) {
		keyboard_variant->clear();
		bool noneSelected = (curVariant == "none" || curVariant.empty());
		keyboard_variant->add(_("NONE"), "none", noneSelected);

		auto variants = getScriptOutput(keyboardCmd + " list-variants \"" + layoutCode + "\"");
		bool variantFound = false;
		for (const auto& v : variants)
		{
			bool isSelected = (v.first == curVariant);
			if (isSelected) variantFound = true;
			keyboard_variant->add(v.second, v.first, isSelected);
		}

		if (!variantFound && !noneSelected) {
			keyboard_variant->selectFirstItem();
		}
		keyboard_variant->invalidate();
	};

	populateVariants(curLayout);

	// Callback for layout change
	keyboard_layout->setSelectedChangedCallback([populateVariants, keyboard_variant, keyboardCmd](std::string newLayout) {
		keyboard_variant->clear();
		keyboard_variant->add(_("NONE"), "none", true);

		auto variants = getScriptOutput(keyboardCmd + " list-variants \"" + newLayout + "\"");
		for (const auto& v : variants)
		{
			keyboard_variant->add(v.second, v.first, false);
		}
		keyboard_variant->selectFirstItem();
		keyboard_variant->invalidate();
	});

	s->addWithDescription(_("KEYBOARD LAYOUT"), _("Select the physical keyboard layout. A reboot may be required for changes to take full effect."), keyboard_layout);
	s->addWithLabel(_("KEYBOARD VARIANT"), keyboard_variant);

	s->addSaveFunc([keyboard_layout, keyboard_variant, s, window] {
		if (keyboard_layout->changed() || keyboard_variant->changed())
		{
			std::string selLayout = keyboard_layout->getSelected();
			std::string selVariant = keyboard_variant->getSelected();

			// the system's keyboard, which the session reads when it starts again
			auto result = ApiSystem::getInstance()->setSystemKeyboard(selLayout, selVariant);
			if (result.second == 0)
				s->setVariable("reboot", true);
			else
				window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
		}
	});
	s->onFinalize([s, window]
	{
		if (s->getVariable("reboot"))
			askForReboot(window);
	});

	window->pushGui(s);
#endif
}

std::shared_ptr<OptionListComponent<std::string>> GuiMenu::addTimezones(Window* window, GuiSettings* s, const std::string& icon, bool setCursorHere)
{
	const std::vector<std::string> zones = ApiSystem::getInstance()->getTimezones();
	if (zones.empty())
		return nullptr;

	const std::string current = ApiSystem::getInstance()->getCurrentTimezone();
	auto zone = std::make_shared<OptionListComponent<std::string>>(window, _("SELECT YOUR TIME ZONE"), false);
	for (const std::string& name : zones)
		zone->add(_(Utils::String::toUpper(name).c_str()), name, name == current);
	if (!zone->hasSelection())
		zone->add(current, current, true);

	s->addWithLabel(_("TIME ZONE"), zone, setCursorHere, nullptr, icon);
	return zone;
}

// The clock and the time zone of the system, which change at once
void GuiMenu::openDateSettings(Window* window, bool withTimezone, int cursor)
{
	auto s = new GuiSettings(window, _("DATE AND TIME"));

#if !WIN32
	// With what it is now, and with the reason if it could not be changed
	auto reopen = [window, s, withTimezone](int row, const std::pair<std::string, int>& result)
	{
		// (when what changed it is done with it, and in its place already)
		window->postToUiThread([window, s, withTimezone, row, result]
		{
			s->close();
			openDateSettings(window, withTimezone, row);
			window->peekGui()->update(1000);
			if (result.second != 0)
				window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
		});
	};

	// (an older system settings program says nothing)
	const std::string mode = ApiSystem::getInstance()->getSystemClockMode();
	const bool automatic = mode == "auto";
	if (automatic || mode == "manual")
	{
		auto sync = std::make_shared<SwitchComponent>(window);
		sync->setState(automatic);
		s->addWithDescription(_("SET AUTOMATICALLY"), _("From the internet, whenever there is a connection."), sync);
		sync->setOnChangedCallback([reopen, automatic] { reopen(0, ApiSystem::getInstance()->setSystemClockAutomatic(!automatic)); });
	}

	if (mode == "manual" || mode == "fixed")
	{
		const time_t now = time(nullptr);
		const tm local = *localtime(&now);
		const int today = (local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday;
		const int row = s->getMenu().size();

		auto theme = ThemeData::getMenuTheme();
		auto value = [window, theme](const std::string& text) { return std::make_shared<TextComponent>(window, text, theme->Text.font, theme->Text.color); };

		s->addWithLabel(_("DATE"), value(Utils::String::toUpper(EsLocale::formatTime("%d %B %Y", local))), cursor == row, [window, reopen, today, row]
		{
			window->pushGui(new GuiCalendar(window, today, [reopen, row](int day)
			{
				reopen(row, ApiSystem::getInstance()->setSystemClock(Utils::String::format("%04d-%02d-%02d", day / 10000, day / 100 % 100, day % 100), ""));
			}));
		});
		s->addWithLabel(_("TIME"), value(Utils::Time::timeToString(now, Settings::ClockMode12() ? "%I:%M %p" : "%H:%M")), cursor == row + 1, [window, reopen, row]
		{
			window->pushGui(new GuiClock(window, [reopen, row](const std::string& chosen)
			{
				reopen(row + 1, ApiSystem::getInstance()->setSystemClock("", chosen));
			}));
		});
	}
#endif

	if (withTimezone)
	{
		const int row = s->getMenu().size();
		if (const auto zone = addTimezones(window, s, "", cursor == row))
			zone->setSelectedChangedCallback([reopen, row](const std::string& name) { reopen(row, ApiSystem::getInstance()->setSystemTimezone(name)); });
	}

	window->pushGui(s);
}

void GuiMenu::addGeneralSettings(GuiSettings* s)
{
	Window* window = mWindow;

	// power saver
	auto power_saver = std::make_shared< OptionListComponent<std::string> >(mWindow, _("POWER SAVING MODE"), false);
	power_saver->addRange({ { _("DISABLED"), "disabled" }, { _("DEFAULT"), "default" }, { _("ENHANCED"), "enhanced" }, { _("INSTANT"), "instant" }, }, Settings::PowerSaverMode());
	s->addWithDescription(_("POWER SAVING MODE"), _("Reduces power consumption when idle (useful for handhelds)."), power_saver);
	s->addSaveFunc([this, power_saver]
	{
		if (Settings::PowerSaverMode() != "instant" && power_saver->getSelected() == "instant")
			Settings::getInstance()->setBool("EnableSounds", false);

		Settings::setPowerSaverMode(power_saver->getSelected());
		PowerSaver::init();
	});

#if defined(_ENABLE_TTS_) || defined(WIN32)
	if (TextToSpeech::getInstance()->isAvailable())
	{
			// tts
		auto tts = std::make_shared<SwitchComponent>(mWindow);
		tts->setState(Settings::getInstance()->getBool("TTS"));
		s->addWithLabel(_("SCREEN READER (TEXT TO SPEECH)"), tts);
		s->addSaveFunc([tts] {
			 if(TextToSpeech::getInstance()->isEnabled() != tts->getState()) {
			   TextToSpeech::getInstance()->enable(tts->getState());
			   Settings::getInstance()->setBool("TTS", tts->getState());
			 }});
	}
#endif

	// UI RESTRICTIONS
	auto UImodeSelection = std::make_shared< OptionListComponent<std::string> >(mWindow, _("USER INTERFACE MODE"), false);
	std::vector<std::string> UImodes = UIModeController::getInstance()->getUIModes();
	for (auto it = UImodes.cbegin(); it != UImodes.cend(); it++)
		UImodeSelection->add(_(it->c_str()), *it, Settings::getInstance()->getString("UIMode") == *it);

	s->addWithDescription(_("USER INTERFACE MODE"), _("Lock down certain config menus for use with guest users/kids."), UImodeSelection);
	s->addSaveFunc([UImodeSelection, window]
	{
		if (UImodeSelection->changed())
		{
			std::string selectedMode = UImodeSelection->getSelected();
			if (selectedMode == "Basic" || selectedMode == "Full")
				Settings::getInstance()->setString("UIMode", selectedMode);
			else
			{
				std::string msg = _("You are changing the user interface to a restricted mode:\nThis will hide most menu options to prevent changes to the system.\nTo unlock and return to the full user interface, enter this code:") + "\n";
				msg += "\"" + UIModeController::getInstance()->getFormattedPassKeyStr() + "\"\n\n";
				msg += _("Do you want to proceed?");
				window->pushGui(new GuiMsgBox(window, msg,
					_("YES"), [selectedMode] {
					LOG(LogDebug) << "Setting user interface mode to " << selectedMode;
					Settings::getInstance()->setString("UIMode", selectedMode);
					Settings::getInstance()->saveFile();
				}, _("NO"), nullptr));
			}
		}
	});
}

void GuiMenu::addKodiSettings(GuiSettings* s)
{
	// KODI: the app Kodi.kodi of the apps is made (or deleted) when Retrobox starts
#ifdef _ENABLE_KODI_
	auto kodi = std::make_shared<SwitchComponent>(mWindow);
	kodi->setState(SystemConf::getInstance()->getBool("kodi.enabled", true));
	s->addWithLabel(_("KODI INTEGRATION"), kodi);
	s->addSaveFunc([kodi] { SystemConf::getInstance()->setBool("kodi.enabled", kodi->getState()); });
#endif
}

void GuiMenu::addBrightnessSettings(GuiSettings* s)
{
#ifdef BATOCERA
	s->addGroup(_("HARDWARE"));
#endif

	// brightness
	std::vector<BrightnessDevice> brightnesses;
	if (ApiSystem::getInstance()->getBrightness(brightnesses))
	{
	  int n = 0;
	  for (auto brightness : brightnesses) {
	    n++;
	    auto brightnessComponent = std::make_shared<SliderComponent>(mWindow, 1.f, 100.f, 1.f, "%");
	    brightnessComponent->setValue(brightness.value);
	    brightnessComponent->setOnValueChanged([n, brightness](const float &newVal)
	    {
	      BrightnessDevice brightness_new = brightness;
	      brightness_new.value = (int)Math::round(newVal);

	      ApiSystem::getInstance()->setBrightness(brightness_new);
#if !WIN32
	      std::string nstr = "";
	      if(n > 1) {
		nstr = std::to_string(n);
	      }
	      SystemConf::getInstance()->set("display.brightness"+nstr, std::to_string((int)Math::round(newVal)));
#endif
	    });

	    std::string lnstr = "";
	    if(n > 1) {
	      lnstr = " " + std::to_string(n);
	    }
	    s->addWithLabel(_("BRIGHTNESS") + lnstr, brightnessComponent, false, nullptr, ":/icons/sun-fill.svg");
	  }
	}

#ifdef BATOCERA
	auto chargeModes = ApiSystem::getInstance()->getBatteryChargeModes();
	if (!chargeModes.empty())
	{
		std::string selectedCharge = SystemConf::getInstance()->get("system.battery.chargemode");
		if (selectedCharge.empty())
			selectedCharge = "auto";

		auto optionsCharge = std::make_shared<OptionListComponent<std::string> >(mWindow, _("BATTERY CHARGING"), false);
		optionsCharge->add(_("AUTO"), "auto", selectedCharge == "auto");
		for (auto mode : chargeModes)
		{
			if (mode == "fast")
				optionsCharge->add(_("FAST"), mode, selectedCharge == mode);
			else if (mode == "standard")
				optionsCharge->add(_("STANDARD"), mode, selectedCharge == mode);
			else if (mode == "longlife")
				optionsCharge->add(_("LONG LIFE"), mode, selectedCharge == mode);
		}
		if (!optionsCharge->hasSelection())
			optionsCharge->selectFirstItem();

		s->addWithDescription(_("BATTERY CHARGING"), _("Long life charges to about 80% to slow battery wear."), optionsCharge);
		s->addSaveFunc([optionsCharge]
		{
			if (optionsCharge->changed())
			{
				std::string mode = optionsCharge->getSelected();
				SystemConf::getInstance()->set("system.battery.chargemode", mode == "auto" ? "" : mode);
				ApiSystem::getInstance()->setBatteryChargeMode(mode);
			}
		});
	}
#endif
}

void GuiMenu::addDisplaySettings(GuiSettings* s)
{
	Window* window = mWindow;

	// retrobox: console mode's main screen and its resolution, as batocera's VIDEO OUTPUT and
	// VIDEO MODE. The system settings program puts them on the running session when the menu is
	// left ("display set"), on trial: see GuiDisplayTrial
#if !WIN32
	if (ApiSystem::getInstance()->hasConsoleDisplaySettings())
	{
		const std::string displayCmd = ApiSystem::getInstance()->getRetroboxSystemCommand() + " display";

		// the saved choice ("<output> <mode>", auto for either)
		std::string curOutput = "auto";
		std::string curMode = "auto";
		for (const auto& current : getScriptOutput(displayCmd + " get"))
		{
			curOutput = current.first;
			if (!current.second.empty()) curMode = current.second;
			break;
		}

		auto display_output = std::make_shared<OptionListComponent<std::string>>(window, _("VIDEO OUTPUT"), false);
		auto display_mode = std::make_shared<OptionListComponent<std::string>>(window, _("VIDEO MODE"), false);

		display_output->add(_("AUTO"), "auto", curOutput == "auto");
		bool outputFound = (curOutput == "auto");
		for (const auto& o : getScriptOutput(displayCmd + " outputs"))
		{
			if (o.first == "Error:") continue; // the program's reason, not an output

			bool isSelected = (o.first == curOutput);
			if (isSelected) outputFound = true;
			display_output->add(o.second.empty() ? o.first : o.second, o.first, isSelected);
		}
		if (!outputFound)
			display_output->add(curOutput, curOutput, true); // saved for a screen that is not connected now

		// the modes of the selected output (AUTO: the one in use), the saved one selected
		auto populateModes = [display_mode, displayCmd](const std::string& output, const std::string& selected)
		{
			display_mode->clear();
			display_mode->add(_("AUTO"), "auto", selected == "auto");

			bool modeFound = (selected == "auto");
			for (const auto& m : getScriptOutput(displayCmd + " modes \"" + output + "\""))
			{
				if (m.first == "Error:") continue;

				bool isSelected = (m.first == selected);
				if (isSelected) modeFound = true;
				display_mode->add(m.second.empty() ? m.first : m.second, m.first, isSelected);
			}
			if (!modeFound)
				display_mode->add(selected, selected, true);

			display_mode->invalidate();
		};
		populateModes(curOutput, curMode);

		// another output has other modes: the new one starts on AUTO
		display_output->setSelectedChangedCallback([populateModes](std::string newOutput) {
			populateModes(newOutput, "auto");
		});

		s->addWithDescription(_("VIDEO OUTPUT"), _("Sets the main screen. The other screens are turned off."), display_output, nullptr, ":/icons/tv-2-fill.svg", false, true);
		s->addWithDescription(_("VIDEO MODE"), _("Sets the display's resolution."), display_mode, nullptr, ":/icons/aspect-ratio-fill.svg", false, true);
		s->addSaveFunc([display_output, display_mode, curOutput, curMode, window]
		{
			std::string newOutput = display_output->getSelected();
			std::string newMode = display_mode->getSelected();
			if (newOutput.empty()) newOutput = "auto";
			if (newMode.empty()) newMode = "auto";
			if (newOutput == curOutput && newMode == curMode)
				return;

			auto result = ApiSystem::getInstance()->setSystemDisplay(newOutput, newMode);
			if (result.second != 0)
				window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
			else // (once the menu is gone: the window may be another size by then, see main.cpp)
				window->postToUiThread([window] { GuiDisplayTrial::openIfNeeded(window); });
		});
	}
#endif

#ifdef BATOCERA
	// video device
	std::vector<std::string> availableVideo = ApiSystem::getInstance()->getAvailableVideoOutputDevices();
	if (availableVideo.size())
	{
		auto optionsVideo = std::make_shared<OptionListComponent<std::string> >(mWindow, _("VIDEO OUTPUT"), false);
		std::string currentDevice = SystemConf::getInstance()->get("global.videooutput");
		if (currentDevice.empty()) currentDevice = "auto";

		bool vfound = false;
		for (auto it = availableVideo.begin(); it != availableVideo.end(); it++)
		{
			optionsVideo->add((*it), (*it), currentDevice == (*it));
			if (currentDevice == (*it))
				vfound = true;
		}

		if (!vfound)
			optionsVideo->add(currentDevice, currentDevice, true);

		s->addWithLabel(_("VIDEO OUTPUT"), optionsVideo);
		s->addSaveFunc([this, optionsVideo, currentDevice, s]
		{
			if (optionsVideo->changed())
			{
				SystemConf::getInstance()->set("global.videooutput", optionsVideo->getSelected());
				SystemConf::getInstance()->saveSystemConf();
				s->setVariable("exitreboot", true);
			}
		});
	}
	// es resolution
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::RESOLUTION))
	{
	    auto videoModeOptionList = createVideoResolutionModeOptionList(mWindow, "es", "resolution");
	    s->addWithDescription(_("VIDEO MODE"), _("Sets the display's resolution for EmulationStation."), videoModeOptionList);
	    s->addSaveFunc([this, videoModeOptionList] { SystemConf::getInstance()->set("es.resolution", videoModeOptionList->getSelected()); });
	}
#endif
}

void GuiMenu::addBootAndBiosSettings(GuiSettings* s)
{
#ifdef BATOCERA
	// video rotation
	auto optionsRotation = std::make_shared<OptionListComponent<std::string> >(mWindow, _("SCREEN ROTATION"), false);

	std::string selectedRotation = SystemConf::getInstance()->get("display.rotate");
	if (selectedRotation.empty())
		selectedRotation = "auto";

	optionsRotation->add(_("AUTO"),              "auto", selectedRotation == "auto");
	optionsRotation->add(_("0 DEGREES"),        "0", selectedRotation == "0");
	optionsRotation->add(_("90 DEGREES"),       "1", selectedRotation == "1");
	optionsRotation->add(_("180 DEGREES"),    "2", selectedRotation == "2");
	optionsRotation->add(_("270 DEGREES"),        "3", selectedRotation == "3");

	s->addWithLabel(_("SCREEN ROTATION"), optionsRotation);

	s->addSaveFunc([this, optionsRotation, selectedRotation, s]
	{
	  if (optionsRotation->changed())
{
	    SystemConf::getInstance()->set("display.rotate", optionsRotation->getSelected());
	    SystemConf::getInstance()->saveSystemConf();
		s->setVariable("exitreboot", true);
	  }
	});

	if (ApiSystem::getInstance()->isHdrSupported())
		s->addSwitch(_("HDR"), _("Allows HDR content such as Moonlight HDR streams to the display."), "display.hdr", false, [s] { s->setVariable("exitreboot", true); });

	if (ApiSystem::getInstance()->isVrrSupported())
	{
		auto vrr = std::make_shared<SwitchComponent>(mWindow);
		vrr->setState(SystemConf::getInstance()->getBool("display.vrr", true));
		s->addWithDescription(_("VARIABLE REFRESH RATE"), _("Lets the display follow the frame rate. Turn off if the screen flickers."), vrr);
		s->addSaveFunc([vrr, s]
		{
			if (vrr->getState() != SystemConf::getInstance()->getBool("display.vrr", true))
			{
				SystemConf::getInstance()->set("display.vrr", vrr->getState() ? "1" : "0");
				s->setVariable("exitreboot", true);
			}
		});
	}

	// splash
	auto optionsSplash = std::make_shared<OptionListComponent<std::string> >(mWindow, _("BOOT SPLASH"), false);

	std::string enabledSplash = SystemConf::getInstance()->get("splash.screen.enabled");
	std::string soundSplash   = SystemConf::getInstance()->get("splash.screen.sound");

	std::string selectedSplash = "auto";
	if(enabledSplash == "1") {
	  selectedSplash = "splash";
	  if(soundSplash   == "0") selectedSplash = "silentsplash";
	} else {
	  if(enabledSplash == "0") selectedSplash = "nosplash";
	}

	optionsSplash->add(_("AUTO"), "auto", selectedSplash == "auto");
	optionsSplash->add(_("DEFAULT VIDEO/USER SET SPLASH"), "splash",       selectedSplash == "splash");
	optionsSplash->add(_("SILENT VIDEO/USER SET SPLASH"),  "silentsplash", selectedSplash == "silentsplash");
	optionsSplash->add(_("BATOCERA SPLASH IMAGE"),         "nosplash",     selectedSplash == "nosplash");

	s->addWithLabel(_("SPLASH SETTING"), optionsSplash);

	s->addSaveFunc([this, optionsSplash, selectedSplash]
	{
	  if (optionsSplash->changed()) {
	    if(optionsSplash->getSelected() == "auto") {
	      SystemConf::getInstance()->set("splash.screen.enabled", "");
	    } else {
	      if(optionsSplash->getSelected() == "nosplash") {
		SystemConf::getInstance()->set("splash.screen.enabled", "0");
	      } else {
		SystemConf::getInstance()->set("splash.screen.enabled", "1");
		if(optionsSplash->getSelected() == "silentsplash") {
		  SystemConf::getInstance()->set("splash.screen.sound", "0");
		} else {
		  SystemConf::getInstance()->set("splash.screen.sound", "1");
		}
	      }
	    }
	    SystemConf::getInstance()->saveSystemConf();
	  }
	});
#endif
}

void GuiMenu::addDeviceSettings(GuiSettings* s)
{
	Window* window = mWindow;

#if ODROIDGOA || GAMEFORCE || RK3326
	// multimedia keys
	auto multimediakeys_enabled = std::make_shared<OptionListComponent<std::string>>(mWindow, _("MULTIMEDIA KEYS"));
	multimediakeys_enabled->add(_("AUTO"), "auto", SystemConf::getInstance()->get("system.multimediakeys.enabled") != "0" && SystemConf::getInstance()->get("system.multimediakeys.enabled") != "1");
	multimediakeys_enabled->add(_("ON"), "1", SystemConf::getInstance()->get("system.multimediakeys.enabled") == "1");
	multimediakeys_enabled->add(_("OFF"), "0", SystemConf::getInstance()->get("system.multimediakeys.enabled") == "0");
	s->addWithLabel(_("MULTIMEDIA KEYS"), multimediakeys_enabled);
	s->addSaveFunc([this, multimediakeys_enabled, s]
	{
		if (multimediakeys_enabled->changed())
		{
			SystemConf::getInstance()->set("system.multimediakeys.enabled", multimediakeys_enabled->getSelected());
			s->setVariable("reboot", true);
		}
	});
#endif

#if GAMEFORCE
	auto buttonColor_GameForce = std::make_shared< OptionListComponent<std::string> >(mWindow, _("BUTTON LED COLOR"));
	buttonColor_GameForce->add(_("off"), "off", SystemConf::getInstance()->get("color_rgb") == "off" || SystemConf::getInstance()->get("color_rgb") == "");
	buttonColor_GameForce->add(_("red"), "red", SystemConf::getInstance()->get("color_rgb") == "red");
	buttonColor_GameForce->add(_("green"), "green", SystemConf::getInstance()->get("color_rgb") == "green");
	buttonColor_GameForce->add(_("blue"), "blue", SystemConf::getInstance()->get("color_rgb") == "blue");
	buttonColor_GameForce->add(_("white"), "white", SystemConf::getInstance()->get("color_rgb") == "white");
	buttonColor_GameForce->add(_("purple"), "purple", SystemConf::getInstance()->get("color_rgb") == "purple");
	buttonColor_GameForce->add(_("yellow"), "yellow", SystemConf::getInstance()->get("color_rgb") == "yellow");
	buttonColor_GameForce->add(_("cyan"), "cyan", SystemConf::getInstance()->get("color_rgb") == "cyan");
	s->addWithLabel(_("BUTTON LED COLOR"), buttonColor_GameForce);
	s->addSaveFunc([buttonColor_GameForce]
	{
		if (buttonColor_GameForce->changed()) {
			ApiSystem::getInstance()->setButtonColorGameForce(buttonColor_GameForce->getSelected());
			SystemConf::getInstance()->set("color_rgb", buttonColor_GameForce->getSelected());
		}
	});

	auto powerled_GameForce = std::make_shared< OptionListComponent<std::string> >(mWindow, _("POWER LED COLOR"));
	powerled_GameForce->add(_("heartbeat"), "heartbeat", SystemConf::getInstance()->get("option_powerled") == "heartbeat" || SystemConf::getInstance()->get("option_powerled") == "");
	powerled_GameForce->add(_("off"), "off", SystemConf::getInstance()->get("option_powerled") == "off");
	powerled_GameForce->add(_("on"), "on", SystemConf::getInstance()->get("option_powerled") == "on");
	s->addWithLabel(_("POWER LED COLOR"), powerled_GameForce);
	s->addSaveFunc([powerled_GameForce]
	{
		if (powerled_GameForce->changed()) {
			ApiSystem::getInstance()->setPowerLedGameForce(powerled_GameForce->getSelected());
			SystemConf::getInstance()->set("option_powerled", powerled_GameForce->getSelected());
		}
	});
#endif

#if RK3326
	if (Utils::FileSystem::exists("/sys/class/leds/keros::ambient")) {
		auto buttonColor_r36ultra = std::make_shared< OptionListComponent<std::string> >(mWindow, _("BUTTON LED COLOR"));
		buttonColor_r36ultra->add(_("off"), "off", SystemConf::getInstance()->get("color_rgb") == "off" || SystemConf::getInstance()->get("color_rgb") == "");
		buttonColor_r36ultra->add(_("red"), "red", SystemConf::getInstance()->get("color_rgb") == "red");
		buttonColor_r36ultra->add(_("yellow"), "yellow", SystemConf::getInstance()->get("color_rgb") == "yellow");
		buttonColor_r36ultra->add(_("green"), "green", SystemConf::getInstance()->get("color_rgb") == "green");
		buttonColor_r36ultra->add(_("cyan"), "cyan", SystemConf::getInstance()->get("color_rgb") == "cyan");
		buttonColor_r36ultra->add(_("blue"), "blue", SystemConf::getInstance()->get("color_rgb") == "blue");
		buttonColor_r36ultra->add(_("purple"), "purple", SystemConf::getInstance()->get("color_rgb") == "purple");
		buttonColor_r36ultra->add(_("white"), "white", SystemConf::getInstance()->get("color_rgb") == "white");
		s->addWithLabel(_("BUTTON LED COLOR"), buttonColor_r36ultra);
		s->addSaveFunc([buttonColor_r36ultra]
		{
			if (buttonColor_r36ultra->changed()) {
				ApiSystem::getInstance()->setButtonColorR36Ultra(buttonColor_r36ultra->getSelected());
				SystemConf::getInstance()->set("color_rgb", buttonColor_r36ultra->getSelected());
			}
		});
	}

	auto powerled_r36 = std::make_shared< OptionListComponent<std::string> >(mWindow, _("POWER LED COLOR"));
	powerled_r36->add(_("on"), "on", SystemConf::getInstance()->get("option_powerled") == "on" || SystemConf::getInstance()->get("option_powerled") == "");
	powerled_r36->add(_("off"), "off", SystemConf::getInstance()->get("option_powerled") == "off");
	s->addWithLabel(_("POWER LED COLOR"), powerled_r36);
	s->addSaveFunc([powerled_r36]
	{
		if (powerled_r36->changed()) {
			ApiSystem::getInstance()->setPowerLedR36(powerled_r36->getSelected());
			SystemConf::getInstance()->set("option_powerled", powerled_r36->getSelected());
		}
	});
#endif

	// Overclock choice, only when the device offers more than the default
	std::vector<std::string> availableOverclocking;
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::OVERCLOCK))
		availableOverclocking = ApiSystem::getInstance()->getAvailableOverclocking();

	if (availableOverclocking.size() > 1)
	{
		auto overclock_choice = std::make_shared<OptionListComponent<std::string>>(window, _("OVERCLOCK"), false);

		std::string currentOverclock = Settings::getInstance()->getString("Overclock");
		if (currentOverclock == "")
			currentOverclock = "none";

		// Overclocking device
		bool isOneSet = false;
		for (auto it = availableOverclocking.begin(); it != availableOverclocking.end(); it++)
		{
			std::vector<std::string> tokens = Utils::String::split(*it, ' ');
			if (tokens.size() >= 2)
			{
				// concatenat the ending words
				std::string vname;
				for (unsigned int i = 1; i < tokens.size(); i++)
				{
					if (i > 1) vname += " ";
					vname += tokens.at(i);
				}
				bool isSet = currentOverclock == std::string(tokens.at(0));
				if (isSet)
					isOneSet = true;

				if (vname == "NONE" || vname == "none")
					vname = _("NONE");

				overclock_choice->add(vname, tokens.at(0), isSet);
			}
		}

		if (isOneSet == false)
		{
			if (currentOverclock == "none")
				overclock_choice->add(_("NONE"), currentOverclock, true);
			else
				overclock_choice->add(currentOverclock, currentOverclock, true);
		}

		// overclocking
		s->addWithLabel(_("OVERCLOCK"), overclock_choice);

		s->addSaveFunc([overclock_choice, window, s]
		{
			if (overclock_choice->changed() && Settings::getInstance()->setString("Overclock", overclock_choice->getSelected()))
			{
				ApiSystem::getInstance()->setOverclock(overclock_choice->getSelected());
				s->setVariable("reboot", true);
			}
		});
	}
}

void GuiMenu::addStorageAndAdvancedSettings(GuiSettings* s)
{
	Window* window = mWindow;
	const bool isFullUI = UIModeController::getInstance()->isUIModeFull();

#ifdef BATOCERA
	s->addEntry(_("DMD"), true, [this] { openDmdSettings(); });
#endif

#ifdef BATOCERA
        s->addEntry(_("MULTISCREENS"), true, [this] { openMultiScreensSettings(); });
#endif

#ifdef BATOCERA
	s->addGroup(_("STORAGE"));

	// Storage device
	std::vector<std::string> availableStorage = ApiSystem::getInstance()->getAvailableStorageDevices();
	if (availableStorage.size())
	{
		std::string selectedStorage = ApiSystem::getInstance()->getCurrentStorage();

		auto optionsStorage = std::make_shared<OptionListComponent<std::string> >(window, _("STORAGE DEVICE"), false);
		for (auto it = availableStorage.begin(); it != availableStorage.end(); it++)
		{
				if (Utils::String::startsWith(*it, "DEV"))
				{
					std::vector<std::string> tokens = Utils::String::split(*it, ' ');

					if (tokens.size() >= 3) {
						// concatenat the ending words
						std::string vname = "";
						for (unsigned int i = 2; i < tokens.size(); i++) {
							if (i > 2) vname += " ";
							vname += tokens.at(i);
						}
						optionsStorage->add(vname, (*it), selectedStorage == std::string("DEV " + tokens.at(1)));
					}
				} else {
				  std::vector<std::string> tokens = Utils::String::split(*it, ' ');
				  if (tokens.size() == 1) {
					optionsStorage->add((*it), (*it), selectedStorage == (*it));
				  } else {
				    // concatenat the ending words
				    std::string vname = "";
				    for (unsigned int i = 1; i < tokens.size(); i++) {
				      if (i > 1) vname += " ";
				      vname += tokens.at(i);
				    }
				    optionsStorage->add(_(vname.c_str()), tokens.at(0), selectedStorage == tokens.at(0));
				  }
				}
		}

		s->addWithLabel(_("STORAGE DEVICE"), optionsStorage);
		s->addSaveFunc([optionsStorage, selectedStorage, s]
		{
			if (optionsStorage->changed())
			{
				ApiSystem::getInstance()->setStorage(optionsStorage->getSelected());
				s->setVariable("reboot", true);
			}
		});
	}

	// backup
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BACKUP))
		s->addEntry(_("BACKUP USER DATA"), true, [this] { mWindow->pushGui(new GuiBackupStart(mWindow)); });

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::INSTALL))
		s->addEntry(_("INSTALL ON A NEW DISK"), true, [this] { mWindow->pushGui(new GuiInstallStart(mWindow)); });

	s->addEntry(_("EJECT AN EXTRA DISK"), true, [this] { openUnmountDriveSettings(); });

    auto diskFormat = std::make_shared<OptionListComponent<std::string>>(window, _("EXTRA DRIVE FILESYSTEM TYPE"), false);

    // Load saved preference (default to btrfs)
    std::string selectedFormat = SystemConf::getInstance()->get("system.external_disk_format");

    if (selectedFormat.empty()) selectedFormat = "btrfs";

    std::vector<std::string> fstypes = ApiSystem::getInstance()->getFormatFileSystems();
    if (fstypes.empty()) fstypes = { "ext4", "btrfs", "exfat" };

    for (const auto& fs : fstypes) {
        diskFormat->add(Utils::String::toUpper(fs), fs, selectedFormat == fs);
    }

    if (!diskFormat->hasSelection()) {
         diskFormat->selectFirstItem();
    }

    s->addWithLabel(_("EXTRA DRIVE FILESYSTEM TYPE"), diskFormat);

    s->addSaveFunc([diskFormat] {
        if (diskFormat->changed()) {
            SystemConf::getInstance()->set("system.external_disk_format", diskFormat->getSelected());
            SystemConf::getInstance()->saveSystemConf();
        }
    });

	s->addGroup(_("ADVANCED"));

	if(ApiSystem::getInstance()->isScriptingSupported(ApiSystem::SERVICES)) {
	  // Services
	  if (isFullUI)
	    s->addEntry(_("SERVICES"), true, [this] { openServicesSettings(); });
	}

	// Security
	s->addEntry(_("SECURITY"), true, [this, s]
	{
		GuiSettings *securityGui = new GuiSettings(mWindow, _("SECURITY").c_str());
		auto securityEnabled = std::make_shared<SwitchComponent>(mWindow);
		securityEnabled->setState(SystemConf::getInstance()->get("system.security.enabled") == "1");
		securityGui->addWithDescription(_("ENFORCE SECURITY"), _("Require a password for accessing the network share."), securityEnabled);

		auto rootpassword = std::make_shared<TextComponent>(mWindow, ApiSystem::getInstance()->getRootPassword(), ThemeData::getMenuTheme()->Text.font, ThemeData::getMenuTheme()->Text.color);
		securityGui->addWithLabel(_("ROOT PASSWORD"), rootpassword);

#ifdef BATOCERA
		auto cpuMitigations = std::make_shared<SwitchComponent>(mWindow);
		cpuMitigations->setState(ApiSystem::getInstance()->areCpuMitigationsEnabled());
		securityGui->addWithDescription(
			_("CPU SECURITY MITIGATIONS"),
			_("Disabling mitigations may improve performance on some systems at the cost of reduced protection against certain CPU vulnerabilities."),
			cpuMitigations);
#endif

		securityGui->addSaveFunc([this, securityEnabled, s]
		{
			Window* window = this->mWindow;

			if (securityEnabled->changed())
			{
				SystemConf::getInstance()->set("system.security.enabled", securityEnabled->getState() ? "1" : "0");
				SystemConf::getInstance()->saveSystemConf();
				s->setVariable("reboot", true);
			}
		});

#ifdef BATOCERA
		securityGui->addSaveFunc([cpuMitigations, s]
		{
			if (cpuMitigations->changed())
			{
				if (ApiSystem::getInstance()->setCpuMitigationsEnabled(cpuMitigations->getState()))
					s->setVariable("reboot", true);
			}
		});
#endif

		mWindow->pushGui(securityGui);
	});
#else
	if (isFullUI)
	{
		s->addGroup(_("ADVANCED"));

		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::SERVICES) && ApiSystem::getInstance()->getServices().size())
			s->addEntry(_("SERVICES"), true, [this] { openServicesSettings(); });
	}
#endif
}

// What the frontend has that is of none of its other pages: the same everywhere
void GuiMenu::openGeneralSettings()
{
	Window *window = mWindow;

	auto s = new GuiSettings(mWindow, _("GENERAL SETTINGS"));

	s->addEntry(_("ABOUT"), true, [this] { openSystemInformations(); });

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::PDFEXTRACTION) && Utils::FileSystem::exists(Paths::getUserManualPath()))
		s->addEntry(_("VIEW USER MANUAL"), false, [window] { GuiImageViewer::showPdf(window, Paths::getUserManualPath()); });

	s->addGroup(_("OPTIONS"));
	addLanguageSettings(s);
	addGeneralSettings(s);
	addKodiSettings(s);

#ifdef __ANDROID__
	s->addGroup(_("ANDROID"));
	s->addEntry(_("PERMISSIONS AND FOLDERS"), true, [window] { window->pushGui(new GuiAndroidSetup(window)); });
#endif

	addStorageAndAdvancedSettings(s);

	// Developer options: they show after the version was pressed 7 times (see GuiSystemInformation)
	if (UIModeController::getInstance()->isUIModeFull() && Settings::getInstance()->getBool("DeveloperOptions"))
		s->addEntry(_("FRONTEND DEVELOPER OPTIONS"), true, [this] { openDeveloperSettings(); });

	s->removeLastRowIfGroup();

	mWindow->pushGui(s);
}

// The machine itself, where there is nothing else to set it with (see ApiSystem::hasConsoleSettings)
void GuiMenu::openSystemSettings()
{
	Window *window = mWindow;

	auto s = new GuiSettings(mWindow, _("SYSTEM SETTINGS"));

	s->addGroup(_("CONNECTIONS AND DEVICES"));
#if defined(HAVE_NETWORKMANAGER)
	if (NetworkManager::isAvailable())
		s->addEntry(_("NETWORK SETTINGS"), true, [window] { window->pushGui(new GuiNetworkSettings(window)); }, ":/icons/signal-wifi-fill.svg");
#endif
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BLUETOOTH))
		s->addEntry(_("BLUETOOTH SETTINGS"), true, [window] { GuiControllersSettings::openBluetoothSettings(window); }, ":/icons/bluetooth-fill.svg");
	s->addEntry(_("KEYBOARD"), true, [window] { openKeyboardSettings(window); }, ":/icons/keyboard-box-fill.svg");
	if (GuiMobileConfig::isAvailable()) // (what is hard to type with a controller)
		s->addEntry(_("CONFIGURE FROM YOUR PHONE"), true, [window] { GuiMobileConfig::show(window); }, ":/icons/smartphone-fill.svg");

	s->addGroup(_("SCREEN"));
	addDisplaySettings(s);
	addBrightnessSettings(s);

	s->addGroup(_("SOUND"));
	addSystemSoundSettings(s, true);

	s->addGroup(_("TIME AND LANGUAGE"));
	s->addEntry(_("DATE AND TIME"), true, [window] { openDateSettings(window); }, ":/icons/calendar-fill.svg");
	addSystemLanguageSettings(s);

	s->addGroup(_("HARDWARE"));
	addBootAndBiosSettings(s);
	addDeviceSettings(s);

	s->removeLastRowIfGroup();

	s->onFinalize([s, window]
	{
		if (s->getVariable("exitreboot") && Settings::getInstance()->getBool("ExitOnRebootRequired"))
		{
			Utils::Platform::quitES(Utils::Platform::QuitMode::QUIT);
			return;
		}

		if (s->getVariable("reboot") || s->getVariable("exitreboot"))
			askForReboot(window);
	});

	mWindow->pushGui(s);
}

void GuiMenu::openFormatDriveSettings()
{
	Window *window = mWindow;

	auto s = new GuiSettings(mWindow, _("FORMAT DEVICE").c_str());

	// Drive
	auto optionsStorage = std::make_shared<OptionListComponent<std::string> >(window, _("DEVICE TO FORMAT"), false);

	std::vector<std::string> disks = ApiSystem::getInstance()->getFormatDiskList();
	if (disks.size() == 0)
		optionsStorage->add(_("NONE"), "", false);
	else
	{
		for (auto disk : disks)
		{
			auto idx = disk.find(" ");
			if (idx != std::string::npos)
				optionsStorage->add(disk.substr(idx + 1), disk.substr(0, idx), false);
		}
	}

	optionsStorage->selectFirstItem();
	s->addWithLabel(_("DEVICE TO FORMAT"), optionsStorage);

	// File system
	auto fileSystem = std::make_shared<OptionListComponent<std::string> >(window, _("FILE SYSTEM"), false);

	std::vector<std::string> fileSystems = ApiSystem::getInstance()->getFormatFileSystems();
	if (fileSystems.size() == 0)
		fileSystem->add(_("NONE"), "", false);
	else
	{
		for (auto fs : fileSystems)
			fileSystem->add(fs, fs, false);
	}

	fileSystem->selectFirstItem();
	s->addWithLabel(_("FILE SYSTEM"), fileSystem);

	s->addEntry(_("FORMAT NOW"), false, [s, optionsStorage, fileSystem, window]
		{
			std::string disk = optionsStorage->getSelected();
			std::string fs = fileSystem->getSelected();

			if (disk.empty() || fs.empty())
			{
				window->pushGui(new GuiMsgBox(window, _("SELECTED OPTIONS ARE INVALID")));
				return;
			}

			window->pushGui(new GuiMsgBox(window, _("Are you sure you want to format this drive?"), _("YES"), [s, window, disk, fs]
			{
				ThreadedFormatter::start(window, disk, fs);
				s->close();
			}, _("NO"), nullptr));

		});

	mWindow->pushGui(s);
}
#ifdef BATOCERA

void GuiMenu::openUnmountDriveSettings()
{
	Window *window = mWindow;
	auto s = new GuiSettings(mWindow, _("SAFELY EJECT A DISK").c_str());
	auto optionsStorage = std::make_shared<OptionListComponent<std::string>>(window, _("MERGED DRIVE"), false);

	// Ask the manager for a list of merged drives that can be ejected
	std::vector<std::string> merged_drives = ApiSystem::getInstance()->getEjectableDrives();

	bool found = false;
	for(const auto& line : merged_drives)
	{
		size_t delimiter = line.find(":");
		if (delimiter != std::string::npos)
		{
			std::string name = line.substr(0, delimiter);
			std::string path = line.substr(delimiter + 1);
			optionsStorage->add(name, path, false);
			found = true;
		}
	}

	if (!found) {
		optionsStorage->add(_("NO MERGED DRIVES FOUND"), "", true);
	} else {
		optionsStorage->selectFirstItem();
	}

	s->addWithLabel(_("MERGED DRIVE"), optionsStorage);

	s->addEntry(_("EJECT"), false, [s, optionsStorage, window]
	{
		std::string path = optionsStorage->getSelected();
		if (path.empty()) {
			window->pushGui(new GuiMsgBox(window, _("NO DRIVE SELECTED")));
			return;
		}

		window->pushGui(new GuiMsgBox(window, "Are you sure you want to eject this drive?\n\nThis will unmount the drive and remove it from the boot configuration.",
			"YES, EJECT", [s, window, path]
			{
				auto* ac = window->createAsyncNotificationComponent();
				ac->updateText(_("Ejecting..."));

				window->postToUiThread([window, ac, path, s]() {
					bool success = ApiSystem::getInstance()->ejectDrive(path);

					window->postToUiThread([window, ac, success, s]() {
						ac->close();

						if (success) {
							window->pushGui(new GuiMsgBox(window, "DEVICE EJECTED SAFELY.\nGAME LISTS WILL REFRESH WHEN YOU CLICK OK.", "OK", [window, s] {
								s->close();
                                if (ViewController::get()) {
                                    if (ThreadedScraper::isRunning() || ThreadedHasher::isRunning()) {
                                        return;
                                    }
                                    Scripting::fireEvent("update-gamelists");
                                    ViewController::reloadAllGames(window, true, true);
                                }
							}));
						} else {
							window->pushGui(new GuiMsgBox(window, "FAILED TO EJECT DEVICE.", "OK"));
						}
					});
				});
			}, "NO", nullptr));
	});

	mWindow->pushGui(s);
}
#endif
