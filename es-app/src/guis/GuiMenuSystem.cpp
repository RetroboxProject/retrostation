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
#include "guis/GuiGeneralScreensaverOptions.h"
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
#include "platform/android/AndroidBridge.h"
#include "AndroidEmulators.h"
#endif

#include "SystemConf.h"
#include "ApiSystem.h"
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
#include "guis/GuiTask.h"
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
	server->addRange({ { _("DISABLED"), "" }, { _("DMDSERVER (for real dmd)"), "dmd_real" }, { _("SIMULATOR (for web dmd)"), "dmd_simulator" } }, current_server);
	s->addWithDescription(_("SERVER"), _("dmd server"), server);

	// format
	auto format = std::make_shared< OptionListComponent<std::string> >(window, _("FORMAT"), false);
	std::string current_format = SystemConf::getInstance()->get("dmd.format");
	format->addRange({ { _("AUTO"), "" }, { "SD", "sd" }, { "HD", "hd" } }, current_format);
	s->addWithDescription(_("FORMAT"), _("dmd matrix size"), format);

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
	modes.push_back("debug");

	auto level = Settings::getInstance()->getString("LogLevel");
	if (level.empty())
		level = "default";

	for (auto it = modes.cbegin(); it != modes.cend(); it++)
		logLevel->add(_(it->c_str()), *it, level == *it);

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
			std::string question = _("CREATE A SUPPORT FILE? IT INCLUDES LOGS, CONFIGURATION FILES AND SYSTEM INFORMATION (PASSWORDS ARE MASKED).");
#else
			std::string question = _("CREATE A SUPPORT FILE? THIS INCLUDES ALL DATA IN YOUR SYSTEM FOLDER.");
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

	s->addWithDescription(_("CLEAN GAMELISTS & REMOVE UNUSED MEDIA"), _("Remove unused entries, and clean references to missing medias."), nullptr, [this, s]
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("ARE YOU SURE?"), _("YES"), [&]
		{
			int idx = 0;
			for (auto system : SystemData::sSystemVector)
			{
				mWindow->renderSplashScreen(_("Cleaning") + ": " + system->getFullName(), (float)idx / (float)SystemData::sSystemVector.size());
				cleanupGamelist(system);
				idx++;
			}

			mWindow->closeSplashScreen();
		}, _("NO"), nullptr));
	});

	s->addWithDescription(_("RESET GAMELISTS USAGE DATA"), _("Reset values of GameTime, PlayCount and LastPlayed metadata."), nullptr, [this, s]
		{
			mWindow->pushGui(new GuiMsgBox(mWindow, _("ARE YOU SURE?"), _("YES"), [&]
				{
					int idx = 0;
					for (auto system : SystemData::sSystemVector)
					{
						mWindow->renderSplashScreen(_("Cleaning") + ": " + system->getFullName(), (float)idx / (float)SystemData::sSystemVector.size());
						resetGamelistUsageData(system);
						idx++;
					}

					mWindow->closeSplashScreen();

					ViewController::reloadAllGames(mWindow, false);
				}, _("NO"), nullptr));
		});

	s->addWithDescription(_("RESET FILE EXTENSIONS"), _("Reset customized file extensions filters to default."), nullptr, [this, s]
	//s->addEntry(_("RESET FILE EXTENSIONS"), false, [this, s]
	{
		for (auto system : SystemData::sSystemVector)
			Settings::getInstance()->setString(system->getName() + ".HiddenExt", "");

		Settings::getInstance()->saveFile();
		ViewController::reloadAllGames(mWindow, false);
	});

	s->addEntry(_("REDETECT ALL GAMES' LANG/REGION"), false, [this]
	{
		Window* window = mWindow;
		window->pushGui(new GuiLoading<int>(window, _("PLEASE WAIT"), [](auto gui)
		{
			for (auto system : SystemData::sSystemVector)
			{
				if (system->isCollection() || !system->isGameSystem())
					continue;

				for (auto game : system->getRootFolder()->getFilesRecursive(GAME))
					game->detectLanguageAndRegion(true);
			}

			return 0;
		}));
	});

	s->addEntry(_("FIND ALL GAMES WITH NETPLAY/ACHIEVEMENTS"), false, [this] { ThreadedHasher::start(mWindow, ThreadedHasher::HASH_ALL, true); });

	s->addEntry(_("CLEAR CACHES"), true, [this, s]
		{
			auto rootPath = Utils::FileSystem::getGenericPath(Paths::getUserEmulationStationPath());

			Utils::FileSystem::deleteDirectoryFiles(rootPath + "/tmp/");
			Utils::FileSystem::deleteDirectoryFiles(Utils::FileSystem::getTempPath());
			Utils::FileSystem::deleteDirectoryFiles(Utils::FileSystem::getPdfTempPath());

			ViewController::reloadAllGames(mWindow, false);
		});
}

void GuiMenu::addDeveloperDisplaySettings(GuiSettings* s)
{
	s->addGroup(_("DISPLAY SETTINGS"));

	auto menuFontScale = std::make_shared< OptionListComponent<std::string> >(mWindow, _("MENU FONT SCALE"), false);
	menuFontScale->addRange({ { _("AUTO"), "" },{ "100%", "1.0" },{ "110%", "1.1" },{ "125%", "1.25" },{ "133%", "1.31" },{ "150%", "1.5" },{ "175%", "1.75" },{ "200%", "2" },{ "75%", "0.75" } ,{ "50%", "0.5" } },
		Settings::getInstance()->getString("MenuFontScale"));
	s->addWithLabel(_("MENU FONT SCALE"), menuFontScale);
	s->addSaveFunc([s, menuFontScale] { if (Settings::getInstance()->setString("MenuFontScale", menuFontScale->getSelected())) s->setVariable("reboot", true); });

	auto fontScale = std::make_shared< OptionListComponent<std::string> >(mWindow, _("FONT SCALE"), false);
	fontScale->addRange({ { _("AUTO"), "" },{ "100%", "1.0" },{ "110%", "1.1" },{ "125%", "1.25" },{ "133%", "1.31" },{ "150%", "1.5" },{ "175%", "1.75" },{ "200%", "2" },{ "75%", "0.75" } ,{ "50%", "0.5" } },
		Settings::getInstance()->getString("FontScale"));
	s->addWithLabel(_("THEME FONT SCALE"), fontScale);
	s->addSaveFunc([s, fontScale] { if (Settings::getInstance()->setString("FontScale", fontScale->getSelected())) s->setVariable("reboot", true); });

	auto fullScreenMenus = std::make_shared< OptionListComponent<std::string> >(mWindow, _("FULL SCREEN MENUS"), false);
	fullScreenMenus->addRange({ { _("AUTO"), "" },{ "YES", "true" },{ "NO", "false" } }, Settings::getInstance()->getString("FullScreenMenu"));
	s->addWithLabel(_("FULL SCREEN MENUS"), fullScreenMenus);
	s->addSaveFunc([s, fullScreenMenus] { if (Settings::getInstance()->setString("FullScreenMenu", fullScreenMenus->getSelected())) s->setVariable("reboot", true); });

	auto isSmallScreen = std::make_shared< OptionListComponent<std::string> >(mWindow, _("FORCE SMALL SCREEN THEMING"), false);
	isSmallScreen->addRange({ { _("AUTO"), "" },{ "YES", "true" },{ "NO", "false" } }, Settings::getInstance()->getString("ForceSmallScreen"));
	s->addWithLabel(_("FORCE SMALL SCREEN THEMING"), isSmallScreen);
	s->addSaveFunc([s, isSmallScreen] { if (Settings::getInstance()->setString("ForceSmallScreen", isSmallScreen->getSelected())) s->setVariable("reboot", true); });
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

	s->addGroup(_("USER INTERFACE"));

	// carousel transition option
	auto move_carousel = std::make_shared<SwitchComponent>(mWindow);
	move_carousel->setState(Settings::getInstance()->getBool("MoveCarousel"));
	s->addWithLabel(_("CAROUSEL TRANSITIONS"), move_carousel);
	s->addSaveFunc([move_carousel] { Settings::getInstance()->setBool("MoveCarousel", move_carousel->getState()); });

	// quick system select (left/right in game list view)
	auto quick_sys_select = std::make_shared<SwitchComponent>(mWindow);
	quick_sys_select->setState(Settings::getInstance()->getBool("QuickSystemSelect"));
	s->addWithLabel(_("QUICK SYSTEM SELECT"), quick_sys_select);
	s->addSaveFunc([quick_sys_select] { Settings::getInstance()->setBool("QuickSystemSelect", quick_sys_select->getState()); });

	// quick jump next letter (R2/L2 in game list view)
	auto quick_jump_letter = std::make_shared<SwitchComponent>(mWindow);
	quick_jump_letter->setState(Settings::getInstance()->getBool("QuickJumpLetter"));
	s->addWithLabel(_("QUICK JUMP LETTER"), quick_jump_letter);
	s->addSaveFunc([quick_jump_letter] { Settings::getInstance()->setBool("QuickJumpLetter", quick_jump_letter->getState()); });

	// Enable OSK (On-Screen-Keyboard)
	auto osk_enable = std::make_shared<SwitchComponent>(mWindow);
	osk_enable->setState(Settings::getInstance()->getBool("UseOSK"));
	s->addWithLabel(_("ON-SCREEN KEYBOARD"), osk_enable);
	s->addSaveFunc([osk_enable] { Settings::getInstance()->setBool("UseOSK", osk_enable->getState()); });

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
	if (GameSession::isSupportedSession())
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

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::GAMESETTINGS))
	{
		auto retroarchRgui = std::make_shared< OptionListComponent<std::string> >(mWindow, _("RETROARCH MENU DRIVER"), false);
		retroarchRgui->addRange({ { _("AUTO"), "" },{ "rgui", "rgui" },{ "xmb", "xmb" },{ "ozone", "ozone" },{ "glui", "glui" } }, SystemConf::getInstance()->get("global.retroarch.menu_driver"));
		s->addWithLabel(_("RETROARCH MENU DRIVER"), retroarchRgui);
		s->addSaveFunc([retroarchRgui] { SystemConf::getInstance()->set("global.retroarch.menu_driver", retroarchRgui->getSelected()); });
	}

	auto invertJoy = std::make_shared<SwitchComponent>(mWindow);
	invertJoy->setState(Settings::getInstance()->getBool("InvertButtons"));
	s->addWithDescription(_("SWITCH CONFIRM & CANCEL BUTTONS IN EMULATIONSTATION"), _("Switches the South and East buttons' functionality"), invertJoy);
	s->addSaveFunc([this, s, invertJoy]
	{
		if (Settings::getInstance()->setBool("InvertButtons", invertJoy->getState()))
		{
			InputConfig::AssignActionButtons();
			s->setVariable("reloadAll", true);
		}
	});

	auto invertLongPress = std::make_shared<SwitchComponent>(mWindow);
	invertLongPress->setState(Settings::getInstance()->getBool("GameOptionsAtNorth"));
	s->addWithDescription(_("ACCESS GAME OPTIONS WITH NORTH BUTTON"), _("Switches to short-press North for Savestates & long-press South button for Game Options"), invertLongPress);
	s->addSaveFunc([this, s, invertLongPress]
	{
		if (Settings::getInstance()->setBool("GameOptionsAtNorth", invertLongPress->getState()))
			s->setVariable("reloadAll", true);
	});

	auto infoOnPress = std::make_shared<SwitchComponent>(mWindow);
	infoOnPress->setState(Settings::getInstance()->getBool("GameInfoOnPress"));
	s->addWithDescription(_("OPEN THE GAME INFO WITH A"), _("A shows the info of a game, with its play button, instead of launching it. Hold A for the options"), infoOnPress);
	s->addSaveFunc([infoOnPress] { Settings::getInstance()->setBool("GameInfoOnPress", infoOnPress->getState()); });

	auto firstJoystickOnly = std::make_shared<SwitchComponent>(mWindow);
	firstJoystickOnly->setState(Settings::getInstance()->getBool("FirstJoystickOnly"));
	s->addWithLabel(_("CONTROL EMULATIONSTATION WITH FIRST JOYSTICK ONLY"), firstJoystickOnly);
	s->addSaveFunc([this, firstJoystickOnly] { Settings::getInstance()->setBool("FirstJoystickOnly", firstJoystickOnly->getState()); });

  // Keep default behavior, but make it configurable
  s->addSwitch(_("RIGHT ANALOG STICK CHANGES VOLUME"),
             _("Move the right stick up/down to raise or lower the audio volume."),
             "RightStickVolume", true, nullptr);

//#if !defined(WIN32)
	{
	  auto gun_mt = std::make_shared<SliderComponent>(mWindow, 0.f, 10.f, 0.1f, "%");
	  gun_mt->setValue(Settings::getInstance()->getFloat("GunMoveTolerence"));
	  s->addWithLabel(_("GUN MOVE TOLERENCE"), gun_mt);
	  s->addSaveFunc([gun_mt] {
	    Settings::getInstance()->setFloat("GunMoveTolerence", gun_mt->getValue());
	  });
	}
//#endif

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

	// Network Indicator
	auto networkIndicator = std::make_shared<SwitchComponent>(mWindow);
	networkIndicator->setState(Settings::getInstance()->getBool("ShowNetworkIndicator"));
	s->addWithLabel(_("SHOW NETWORK INDICATOR"), networkIndicator);
	s->addSaveFunc([networkIndicator] { Settings::getInstance()->setBool("ShowNetworkIndicator", networkIndicator->getState()); });
#endif
}

void GuiMenu::addDeveloperOptimizationSettings(GuiSettings* s)
{
	s->addGroup(_("OPTIMIZATIONS"));

	// preload UI
	auto preloadUI = std::make_shared<SwitchComponent>(mWindow);
	preloadUI->setState(Settings::getInstance()->getBool("PreloadUI"));
	s->addWithDescription(_("PRELOAD UI ELEMENTS ON BOOT"), _("Reduces lag when entering gamelists from the system menu, increases boot time"), preloadUI);
	s->addSaveFunc([preloadUI] { Settings::getInstance()->setBool("PreloadUI", preloadUI->getState()); });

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

	// threaded loading
	auto threadedLoading = std::make_shared<SwitchComponent>(mWindow);
	threadedLoading->setState(Settings::getInstance()->getBool("ThreadedLoading"));
	s->addWithLabel(_("THREADED LOADING"), threadedLoading);
	s->addSaveFunc([threadedLoading] { Settings::getInstance()->setBool("ThreadedLoading", threadedLoading->getState()); });

	// threaded loading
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

void GuiMenu::openDeveloperSettings()
{
	Window *window = mWindow;

	auto s = new GuiSettings(mWindow, _("FRONTEND DEVELOPER OPTIONS").c_str());

	addDeveloperVideoSettings(s);
	addDeveloperToolSettings(s);
	addDeveloperDisplaySettings(s);
	addDeveloperDataSettings(s);
	addDeveloperInterfaceSettings(s);
	addDeveloperOptimizationSettings(s);

	s->onFinalize([s, window]
	{
		if (s->getVariable("reboot"))
			window->displayNotificationMessage(_U("\uF011  ") + _("REBOOT REQUIRED TO APPLY THE NEW CONFIGURATION"));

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

void GuiMenu::addLanguageSettings(GuiSettings* s)
{
	Window* window = mWindow;

	// language choice
	auto language_choice = std::make_shared<OptionListComponent<std::string> >(window, _("LANGUAGE"), false);

	// retrobox: "auto" follows the system language; only an explicit choice is stored
	std::string language = SystemConf::getInstance()->getStored("system.language");
	if (language == "auto")
		language.clear();

	// retrobox: in console mode the language is the system's (its locale), which the system
	// settings program reads and sets: only the languages the system has a locale for are
	// offered, the system's is the one selected, and there is no "auto"
	bool systemLanguage = false;
	std::vector<std::string> systemLanguages;
#if !WIN32
	if (ApiSystem::getInstance()->hasConsoleSettings())
	{
		systemLanguages = ApiSystem::getInstance()->getSystemLanguages();
		if (!systemLanguages.empty())
		{
			systemLanguage = true;
			language = ApiSystem::getInstance()->getSystemLanguage();
		}
	}
#endif

	bool languageListed = false;
	auto addLanguage = [&](const std::string& name, const std::string& code, bool selected)
	{
		if (systemLanguage && std::find(systemLanguages.cbegin(), systemLanguages.cend(), code) == systemLanguages.cend())
			return;

		if (systemLanguage)
			selected = (code == language);

		languageListed = languageListed || selected;
		language_choice->add(name, code, selected);
	};

	if (!systemLanguage)
		language_choice->add(_("AUTO") + " (" + SystemConf::getInstance()->get("system.language") + ")", "auto", language.empty());

	if(EsLocale::isRTL()) {
	  addLanguage("العربية", "ar_YE", language == "ar_YE");
	} else {
	  // force rtl processing
	  addLanguage(Font::processRTLText("العربية"), "ar_YE", language == "ar_YE");
	}
	addLanguage("CATALÀ",               "ca_ES", language == "ca_ES");
	addLanguage("ČEŠTINA",                "cs_CZ", language == "cs_CZ");
	addLanguage("CYMRAEG",              "cy_GB", language == "cy_GB");
	addLanguage("DEUTSCH", 	     "de_DE", language == "de_DE");
	addLanguage("ΕΛΛΗΝΙΚΆ",                "el_GR", language == "el_GR");
	addLanguage("ENGLISH (US)", 	     "en_US", language == "en_US" || language == "en");
	addLanguage("ENGLISH (UK)", 	     "en_GB", language == "en_GB");
	addLanguage("ESPAÑOL", 	     "es_ES", language == "es_ES" || language == "es");
	addLanguage("ESPAÑOL MEXICANO",     "es_MX", language == "es_MX");
	addLanguage("EUSKARA",               "eu_ES", language == "eu_ES");
	addLanguage("SUOMI",                "fi_FI", language == "fi_FI");
	addLanguage("FRANÇAIS",             "fr_FR", language == "fr_FR" || language == "fr");
	addLanguage("GALEGO",               "gl_ES", language == "gl_ES");
	addLanguage(Font::processRTLText("עברית"), "he_IL", language == "he_IL");
	addLanguage("HRVATSKI",            "hu_HU", language == "hu_HU");
	addLanguage("BAHASA INDONESIA",     "id_ID", language == "id_ID");
	addLanguage("ITALIANO",             "it_IT", language == "it_IT");
	addLanguage("日本語", 	     "ja_JP", language == "ja_JP");
	addLanguage("한국어",   	     "ko_KR", language == "ko_KR" || language == "ko");
	addLanguage("NORSK BOKMÅL",     "nb_NO", language == "nb_NO");
	addLanguage("NEDERLANDS",                "nl_NL", language == "nl_NL");
	addLanguage("NORSK NYNORSK",            "nn_NO", language == "nn_NO");
	addLanguage("OCCITAN",              "oc_FR", language == "oc_FR");
	addLanguage("POLSKI",               "pl_PL", language == "pl_PL");
	addLanguage("PORTUGUÊS BRASILEIRO", "pt_BR", language == "pt_BR");
	addLanguage("PORTUGUÊS",   "pt_PT", language == "pt_PT");
	addLanguage("ROMÂNĂ",               "ro_RO", language == "ro_RO");
	addLanguage("РУССКИЙ",              "ru_RU", language == "ru_RU");
	addLanguage("SLOVENČINA", 	     "sk_SK", language == "sk_SK");
	addLanguage("SVENSKA", 	     "sv_SE", language == "sv_SE");
	addLanguage("TÜRKÇE",  	     "tr_TR", language == "tr_TR");
	addLanguage("УКРАЇНСЬКА",           "uk_UA", language == "uk_UA");
	addLanguage("TIẾNG VIỆT",           "vi_VN", language == "vi_VN");
	addLanguage("简体中文", 	     "zh_CN", language == "zh_CN");
	addLanguage("正體中文", 	     "zh_TW", language == "zh_TW");

	// a system language EmulationStation has no translation for: shown by its code
	if (systemLanguage && !languageListed)
		language_choice->add(language, language, true);

	s->addWithLabel(_("LANGUAGE (REGION)"), language_choice);
	s->addSaveFunc([window, language_choice, language, s, systemLanguage]
	{
		if (systemLanguage && language_choice->changed())
		{
			// the system's language first: the session starts with it again. EmulationStation
			// takes it too, so that it changes when EmulationStation starts again
			auto result = ApiSystem::getInstance()->setSystemLanguage(language_choice->getSelected());
			if (result.second != 0)
			{
				window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
				return;
			}
			s->setVariable("reboot", true);
		}

		if (language_choice->changed() && SystemConf::getInstance()->set("system.language", language_choice->getSelected()))
		{
			FileSorts::reset();
			MetaDataList::initMetadata();

#ifdef HAVE_INTL
			s->setVariable("exitreboot", true);
#endif
			s->setVariable("reloadGuiMenu", true);
		}
	});
}

void GuiMenu::addKeyboardSettings(GuiSettings* s)
{
	Window* window = mWindow;

	// Keyboard layout & variant
	// retrobox: the keyboard layout is the system's. On a desktop it belongs to the desktop
	// session; in console mode (EmulationStation is the only screen) it is offered here when
	// the machine has a system settings program, which reads and sets it.
#if !WIN32
	if (ApiSystem::getInstance()->hasConsoleSettings())
	{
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

	std::string kbHelpText = _("Select the physical keyboard layout. A reboot may be required for changes to take full effect.");

	s->addWithDescription(_("KEYBOARD LAYOUT"), kbHelpText, keyboard_layout);
	s->addWithDescription(_("KEYBOARD VARIANT"), kbHelpText, keyboard_variant);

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
	}
#endif
}

void GuiMenu::addTimezoneSettings(GuiSettings* s)
{
	// Timezone
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::ScriptId::TIMEZONES))
	{
		VectorEx<std::string> availableTimezones = ApiSystem::getInstance()->getTimezones();
		if (availableTimezones.size() > 0)
		{
			std::string currentTZ = ApiSystem::getInstance()->getCurrentTimezone();
			if (currentTZ.empty() || !availableTimezones.any([currentTZ](const std::string& tz) { return tz == currentTZ; }))
				currentTZ = "Europe/Paris";

			auto tzChoices = std::make_shared<OptionListComponent<std::string> >(mWindow, _("SELECT YOUR TIME ZONE"), false);

			for (auto tz : availableTimezones)
				tzChoices->add(_(Utils::String::toUpper(tz).c_str()), tz, currentTZ == tz);

			s->addWithLabel(_("TIME ZONE"), tzChoices);
			// retrobox: the system's time zone, set at once by the system settings program
			Window* tzWindow = mWindow;
			s->addSaveFunc([tzChoices, tzWindow]
			{
				if (!tzChoices->changed())
					return;

				auto result = ApiSystem::getInstance()->setSystemTimezone(tzChoices->getSelected());
				if (result.second != 0)
					tzWindow->pushGui(new GuiMsgBox(tzWindow, result.first, _("OK"), nullptr));
			});
		}
	}
}

void GuiMenu::addGeneralSettings(GuiSettings* s)
{
	Window* window = mWindow;

	// Clock time format (14:42 or 2:42 pm)
	s->addSwitch(_("SHOW CLOCK IN 12-HOUR FORMAT"), "ClockMode12", true);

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

// The page to set what is hard to type with a controller from a phone (its QR code): only where retrobox-system-settings
// is, which opens the page's port in the firewall
void GuiMenu::addMobileConfigSettings(GuiSettings* s)
{
	if (!GuiMobileConfig::isAvailable())
		return;

	Window* window = mWindow;
	s->addEntry(_("CONFIGURE FROM YOUR PHONE"), true, [window] { GuiMobileConfig::show(window); });
}

void GuiMenu::addKodiAndRommSettings(GuiSettings* s)
{
	Window* window = mWindow;

	// KODI: the app Kodi.kodi of the apps is made (or deleted) when Retrobox starts
#ifdef _ENABLE_KODI_
	auto kodi = std::make_shared<SwitchComponent>(mWindow);
	kodi->setState(SystemConf::getInstance()->getBool("kodi.enabled", true));
	s->addWithLabel(_("KODI INTEGRATION"), kodi);
	s->addSaveFunc([kodi] { SystemConf::getInstance()->setBool("kodi.enabled", kodi->getState()); });
#endif

	// ROMM : shows the RomM menu, and RomM games once this device is paired and synchronized
	s->addSwitch(_("ENABLE ROMM INTEGRATION"), Romm::CONF_ENABLED, false, [window]
	{
		window->postToUiThread([window] { GuiRommSettings::onIntegrationToggled(window); });
	});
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
	    s->addWithLabel(_("BRIGHTNESS") + lnstr, brightnessComponent);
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
	// VIDEO MODE. They are saved with the system settings program ("display set"); nothing
	// changes while the menu is open: when it is left the session starts over and applies them
	// before Retrobox starts ("display restart"), as batocera does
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

		s->addWithDescription(_("VIDEO OUTPUT"), _("Sets the main screen. The other screens are turned off."), display_output);
		s->addWithDescription(_("VIDEO MODE"), _("Sets the display's resolution. The session restarts to apply it."), display_mode);
		s->addSaveFunc([display_output, display_mode, curOutput, curMode, s, window]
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
			else
				s->setVariable("restartsession", true);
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
	    s->addWithDescription(_("VIDEO MODE"), _("Sets the display's resolution for emulationstation."), videoModeOptionList);
	    s->addSaveFunc([this, videoModeOptionList] { SystemConf::getInstance()->set("es.resolution", videoModeOptionList->getSelected()); });
	}
#endif
}

void GuiMenu::addAudioSettings(GuiSettings* s)
{
	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::AUDIODEVICE))
	{
		{
			// audio device
			auto optionsAudio = std::make_shared<OptionListComponent<std::string> >(mWindow, _("AUDIO OUTPUT"), false);

			std::string selectedAudio = SystemConf::getInstance()->get("audio.device");
			if (selectedAudio.empty())
				selectedAudio = "auto";

			auto fillAudio = [selectedAudio](OptionListComponent<std::string>* list, const std::vector<std::string>& availableAudio)
			{
				bool afound = false;
				for (auto it = availableAudio.begin(); it != availableAudio.end(); it++)
				{
					std::vector<std::string> tokens = Utils::String::split(*it, '\t');

					if (selectedAudio == tokens.at(0))
						afound = true;

					if (tokens.size() >= 2)
					{
						// concatenat the ending words
						std::string vname = "";
						for (unsigned int i = 1; i < tokens.size(); i++)
						{
							if (i > 2) vname += " ";
							vname += tokens.at(i);
						}
						list->add(vname, tokens.at(0), selectedAudio == tokens.at(0));
					}
					else
						list->add((*it), (*it), selectedAudio == tokens.at(0));
				}

				if (!afound)
					list->add(selectedAudio, selectedAudio, true);
			};

			fillAudio(optionsAudio.get(), {});
			optionsAudio->populateAsync<std::vector<std::string>>([] { return ApiSystem::getInstance()->getAvailableAudioOutputDevices(); }, fillAudio);

			s->addWithLabel(_("AUDIO OUTPUT"), optionsAudio);

			s->addSaveFunc([this, optionsAudio, selectedAudio]
			{
				if (optionsAudio->changed())
				{
					SystemConf::getInstance()->set("audio.device", optionsAudio->getSelected());
					ApiSystem::getInstance()->setAudioOutputDevice(optionsAudio->getSelected());
				}
				SystemConf::getInstance()->saveSystemConf();
			});
		}

		// audio profile
		{
			auto optionsAudioProfile = std::make_shared<OptionListComponent<std::string> >(mWindow, _("AUDIO PROFILE"), false);

			std::string selectedAudioProfile = SystemConf::getInstance()->get("audio.profile");
			if (selectedAudioProfile.empty())
				selectedAudioProfile = "auto";

			auto fillAudioProfiles = [selectedAudioProfile](OptionListComponent<std::string>* list, const std::vector<std::string>& availableAudioProfiles)
			{
				bool afound = false;
				for (auto it = availableAudioProfiles.begin(); it != availableAudioProfiles.end(); it++)
				{
					std::vector<std::string> tokens = Utils::String::split(*it, '\t');

					if (selectedAudioProfile == tokens.at(0))
						afound = true;

					std::string vname = "";
					if (tokens.size() >= 2)
					{
						// Check if the profile contains "bluez_card" and remove it from the display name
						if (tokens.at(1).find("bluez_card") != std::string::npos)
						{
							// Skip the "bluez_card" token and use the remaining tokens for the display name
							for (unsigned int i = 2; i < tokens.size(); i++)
							{
								if (i > 2) vname += " ";
								vname += tokens.at(i);
							}
						}
						else
						{
							// Normal concatenation for other profiles
							for (unsigned int i = 1; i < tokens.size(); i++)
							{
								if (i > 1) vname += " ";
								vname += tokens.at(i);
							}
						}
						list->add(vname, tokens.at(0), selectedAudioProfile == tokens.at(0));
					}
					else
						list->add((*it), (*it), selectedAudioProfile == tokens.at(0));
				}

				if (afound == false)
					list->add(selectedAudioProfile, selectedAudioProfile, true);
			};

			fillAudioProfiles(optionsAudioProfile.get(), {});
			optionsAudioProfile->populateAsync<std::vector<std::string>>([] { return ApiSystem::getInstance()->getAvailableAudioOutputProfiles(); }, fillAudioProfiles);

			s->addWithDescription(_("AUDIO PROFILE"), _("Available options can change depending on current audio output."), optionsAudioProfile);

			s->addSaveFunc([this, optionsAudioProfile, selectedAudioProfile]
			{
				if (optionsAudioProfile->changed()) {
					SystemConf::getInstance()->set("audio.profile", optionsAudioProfile->getSelected());
					ApiSystem::getInstance()->setAudioOutputProfile(optionsAudioProfile->getSelected());
				}
				SystemConf::getInstance()->saveSystemConf();
			});
		}
	}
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
#else
	if (!ApiSystem::getInstance()->isScriptingSupported(ApiSystem::GAMESETTINGS))
	{
		// Retroachievements
		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::RETROACHIVEMENTS))
			s->addEntry(_("RETROACHIEVEMENTS SETTINGS"), true, [this] { openRetroachievementsSettings(); });

		if (SystemData::isNetplayActivated() && ApiSystem::getInstance()->isScriptingSupported(ApiSystem::NETPLAY))
			s->addEntry(_("NETPLAY SETTINGS"), true, [this] { openNetplaySettings(); }, "iconNetplay");

		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BIOSINFORMATION))
		{
			s->addEntry(_("MISSING BIOS CHECK"), true, [this, s] { openMissingBiosSettings(); });
			s->addSwitch(_("CHECK BIOS FILES BEFORE RUNNING A GAME"), "CheckBiosesAtLaunch", true);
		}
	}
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

void GuiMenu::openSystemSettings()
{
	Window *window = mWindow;

	auto s = new GuiSettings(mWindow, _("SYSTEM SETTINGS").c_str());
	bool isFullUI = UIModeController::getInstance()->isUIModeFull();

	s->addGroup(_("SYSTEM"));

	// System informations
	s->addEntry(_("INFORMATION"), true, [this] { openSystemInformations(); });

	addLanguageSettings(s);
	addKeyboardSettings(s);
	addTimezoneSettings(s);
	addGeneralSettings(s);
	addKodiAndRommSettings(s);
	addMobileConfigSettings(s);
	addBrightnessSettings(s);
	addDisplaySettings(s);
	addAudioSettings(s);
	addBootAndBiosSettings(s);
	addDeviceSettings(s);
	addStorageAndAdvancedSettings(s);

#ifdef __ANDROID__
	s->addGroup(_("ANDROID"));

	// How long the emulators were in front, and whether they are still there, is only known with the usage access
	{
		const bool granted = AndroidBridge::hasUsageAccess();
		s->addWithDescription(_("USAGE ACCESS"), granted ? _("GAME TIME AND RUNNING GAMES ARE KNOWN") : _("NOT GIVEN: ONLY THE TIME AWAY IS COUNTED"), nullptr, [window]
		{
			if (!AndroidBridge::requestUsageAccess())
				window->pushGui(new GuiMsgBox(window, _("THE SETTINGS OF THE USAGE ACCESS COULD NOT BE OPENED"), _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
		}, "", true);
	}

	// With root the emulators can be followed: marks in the lists, Now playing, resume and close
	{
		auto rootMode = std::make_shared<SwitchComponent>(mWindow);
		rootMode->setState(Settings::getInstance()->getBool("AndroidRootMode"));
		s->addWithDescription(_("ROOT MODE"), _("Follows the game that is open (marks, Now playing, resume, close) and ends it when another starts. Needs root: it will be asked for. The tiles of the home screen change on the next start"), rootMode);
		s->addSaveFunc([rootMode]
		{
			if (Settings::getInstance()->setBool("AndroidRootMode", rootMode->getState()))
				AndroidEmulators::rootModeChanged();
		});
	}

	// What is at the top of the screen: the indicators of the frontend (controllers, clock, network, battery), nothing, or the bar
	// of Android made transparent (then the controllers go small, under its icons, on the right)
	{
		std::vector<std::pair<std::string, std::string>> bars = {
			{ _("INDICATORS OF THE FRONTEND"), "indicators" },
			{ _("NOTHING"), "none" },
			{ _("TRANSPARENT BAR OF ANDROID"), "system" } };
		s->addOptionList(_("TOP OF THE SCREEN"), _("What is shown above: the indicators and controllers of the frontend, nothing, or the notification bar of Android over a transparent background (the controllers are shown small below it)"), bars, "AndroidStatusBar", true, nullptr);
	}

	// The power button of the dock shows the power menu of Android when its accessibility service is on
	{
		const bool ready = AndroidBridge::run("android-power-ready") == 0;
		s->addWithDescription(_("POWER MENU"), ready ? _("THE POWER BUTTON SHOWS THE POWER MENU OF ANDROID") : _("OFF: THE POWER BUTTON SHOWS THE MENU OF THE FRONTEND. TURN ON THE RETROSTATION POWER MENU IN ACCESSIBILITY"), nullptr, [window]
		{
			if (AndroidBridge::run("android-am start -a android.settings.ACCESSIBILITY_SETTINGS") != 0)
				window->pushGui(new GuiMsgBox(window, _("THE ACCESSIBILITY SETTINGS COULD NOT BE OPENED"), _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
		}, "", true);
	}

	// The home button of Android goes to the home app: as this one, it comes back from any emulator
	{
		const bool isHome = AndroidBridge::isDefaultHome();
		s->addWithDescription(_("HOME APP"), isHome ? _("THIS IS THE HOME APP") : _("NOT THE HOME APP"), nullptr, [window]
		{
			if (!AndroidBridge::requestDefaultHome())
				window->pushGui(new GuiMsgBox(window, _("THE SETTINGS OF THE HOME APP COULD NOT BE OPENED"), _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
		}, "", true);
	}
#endif

	// Developer options
	if (isFullUI)
		s->addEntry(_("FRONTEND DEVELOPER OPTIONS"), true, [this] { openDeveloperSettings(); });

	auto pthis = this;
	s->onFinalize([s, pthis, window]
	{
		// retrobox: a new main screen or video mode starts the session over, which applies it
		// before Retrobox starts
		if (s->getVariable("restartsession"))
		{
			auto result = ApiSystem::getInstance()->restartSession();
			if (result.second == 0)
				return;

			window->pushGui(new GuiMsgBox(window, result.first, _("OK"), nullptr));
		}

		if (s->getVariable("exitreboot") && Settings::getInstance()->getBool("ExitOnRebootRequired"))
		{
			Utils::Platform::quitES(Utils::Platform::QuitMode::QUIT);
			return;
		}

		if (s->getVariable("reboot") || s->getVariable("exitreboot"))
			window->displayNotificationMessage(_U("\uF011  ") + _("REBOOT REQUIRED TO APPLY THE NEW CONFIGURATION"));

		if (s->getVariable("reloadGuiMenu"))
		{
			delete pthis;
			window->pushGui(new GuiMenu(window, false));
		}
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

			window->pushGui(new GuiMsgBox(window, _("ARE YOU SURE YOU WANT TO FORMAT THIS DRIVE?"), _("YES"), [s, window, disk, fs]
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

		window->pushGui(new GuiMsgBox(window, "ARE YOU SURE YOU WANT TO EJECT THIS DRIVE?\n\nThis will unmount the drive and remove it from the boot configuration.",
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
