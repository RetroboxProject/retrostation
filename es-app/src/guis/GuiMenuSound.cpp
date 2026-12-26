#include "guis/GuiMenu.h"
#include "GameSession.h"

#include "components/OptionListComponent.h"
#include "components/SliderComponent.h"
#include "components/SwitchComponent.h"
#include "guis/GuiCollectionSystemsOptions.h"
#include "guis/GuiDetectDevice.h"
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
#include "AudioSetup.h"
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

	s->addGroup(_("VOLUME"));
	if (!ApiSystem::getInstance()->hasConsoleSettings()) // (they are in the ones of the system)
		addSystemSoundSettings(s, false);

	if (VolumeControl::getInstance()->isAvailable())
	{
		// Music Volume
		auto musicVolume = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
		musicVolume->setValue(Settings::getInstance()->getInt("MusicVolume"));
		musicVolume->setOnValueChanged([](const float &newVal) { Settings::getInstance()->setInt("MusicVolume", (int)round(newVal)); });
		s->addWithLabel(_("MUSIC VOLUME"), musicVolume);

		s->addSwitch(_("SHOW OVERLAY WHEN VOLUME CHANGES"), "VolumePopup", true);
	}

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

// The volume of the system, and where it sounds
void GuiMenu::addSystemSoundSettings(GuiSettings* s, bool icons)
{
	std::shared_ptr<SliderComponent> volume;
	if (VolumeControl::getInstance()->isAvailable())
	{
		volume = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
		volume->setValue((float)VolumeControl::getInstance()->getVolume());
		volume->setOnValueChanged([](const float &newVal) { VolumeControl::getInstance()->setVolume((int)Math::round(newVal)); });
		s->addWithLabel(_("SYSTEM VOLUME"), volume, false, nullptr, icons ? ":/icons/volume-up-fill.svg" : "");
		s->addSaveFunc([volume]
		{
			VolumeControl::getInstance()->setVolume((int)Math::round(volume->getValue()));
#if !WIN32
			SystemConf::getInstance()->set("audio.volume", std::to_string((int)round(volume->getValue())));
#endif
		});
	}

	const AudioSetup setup = AudioSetup::read();
	if (setup.outputs.empty())
		return;

	typedef OptionListComponent<std::string> List;
	auto fillOutputs = [](List* list, const AudioSetup& now)
	{
		for (const auto& output : now.outputs)
			list->add(output.second, output.first, output.first == now.output, false);
	};
	auto fillProfiles = [](List* list, const AudioSetup& now)
	{
		for (const auto& profile : now.profiles)
			list->add(profile.second, profile.first, profile.first == now.profile, false);
		if (now.profiles.empty())
			list->add(_("NONE"), "", true);
	};
	auto fillInputs = [](List* list, const AudioSetup& now)
	{
		for (const auto& input : now.inputs)
			list->add(input.second, input.first, input.first == now.input, false);
		if (now.inputs.empty())
			list->add(_("NONE"), "", true);
	};

	auto outputs = std::make_shared<List>(mWindow, _("AUDIO OUTPUT"), false);
	fillOutputs(outputs.get(), setup);
	s->addWithLabel(_("AUDIO OUTPUT"), outputs, false, nullptr, icons ? ":/icons/speaker-2-fill.svg" : "");

	auto profiles = std::make_shared<List>(mWindow, _("AUDIO PROFILE"), false);
	fillProfiles(profiles.get(), setup);
	s->addWithDescription(_("AUDIO PROFILE"), _("Available options can change depending on current audio output."), profiles, nullptr, icons ? ":/icons/equalizer-fill.svg" : "", false, true);

	std::shared_ptr<List> inputs;
	std::function<void(const AudioSetup&)> showInput;
	if (setup.canRecord())
	{
		inputs = std::make_shared<List>(mWindow, _("MICROPHONE"), false);
		fillInputs(inputs.get(), setup);
		s->addWithLabel(_("MICROPHONE"), inputs, false, nullptr, icons ? ":/icons/mic-fill.svg" : "");

		auto level = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
		auto shown = std::make_shared<float>();
		showInput = [level = level.get(), shown](const AudioSetup& now)
		{
			level->setValue((float)now.inputVolume);
			*shown = level->getValue();
		};
		showInput(setup);
		s->addWithLabel(_("MICROPHONE VOLUME"), level, false, nullptr, icons ? ":/icons/volume-up-fill.svg" : "");
		s->addSaveFunc([level, shown, inputs]
		{
			if (level->getValue() != *shown && !inputs->getSelected().empty())
				AudioSetup::setInputVolume(inputs->getSelected(), (int)Math::round(level->getValue()));
		});
	}

	// They change at once, and with one of them what there is in the others (all of them are of this menu, and go with it)
	auto changed = [volume = volume.get(), outputs = outputs.get(), profiles = profiles.get(), inputs = inputs.get(), fillOutputs, fillProfiles, fillInputs, showInput]
	{
		VolumeControl::getInstance()->deinit(); // (it is the one of the output)
		VolumeControl::getInstance()->init();
		Sound::get(":/checksound.ogg")->play();

		auto read = []
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(300)); // (the server takes a moment to have the outputs of a profile)
			return AudioSetup::read();
		};
		outputs->populateAsync<AudioSetup>(read, [fillOutputs, volume](List* list, const AudioSetup& now)
		{
			fillOutputs(list, now);
			if (volume != nullptr)
				volume->setValue((float)VolumeControl::getInstance()->getVolume());
		});
		profiles->populateAsync<AudioSetup>(read, fillProfiles);
		if (inputs != nullptr)
			inputs->populateAsync<AudioSetup>(read, [fillInputs, showInput](List* list, const AudioSetup& now) { fillInputs(list, now); showInput(now); });
	};
	outputs->setSelectedChangedCallback([changed](const std::string& name) { AudioSetup::setOutput(name); changed(); });
	profiles->setSelectedChangedCallback([changed](const std::string& name) { AudioSetup::read().setProfile(name); changed(); });
	if (inputs != nullptr)
		inputs->setSelectedChangedCallback([showInput](const std::string& name) { AudioSetup::setInput(name); showInput(AudioSetup::read()); });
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
			window->pushGui(new GuiMsgBox(window, _("Unlink this account?"), _("YES"), [window, s, service]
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
