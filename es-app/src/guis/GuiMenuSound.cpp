#include "guis/GuiMenu.h"
#include "GameSession.h"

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
#include "tasks/SystemUpdate.h"
#include <memory>
#include <sstream>
#include <cstdio>
#endif

#if WIN32
#include "Win32ApiSystem.h"
#endif


void GuiMenu::openSoundSettings()
{
	auto s = new GuiSettings(mWindow, _("SOUND SETTINGS").c_str());

	if (VolumeControl::getInstance()->isAvailable())
	{
		s->addGroup(_("VOLUME"));

		// volume
		auto volume = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
		volume->setValue((float)VolumeControl::getInstance()->getVolume());
		volume->setOnValueChanged([](const float &newVal) { VolumeControl::getInstance()->setVolume((int)Math::round(newVal)); });
		s->addWithLabel(_("SYSTEM VOLUME"), volume);
		s->addSaveFunc([this, volume]
		{
			VolumeControl::getInstance()->setVolume((int)Math::round(volume->getValue()));
#if !WIN32
			SystemConf::getInstance()->set("audio.volume", std::to_string((int)round(volume->getValue())));
#endif
		});


		// Music Volume
		auto musicVolume = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
		musicVolume->setValue(Settings::getInstance()->getInt("MusicVolume"));
		musicVolume->setOnValueChanged([](const float &newVal) { Settings::getInstance()->setInt("MusicVolume", (int)round(newVal)); });
		s->addWithLabel(_("MUSIC VOLUME"), musicVolume);

		s->addSwitch(_("SHOW OVERLAY WHEN VOLUME CHANGES"), "VolumePopup", true);
	}

	addAudioSettings(s);

	s->addGroup(_("MUSIC"));

	s->addSwitch(_("FRONTEND MUSIC"), "audio.bgmusic", true, []
	{
		if (Settings::getInstance()->getBool("audio.bgmusic"))
			ViewController::playMusic(true);
		else
			AudioManager::getInstance()->stopMusic();
	});

	auto musicServices = MusicService::getAvailable();
	if (!musicServices.empty())
	{
		Window* window = mWindow;

		std::vector<std::pair<std::string, std::string>> sources = { { _("LOCAL FILES"), "" } };
		for (auto service : musicServices)
			sources.push_back(std::make_pair(service->getName(), service->getId()));

		// Applied as soon as it changes, not when the menu closes
		auto source = s->addOptionList(_("MUSIC SOURCE"), sources, "audio.source", true, nullptr);
		source->setSelectedChangedCallback([window](const std::string& id)
		{
			if (Settings::getInstance()->getString("audio.source") == id)
				return;

			Settings::getInstance()->setString("audio.source", id);
			Settings::getInstance()->saveFile();
			AudioManager::getInstance()->changeSource();

			auto selected = MusicService::getSelected();
			if (selected != nullptr && selected->getLoginType() == MusicService::LoginType::CODE && !selected->isLinked())
				window->pushGui(new GuiMusicServicePairing(window, selected, nullptr));
		});

		for (auto service : musicServices)
			s->addEntry(Utils::String::toUpper(service->getName()), true, [window, service] { openMusicServiceSettings(window, service); });
	}

	s->addSwitch(_("DISPLAY SONG TITLES"), "audio.display_titles", true);

	// how long to display the song titles?
	auto titles_time = std::make_shared<SliderComponent>(mWindow, 2.f, 120.f, 2.f, "s");
	titles_time->setValue(Settings::getInstance()->getInt("audio.display_titles_time"));
	s->addWithLabel(_("SONG TITLE DISPLAY DURATION"), titles_time);
	s->addSaveFunc([titles_time] {
		Settings::getInstance()->setInt("audio.display_titles_time", (int)Math::round(titles_time->getValue()));
	});

	s->addSwitch(_("ONLY PLAY SYSTEM-SPECIFIC MUSIC FOLDER"), "audio.persystem", true, [] { ViewController::playMusic(true); } );
	s->addSwitch(_("PLAY SYSTEM-SPECIFIC MUSIC"), "audio.thememusics", true, [] { ViewController::playMusic(true); });
	s->addSwitch(_("LOWER MUSIC WHEN PLAYING VIDEO"), "VideoLowersMusic", true);


    auto favoriteSwitch = std::make_shared<SwitchComponent>(mWindow);
    std::string favoritesFile = FavoriteMusicManager::getFavoriteMusicFilePath();
    bool hasFavorites = false;
    if (Utils::FileSystem::exists(favoritesFile))
    {
        auto favorites = FavoriteMusicManager::loadFavoriteSongs(favoritesFile);
        hasFavorites = !favorites.empty();
    }
    bool shouldUseFavorites = Settings::getInstance()->getBool("audio.useFavoriteMusic") && hasFavorites;
    if (Settings::getInstance()->getBool("audio.useFavoriteMusic") && !hasFavorites)
    {
        Settings::getInstance()->setBool("audio.useFavoriteMusic", false);
        Settings::getInstance()->saveFile();
    }
    favoriteSwitch->setState(shouldUseFavorites);
    s->addWithDescription(_("PLAY ONLY SONGS FROM YOUR FAVORITES PLAYLIST"), "", favoriteSwitch, nullptr);
    s->addSaveFunc([favoriteSwitch, hasFavorites]()
    {
        bool useFavorite = favoriteSwitch->getState();
        if (useFavorite && !hasFavorites)
        {
            useFavorite = false;
        }
        Settings::getInstance()->setBool("audio.useFavoriteMusic", useFavorite);
        Settings::getInstance()->saveFile();
        AudioManager::getInstance()->playRandomMusic(useFavorite);
    });

    s->addEntry(_("SELECTION OF FAVORITE SONGS"), true, [this] {
        GuiFavoriteMusicSelector::openSelectFavoriteSongs(mWindow, false, true);
    });

	s->addGroup(_("SOUNDS"));

	s->addSwitch(_("ENABLE NAVIGATION SOUNDS"), "EnableSounds", true, []
	{
		if (Settings::getInstance()->getBool("EnableSounds") && PowerSaver::getMode() == PowerSaver::INSTANT)
		{
			Settings::getInstance()->setPowerSaverMode("default");
			PowerSaver::init();
		}
	});

	s->addSwitch(_("ENABLE VIDEO PREVIEW AUDIO"), "VideoAudio", true);

	mWindow->pushGui(s);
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

void GuiMenu::openMusicServiceSettings(Window* window, MusicService* service)
{
	service->refresh();

	// Nothing to link : the playlists come from the service, start it if it isn't the music source
	bool needsAccount = service->getLoginType() != MusicService::LoginType::NONE;
	if (!needsAccount && !service->isLinked())
		service->startService();

	auto s = new GuiSettings(window, Utils::String::toUpper(service->getName()));
	if (needsAccount)
		s->addGroup(_("ACCOUNT"));

	if (!service->isLinked())
	{
		if (service->getLoginType() == MusicService::LoginType::CODE)
		{
			s->addEntry(_("LINK ACCOUNT"), true, [window, s, service]
			{
				window->pushGui(new GuiMusicServicePairing(window, service, [window, s, service](bool linked)
				{
					if (!linked)
						return;

					delete s;
					openMusicServiceSettings(window, service);
				}));
			});
		}
		else
			s->addWithDescription(_("THE SERVICE DID NOT ANSWER"), "", nullptr, nullptr);

		window->pushGui(s);
		return;
	}

	if (needsAccount)
	{
		s->addWithDescription(_("LINKED AS"), service->getAccount(), nullptr, nullptr);
		s->addEntry(_("UNLINK ACCOUNT"), false, [window, s, service]
		{
			window->pushGui(new GuiMsgBox(window, _("UNLINK THIS ACCOUNT?"), _("YES"), [window, s, service]
			{
				bool active = MusicService::getSelected() == service;
				if (active)
					AudioManager::getInstance()->stopMusic(false);

				service->logout();

				if (active)
					AudioManager::getInstance()->playRandomMusic();

				delete s;
				openMusicServiceSettings(window, service);
			}, _("NO"), nullptr));
		});
	}

	s->addGroup(_("PLAYBACK"));

	std::string playlistSetting = "audio." + service->getId() + ".playlist";

	std::vector<std::pair<std::string, std::string>> playlists = { { _("NONE"), "" } };
	for (auto playlist : service->getPlaylists())
		playlists.push_back(std::make_pair(playlist.name, playlist.id));

	auto playlist = s->addOptionList(_("PLAYLIST"), playlists, playlistSetting, true, nullptr);
	playlist->setSelectedChangedCallback([service, playlistSetting](const std::string& id)
	{
		if (Settings::getInstance()->getString(playlistSetting) == id)
			return;

		Settings::getInstance()->setString(playlistSetting, id);
		Settings::getInstance()->saveFile();
		if (MusicService::getSelected() == service && Settings::BackgroundMusic())
			service->play(id);
	});

	if (MusicService::getSelected() == service && AudioManager::getInstance()->isStreaming())
		s->addEntry(_("NEXT TRACK"), false, [service] { service->next(); });

	window->pushGui(s);
}
