#include "guis/GuiMenu.h"
#include "GameSession.h"
#include "guis/GuiRommSettings.h"
#include "romm/RommConfig.h"

#include "components/OptionListComponent.h"
#include "components/RoundButton.h"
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
#ifdef __ANDROID__
#include "platform/android/AndroidBridge.h"
#endif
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

#define fake_gettext_fade _("fade")
#define fake_gettext_fastfade _("fast fade")
#define fake_gettext_slide _("slide")
#define fake_gettext_fastslide _("fast slide")
#define fake_gettext_fadeslide _("fade & slide")
#define fake_gettext_instant _("instant")

#define fake_gettext_system       _("System")
#define fake_gettext_architecture _("Architecture")
#define fake_gettext_diskformat   _("Disk format")
#define fake_gettext_temperature  _("Temperature")
#define fake_gettext_avail_memory _("Available memory")
#define fake_gettext_battery      _("Battery")
#define fake_gettext_model        _("Model")
#define fake_gettext_cpu_model    _("Cpu model")
#define fake_gettext_cpu_number   _("Cpu number")
#define fake_gettext_cpu_frequency _("Cpu max frequency")
#define fake_gettext_cpu_feature  _("Cpu feature")

#define fake_gettext_available_memory               _("Available Memory")
#define fake_gettext_display_resolution             _("Display Resolution")
#define fake_gettext_display_refresh_rate           _("Display Refresh Rate")
#define fake_gettext_opengl_driver_version          _("OpenGL Driver Version")
#define fake_gettext_vulkan_driver_name             _("Vulkan Driver Name")
#define fake_gettext_vulkan_driver_version          _("Vulkan Driver Version")
#define fake_gettext_data_partition_format          _("Data Partition Format")
#define fake_gettext_data_partition_available_space _("Data Partition Available Space")
#define fake_gettext_network_ip_address             _("Network IP Address")
#define fake_gettext_uefi_boot                      _("UEFI Boot")
#define fake_gettext_secure_boot                    _("Secure Boot")

#define fake_gettext_simple_bilinear_simple	pgettext("game_options", "SHARP-BILINEAR-SIMPLE")
#define fake_gettext_scanlines				pgettext("game_options", "SCANLINES")
#define fake_gettext_retro					pgettext("game_options", "RETRO")
#define fake_gettext_enhanced				pgettext("game_options", "ENHANCED")
#define fake_gettext_curvature				pgettext("game_options", "CURVATURE")
#define fake_gettext_zfast					pgettext("game_options", "ZFAST")
#define fake_gettext_flatten_glow			pgettext("game_options", "FLATTEN-GLOW")
#define fake_gettext_rgascaling				pgettext("game_options", "RGA SCALING")

#define fake_gettext_glvendor		_("VENDOR")
#define fake_gettext_glvrenderer	_("RENDERER")
#define fake_gettext_glversion		_("VERSION")
#define fake_gettext_glslversion	_("SHADERS")

#define fake_gettext_disk_internal _("INTERNAL")
#define fake_gettext_disk_external _("ANY EXTERNAL")

#define fake_gettext_resolution_max_1K  _("maximum 1920x1080")
#define fake_gettext_resolution_max_640 _("maximum 640x480")

GuiMenu::~GuiMenu()
{
	if (!mHosted)
		ViewController::menuClosed();
}

void GuiMenu::closeMenu()
{
	if (mHosted && ViewController::hasInstance())
		ViewController::get()->closeMenu();
	else
		delete this;
}

void GuiMenu::suspend()
{
	// The hosted menu is rebuilt when its context changes; settings remain owned by Window.
}

void GuiMenu::reopen(GuiMenu* menu, Window* window)
{
	if (menu == nullptr)
	{
		ViewController::get()->rebuildMenu();
		return;
	}
	delete menu;
	window->pushGui(new GuiMenu(window, false));
}

GuiMenu::GuiMenu(Window *window, bool animate, bool hosted) : GuiComponent(window), mMenu(window, _("MAIN MENU").c_str()), mHosted(hosted)
{
	setTag("statusmenu"); // (the indicators of the system show over the library only with this menu in front)
	if (!mHosted)
		ViewController::menuOpened();
	// MAIN MENU
	bool isFullUI = !UIModeController::getInstance()->isUIModeKid() && !UIModeController::getInstance()->isUIModeKiosk();

	// It is the same one in every screen: what is of one of them is in its menu of Select

#ifdef __ANDROID__
	// (the drawer of the apps does not have them: see AppsView)
	if (isFullUI)
		addEntry(_("ANDROID SETTINGS"), false, [] { AndroidBridge::run("android-am start -a android.settings.SETTINGS"); }, "iconAndroid");
#endif

	if (GameSession::isActive() && ViewController::hasInstance() && ViewController::get()->tabsEnabled() && ViewController::get()->getContextTab() != TAB_GAME)
		addEntry(_("OPEN GAME"), false, [this]
		{
			if (!mHosted) { delete this; ViewController::menuNavigated(); }
			ViewController::get()->goToTab(TAB_GAME);
		}, "iconGame");

	if (isFullUI)
	{
		addEntry(_("GAME SETTINGS"), true, [this] { openGamesSettings(); }, "iconGames");
		addEntry(_("USER INTERFACE SETTINGS"), true, [this] { openUISettings(); }, "iconUI");
		addEntry(GuiControllersSettings::getControllersSettingsLabel(), true, [window] { GuiControllersSettings::openControllersSettings(window); }, "iconControllers");
		addEntry(_("SOUND SETTINGS"), true, [this] { openSoundSettings(); }, "iconSound");

#if BATOCERA
		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::WIFI))
			addEntry(_("NETWORK SETTINGS"), true, [this] { openNetworkSettings(); }, "iconNetwork");
#else
#if defined(HAVE_NETWORKMANAGER)
		if (NetworkManager::isAvailable())
			addEntry(_("NETWORK SETTINGS"), true, [window] { window->pushGui(new GuiNetworkSettings(window)); }, "iconNetwork");
#endif

		if (!ApiSystem::getInstance()->isScriptingSupported(ApiSystem::GAMESETTINGS))
		{
			for (auto system : SystemData::sSystemVector)
			{
				if (system->isCollection() || system->getEmulators().size() == 0 || (system->getEmulators().size() == 1 && system->getEmulators().begin()->cores.size() <= 1))
					continue;

				addEntry(_("EMULATOR SETTINGS"), true, [this] { openEmulatorSettings(); }, "iconGames");
				break;
			}
		}
#endif

		addEntry(_("ACCOUNTS"), true, [window] { openAccountsSettings(window); }, "iconCloud");

		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BATOCERASTORE) || ApiSystem::getInstance()->isScriptingSupported(ApiSystem::THEMESDOWNLOADER) ||
			(ApiSystem::getInstance()->isScriptingSupported(ApiSystem::THEBEZELPROJECT) && ApiSystem::getInstance()->isScriptingSupported(ApiSystem::DECORATIONS)) ||
			ApiSystem::getInstance()->isScriptingSupported(ApiSystem::UPGRADE))
			addEntry(_("UPDATES & DOWNLOADS"), true, [this] { openUpdatesSettings(); }, "iconUpdates");

		addEntry(_("SYSTEM SETTINGS").c_str(), true, [this] { openSystemSettings(); }, "iconSystem");
	}
	else
	{
		addEntry(_("INFORMATION").c_str(), true, [this] { openSystemInformations(); }, "iconSystem");

		if (!Settings::getInstance()->getBool("ForceKiosk") && !Settings::getInstance()->getBool("ForceKid"))
			addEntry(_("UNLOCK USER INTERFACE MODE").c_str(), true, [this] { exitKidMode(); }, "iconAdvanced");
	}

#ifndef __ANDROID__ // (the home app is not left, and the power has its button in the dock)
	addEntry(_("QUIT"), !Settings::getInstance()->getBool("ShowOnlyExit") || !Settings::getInstance()->getBool("ShowExit"), [this] { openQuitMenu(); }, "iconQuit");
#endif

	addChild(&mMenu);
	if (!mHosted)
		addVersionInfo();
	setSize(mMenu.getSize());

	if (mHosted)
	{
		mMenu.setBackButton(std::make_shared<RoundButton>(mWindow, ":/menu/back.svg", [this] { closeMenu(); }));
		setSize(mMenu.getSize());
		return;
	}

	const Vector2f center((Renderer::getScreenWidth() - mSize.x()) / 2, (Renderer::getScreenHeight() - mSize.y()) / 2);
	if (animate)
		animateTo(center);
	else
		setPosition(center.x(), center.y());
}
void GuiMenu::openScraperSettings()
{
	if (!gamesReady(mWindow))
		return;

	mWindow->pushGui(new GuiScraperStart(mWindow));
}

void GuiMenu::addVersionInfo()
{
	std::string  buildDate = (Settings::getInstance()->getBool("Debug") ? std::string( "   (" + Utils::String::toUpper(PROGRAM_BUILT_STRING) + ")") : (""));

	auto theme = ThemeData::getMenuTheme();

	mVersion = std::make_shared<TextComponent>(mWindow);
	mVersion->setFont(theme->Footer.font);
	mVersion->setColor(theme->Footer.color);

	mVersion->setLineSpacing(0);

	std::string label;

	if (!ApiSystem::getInstance()->getVersion().empty())
	{
		if (ApiSystem::getInstance()->getApplicationName() == "BATOCERA")
			label = "BATOCERA.LINUX ES V" + ApiSystem::getInstance()->getVersion() + buildDate;
		else
		{
			std::string aboutInfo = ApiSystem::getInstance()->getApplicationName() + " V" + ApiSystem::getInstance()->getVersion();
			label = aboutInfo + buildDate;
		}
	}

	if (!label.empty())
	{
		mVersion->setHorizontalAlignment(ALIGN_CENTER);
		mVersion->setVerticalAlignment(ALIGN_CENTER);
		mVersion->setText(label);
		mMenu.setButtonGrid(mVersion, false, false);
	}
}

void GuiMenu::openScreensaverOptions()
{
	mWindow->pushGui(new GuiGeneralScreensaverOptions(mWindow));
}

void GuiMenu::openCollectionSystemSettings()
{
	if (!gamesReady(mWindow))
		return;

	if (ThreadedScraper::isRunning() || ThreadedHasher::isRunning())
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("THIS FUNCTION IS DISABLED WHILE THE SCRAPER IS RUNNING")));
		return;
	}

	mWindow->pushGui(new GuiCollectionSystemsOptions(mWindow));
}

void GuiMenu::addEntry(const std::string& name, bool add_arrow, const std::function<void()>& func, const std::string iconName)
{
	auto theme = ThemeData::getMenuTheme();
	std::shared_ptr<Font> font = theme->Text.font;
	unsigned int color = theme->Text.color;

	ComponentListRow row;

	MenuComponent::addMenuIcon(mWindow, row, iconName);

	auto text = std::make_shared<TextComponent>(mWindow, name, font, color);
	row.addElement(text, true);

	if (EsLocale::isRTL())
		text->setHorizontalAlignment(Alignment::ALIGN_RIGHT);

	if (add_arrow)
	{
		std::shared_ptr<ImageComponent> bracket = makeArrow(mWindow);

		if (EsLocale::isRTL())
			bracket->setFlipX(true);

		row.addElement(bracket, false);
	}

	row.makeAcceptInputHandler(func);
	mMenu.addRow(row);
}

bool GuiMenu::input(InputConfig* config, Input input)
{
	if(GuiComponent::input(config, input))
		return true;

	if((config->isMappedTo(BUTTON_BACK, input) || config->isMappedTo("start", input)) && input.value != 0)
	{
		closeMenu();
		return true;
	}

	return false;
}

std::vector<HelpPrompt> GuiMenu::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down", _("CHOOSE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));
	prompts.push_back(HelpPrompt("start", _("CLOSE"), [&] { closeMenu(); }));
	return prompts;
}

class ExitKidModeMsgBox : public GuiSettings
{
	public: ExitKidModeMsgBox(Window* window, const std::string& title, const std::string& text) : GuiSettings(window, title) { addEntry(text); }

	bool input(InputConfig* config, Input input) override
	{
		Window* window = mWindow;
		if (UIModeController::getInstance()->listen(config, input))
		{
			// window->pushGui(new GuiMsgBox(window, _("THE USER INTERFACE MODE IS NOW UNLOCKED"), _("OK")));
			return true;
		}

		return GuiComponent::input(config, input);
	}
};

void GuiMenu::exitKidMode()
{
	if (Settings::getInstance()->getString("UIMode") == "Basic")
		Settings::getInstance()->setString("UIMode", "Full");
	else
		mWindow->pushGui(new ExitKidModeMsgBox(mWindow, _("UNLOCK USER INTERFACE MODE"), _("ENTER THE CODE NOW TO UNLOCK")));
}

void GuiMenu::openSystemInformations()
{
	GuiSystemInformation::show(mWindow);
}

// What has a user and a password, or is played with others
void GuiMenu::openAccountsSettings(Window* window, bool onRomm)
{
	auto s = new GuiSettings(window, _("ACCOUNTS").c_str());

	if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::RETROACHIVEMENTS))
		s->addEntry(_("RETROACHIEVEMENTS SETTINGS"), true, [window] { window->pushGui(new GuiRetroAchievementsSettings(window)); });

	if (ApiSystem::hasLauncherSettings() && SystemData::isNetplayActivated() && ApiSystem::getInstance()->isScriptingSupported(ApiSystem::NETPLAY))
		s->addEntry(_("NETPLAY SETTINGS"), true, [window] { window->pushGui(new GuiNetPlaySettings(window)); });

#ifdef HAVE_ROMM
	// (its menu shows with it, and its games once this device is paired and synchronized)
	const bool rommEnabled = SystemConf::getInstance()->getBool(Romm::CONF_ENABLED);
	auto romm = std::make_shared<SwitchComponent>(window);
	romm->setState(rommEnabled);
	s->addWithLabel(_("ENABLE ROMM INTEGRATION"), romm, onRomm);
	romm->setOnChangedCallback([window, s, state = romm.get()]
	{
		SystemConf::getInstance()->setBool(Romm::CONF_ENABLED, state->getState());
		SystemConf::getInstance()->saveSystemConf();

		window->postToUiThread([window, s]
		{
			if (GuiRommSettings::onIntegrationToggled(window))
				return; // (the games were loaded again, which closed the menus)

			delete s;
			openAccountsSettings(window, true);
		});
	});

	if (rommEnabled)
		s->addEntry(_("ROMM"), true, [window] { GuiRommSettings::open(window); });
#endif

	window->pushGui(s);
}

void GuiMenu::openMissingBiosSettings()
{
	GuiBios::show(mWindow);
}

bool GuiMenu::gamesReady(Window* window)
{
	if (!ViewController::libraryUnavailable())
		return true;

	window->displayNotificationMessage(ViewController::libraryDeferred() ? _("THE GAMES ARE STILL BEING LOADED") : _("THERE ARE NO GAMES"));
	return false;
}

void GuiMenu::updateGameLists(Window* window, bool confirm)
{
	if (ThreadedScraper::isRunning())
	{
		window->pushGui(new GuiMsgBox(window, _("SCRAPER IS RUNNING. DO YOU WANT TO STOP IT?"),
			_("YES"), [] { ThreadedScraper::stop(); },
			_("NO"), nullptr));

		return;
	}

	if (ThreadedHasher::isRunning())
	{
		window->pushGui(new GuiMsgBox(window, _("GAME HASHING IS RUNNING. DO YOU WANT TO STOP IT?"),
			_("YES"), [] { ThreadedHasher::stop(); },
			_("NO"), nullptr));

		return;
	}

	if (!confirm)
	{
		ViewController::reloadAllGames(window, true, true);
		return;
	}

	window->pushGui(new GuiMsgBox(window, _("REALLY UPDATE GAMELISTS?"), _("YES"), [window]
		{
			Scripting::fireEvent("update-gamelists");
			ViewController::reloadAllGames(window, true, true, true);
		},
		_("NO"), nullptr));
}

void GuiMenu::openQuitMenu()
{
  GuiMenu::openQuitMenu_static(mWindow, false, false);
}

// What is quick to reach from the menus of Select: the song that plays, the screensaver, the manual and the plane
// mode. `reopen` shows the menu again when one of them changes it (the song).
void GuiMenu::addQuickAccessEntries(GuiSettings* s, Window* window, const std::function<void()>& reopen)
{
    		s->addGroup(_("QUICK ACCESS"));
            if (AudioManager::getInstance()->isSongPlaying())
            {
                std::string songName = AudioManager::getInstance()->getSongName();
                std::string currentSongPath = AudioManager::getInstance()->getCurrentSongPath();

                // The service knows the track before ES got its cover, and sends the first title some seconds after it starts
                auto musicService = MusicService::getSelected();
                bool streaming = AudioManager::getInstance()->isStreaming() && musicService != nullptr;
                if (streaming)
                {
                    songName = musicService->getTrackTitle();
                    if (songName.empty())
                        songName = musicService->getName();
                }

                if (!songName.empty())
                {
                    s->addWithDescription(_("SKIP TO THE NEXT SONG"),
                                          _("NOW PLAYING") + ": " + songName,
                                          nullptr,
                                          [s, window, streaming, musicService, reopen]()
                                          {
                                              std::string trackId = streaming ? musicService->getStatus().trackId : "";
                                              AudioManager::getInstance()->playRandomMusic(false);
                                              if (streaming)
                                                  musicService->waitForTrackChange(trackId);
                                              delete s;
                                              reopen();
                                          },
                                          "iconSound");

                    // A streamed track has no file to keep in the favorites
                    if (!AudioManager::getInstance()->isStreaming())
                    {
                        std::string favoritesFile = FavoriteMusicManager::getFavoriteMusicFilePath();
                        auto favorites = FavoriteMusicManager::loadFavoriteSongs(favoritesFile);

                        bool inFavorites = false;
                        for (const auto& fav : favorites)
                        {
                            if (fav.first == currentSongPath)
                            {
                                inFavorites = true;
                                break;
                            }
                        }

                        std::string fileNameWithoutExt = Utils::FileSystem::getFileName(currentSongPath);
                        size_t lastDot = fileNameWithoutExt.find_last_of('.');
                        if (lastDot != std::string::npos) {
                            fileNameWithoutExt = fileNameWithoutExt.substr(0, lastDot);
                        }

                        if (inFavorites)
                        {
                            s->addWithDescription(_("REMOVE CURRENT SONG FROM THE FAVORITES PLAYLIST"), "",
                                              nullptr,
                                              [s, window, currentSongPath, fileNameWithoutExt, reopen]()
                                              {
                                                      if (FavoriteMusicManager::getInstance().removeSongFromFavorites(currentSongPath, fileNameWithoutExt, window))
                                                  {
                                                      AudioManager::getInstance()->playRandomMusic(true);
                                                      delete s;
                                                      reopen();
                                                  }
                                              },
                                              "iconSound");
                        }
                        else
                        {
                            s->addWithDescription(_("SAVE CURRENT SONG TO THE FAVORITES PLAYLIST"), "",
                                              nullptr,
                                              [s, window, currentSongPath, fileNameWithoutExt, reopen]()
                                              {
                                                      if (FavoriteMusicManager::getInstance().saveSongToFavorites(currentSongPath, fileNameWithoutExt, window))
                                                  {
                                                      Settings::getInstance()->saveFile();
                                                      AudioManager::getInstance()->playRandomMusic(true);
                                                      delete s;
                                                      reopen();
                                                  }
                                              },
                                              "iconSound");
                        }
                    }
                }
            }

		s->addEntry(_("LAUNCH SCREENSAVER"), false, [s, window]
			{
				Window* w = window;
				window->postToUiThread([w]()
					{
						w->startScreenSaver();
						w->renderScreenSaver();
					});
				delete s;

			}, "iconScraper", true);

		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::ScriptId::PDFEXTRACTION) && Utils::FileSystem::exists(Paths::getUserManualPath()))
		{
			s->addEntry(_("VIEW USER MANUAL"), false, [s, window]
				{
					GuiImageViewer::showPdf(window, Paths::getUserManualPath());
					delete s;
				}, "iconManual");
		}

		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::WRITEPLANEMODE))
		{
			if (ApiSystem::getInstance()->isPlaneMode())
			{
				s->addEntry(_("DISABLE PLANE MODE"), false, [window, s]
					{
						ApiSystem::getInstance()->setPlaneMode(false);
						delete s;
					}, "iconPlanemode");
			}
			else
			{
				s->addEntry(_("ENABLE PLANE MODE"), false, [window, s]
					{
						ApiSystem::getInstance()->setPlaneMode(true);
						delete s;
					}, "iconPlanemode");
			}
		}

	// the lists of games are read again from the folders, and every view (Home, the library, the apps) is made again
	s->addEntry(_("UPDATE GAMELISTS"), false, [window] { updateGameLists(window); });
}

void GuiMenu::openQuitMenu_static(Window *window, bool quickAccessMenu, bool animate, bool withQuit)
{
	if (!quickAccessMenu && Settings::getInstance()->getBool("ShowOnlyExit") && Settings::getInstance()->getBool("ShowExit"))
	{
		window->pushGui(new GuiMsgBox(window, _("REALLY QUIT?"),
			_("YES"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::QUIT); },
			_("NO"), nullptr));
		return;
	}

	auto s = new GuiSettings(window, (quickAccessMenu ? _("QUICK ACCESS") : _("QUIT")).c_str(), "", nullptr, true);
	s->setCloseButton("select");
	if (quickAccessMenu)
		s->setTag("statusmenu");


	if (quickAccessMenu)
		addQuickAccessEntries(s, window, [window, withQuit] { openQuitMenu_static(window, true, false, withQuit); });

	if (withQuit)
	{
		if (quickAccessMenu)
			s->addGroup(_("QUIT"));

		s->addEntry(_("RESTART SYSTEM"), false, [window] {
			window->pushGui(new GuiMsgBox(window, _("REALLY RESTART?"),
				_("YES"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::REBOOT); },
				_("NO"), nullptr));
		}, "iconRestart");

		if (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::SUSPEND))
		{
			s->addEntry(_("SUSPEND SYSTEM"), false, [window, s] {
				window->pushGui(new GuiMsgBox(window, _("REALLY SUSPEND ?"),
					_("YES"), [s] { s->close(); ApiSystem::getInstance()->suspend(); },
					_("NO"), nullptr));
			}, "iconFastShutdown");
		}

		s->addEntry(_("SHUTDOWN SYSTEM"), false, [window] {
			window->pushGui(new GuiMsgBox(window, _("REALLY SHUTDOWN?"),
				_("YES"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::SHUTDOWN); },
				_("NO"), nullptr));
		}, "iconShutdown");

		s->addWithDescription(_("FAST SHUTDOWN SYSTEM"),_("Shutdown without saving metadata."), nullptr, [window] {
			window->pushGui(new GuiMsgBox(window, _("REALLY SHUTDOWN WITHOUT SAVING METADATA?"),
				_("YES"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::FAST_SHUTDOWN); },
				_("NO"), nullptr));
		}, "iconFastShutdown");

		if (Settings::getInstance()->getBool("ShowExit"))
		{
			s->addEntry(_("QUIT EMULATIONSTATION"), false, [window] {
				window->pushGui(new GuiMsgBox(window, _("REALLY QUIT?"),
					_("YES"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::QUIT); },
					_("NO"), nullptr));
			}, "iconQuit");
		}
	}

	if (quickAccessMenu && animate)
		s->getMenu().animateTo(Vector2f((Renderer::getScreenWidth() - s->getMenu().getSize().x()) / 2, (Renderer::getScreenHeight() - s->getMenu().getSize().y()) / 2));
	else if (quickAccessMenu)
		s->getMenu().setPosition((Renderer::getScreenWidth() - s->getMenu().getSize().x()) / 2, (Renderer::getScreenHeight() - s->getMenu().getSize().y()) / 2);

	window->pushGui(s);
}

void GuiMenu::editKeyboardMappings(Window *window, IKeyboardMapContainer* mapping, bool editable)
{
	window->pushGui(new GuiKeyMappingEditor(window, mapping, editable));
}

bool GuiMenu::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	if (pResult) pResult->push_back(this); // Always return this as it's a fake fullscreen, so we always have click events
	GuiComponent::hitTest(x, y, parentTransform, pResult);
	return true;
}

bool GuiMenu::onMouseClick(int button, bool pressed, int x, int y)
{
	if (pressed && button == 1 && !mMenu.isMouseOver())
	{
		closeMenu();
		return true;
	}

	return (button == 1);
}

// (the menus of Start and Select show the indicators of the system over the library)
void GuiMenu::render(const Transform4x4f& parentTrans)
{
	GuiComponent::render(parentTrans);

	if (!mHosted && getTag() == "statusmenu" && ViewController::hasInstance())
		ViewController::get()->renderStatusBar(parentTrans);
}
