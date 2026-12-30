project("emulationstation")

# Without OpenSSL there is no HTTPS: the phone configuration page reports itself as unavailable.
if(NO_OPENSSL)
	set(MOBILE_CONFIG_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/services/MobileConfigServerStub.cpp)
else()
	set(MOBILE_CONFIG_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/src/services/MobileConfigServer.cpp)
endif()


if(WIN32)

	option(INJECT_VERSION "Inject Version" OFF)

	if(INJECT_VERSION)
	
		# Main version number
		set(VERSION_MAJOR 42)
	
		# Create version.h at configure/build time
		string(TIMESTAMP BUILD_YEAR   "%Y")
		string(TIMESTAMP BUILD_MONTH  "%m")
		string(TIMESTAMP BUILD_DAY    "%d")
		string(TIMESTAMP BUILD_HOUR   "%H")
		string(TIMESTAMP BUILD_MINUTE "%M")

		# Format into your desired scheme		
		set(VERSION_DATE   "${BUILD_MONTH}${BUILD_DAY}") # e.g. 1004
		set(VERSION_TIME   "${BUILD_HOUR}${BUILD_MINUTE}") # e.g. 2041

		configure_file(
			${CMAKE_CURRENT_SOURCE_DIR}/EmulationStation.h.in
			${CMAKE_CURRENT_SOURCE_DIR}/src/EmulationStation.h
			@ONLY
		)
	endif()
endif()

set(ES_HEADERS	
    ${CMAKE_CURRENT_SOURCE_DIR}/src/EmulationStation.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/FileData.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/GameSession.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/TaskView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/TaskProcess.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/TaskTerminal.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/SystemUpdate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/EmulatorUpdate.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/TaskApp.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/FileTag.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/FileSorts.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/MetaData.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/PlatformId.h    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemData.h    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemLoader.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Library.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemInfo.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Gamelist.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/Genres.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/FileFilterIndex.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemScreenSaver.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/CollectionSystemManager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/NetworkThread.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/ContentInstaller.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ThreadedScraper.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/ThreadedHasher.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/ThreadedBluetooth.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/SystemRandomPlaylist.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/LangParser.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/KeyboardMapping.h	
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/HttpServerThread.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/MobileConfigServer.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/MobileConfigSchema.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/HttpApi.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/httplib.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/RetroAchievements.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/SaveState.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/SaveStateRepository.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SaveStateConfigFile.h    
	${CMAKE_CURRENT_SOURCE_DIR}/src/CustomFeatures.h

    # GuiComponents    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/PageHeader.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/PageMessage.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/PictureRow.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/RoundButton.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/ScraperSearchComponent.h    

    # Guis    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMetaDataEd.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGameScraper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGameOptions.h    
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGamelistOptions.h    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGeneralScreensaverOptions.h 
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMenu.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSettings.h    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGridPicker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSteamGridDbPicker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiTileArtPicker.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSideMenu.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiCalendar.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiClock.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiDetectDevice.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiPlayers.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInputConfig.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiScraperStart.h		
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiHashStart.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGamelistFilter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiCollectionSystemsOptions.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBackupStart.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInstallStart.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiUpdate.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiUpdate.cpp # batocera    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBackup.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBackup.cpp # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInstall.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInstallInternal.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInstall.cpp # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiLoading.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiDownloader.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiThemeInstaller.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBezelInstaller.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetPlay.h # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetPlaySettings.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRetroAchievements.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRetroAchievementsSettings.h	
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommSettings.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommPairing.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMusicServicePairing.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommDownload.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommSaves.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommConfig.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommClient.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommAuth.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommPlatforms.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommCatalog.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommCollections.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommBios.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommPlaySessions.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommSaveLayout.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommSaves.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommMedia.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommWork.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommCache.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommMediaCache.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommSync.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommDownloader.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSystemInformation.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBluetoothDevices.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBluetoothPair.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBluetoothDeviceOptions.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiWifi.h # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiImageViewer.h # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBatoceraStore.h # batocera	
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBios.h # batocera	
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiControllersSettings.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiControllerWait.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiDisplayTrial.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSystemSetup.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiWelcome.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiKeyboardtopads.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiKeyMappingEditor.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiKeyboardLayout.h	
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiAchievementsPage.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMobileConfig.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSaveState.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiFileBrowser.h	
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiFavoriteMusicSelector.h	

    # Scrapers
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/Scraper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/GamesDBJSONScraper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/GamesDBJSONScraperResources.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ArcadeDBJSONScraper.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/HfsDBScraper.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/IGDBScraper.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/TokenScraper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ScreenScraper.h    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/SteamGridDBApi.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/SteamGridDBScraper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/LibretroThumbnailsApi.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/LibretroThumbnailsScraper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ScrapePlan.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ManualScrape.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/TileArtScrape.h

    # Views
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/BasicGameListView.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/CarouselGameListView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/DetailedGameListView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/IGameListView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/ISimpleGameListView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/GridGameListView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/VideoGameListView.h
	${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/DetailedContainer.h	
	${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/GameNameFormatter.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeLayout.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/GameView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/StatusBar.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/GalleryView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/AppsView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/PageView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/ScrollPage.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/StatsView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/Wallpaper.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/WallpaperPatterns.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeViewShared.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/MainTabs.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/SystemView.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/ViewController.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/UIModeController.h

    # Animations
    ${CMAKE_CURRENT_SOURCE_DIR}/src/animations/LaunchAnimation.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/animations/MoveCameraAnimation.h

    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApiSystem.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/AudioSetup.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ZaparooSupport.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/LibretroRatio.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Win32ApiSystem.h # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/BluezApiSystem.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/BluezBluetooth.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetworkSettings.h
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetworkWifi.h
)

set(ES_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/FileData.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/GameSession.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/TaskView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/TaskProcess.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/TaskTerminal.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/SystemUpdate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/EmulatorUpdate.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/TaskApp.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/FileTag.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/FileSorts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/MetaData.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/PlatformId.cpp    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemData.cpp    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemLoader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Library.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemInfo.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/Gamelist.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/Genres.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/FileFilterIndex.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SystemScreenSaver.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/CollectionSystemManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/NetworkThread.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/ContentInstaller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ThreadedScraper.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/ThreadedHasher.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/ThreadedBluetooth.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/SystemRandomPlaylist.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/LangParser.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/KeyboardMapping.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/HttpServerThread.cpp	
	${MOBILE_CONFIG_SOURCE}
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/MobileConfigSchema.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/MobileConfigPages.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/services/HttpApi.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/RetroAchievements.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/SaveState.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/SaveStateRepository.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/SaveStateConfigFile.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/CustomFeatures.cpp	

    # GuiComponents    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/PageHeader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/PageMessage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/PictureRow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/RoundButton.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/components/ScraperSearchComponent.cpp	

    # Guis    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMetaDataEd.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGameScraper.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGameOptions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGamelistOptions.cpp    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGeneralScreensaverOptions.cpp    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMenu.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMenuGames.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMenuNetwork.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMenuSound.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMenuSystem.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMenuUI.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSettings.cpp    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGridPicker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSteamGridDbPicker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiTileArtPicker.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSideMenu.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiCalendar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiClock.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiDetectDevice.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiPlayers.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInputConfig.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiScraperStart.cpp		
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiHashStart.cpp	
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiGamelistFilter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiCollectionSystemsOptions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBackupStart.cpp # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInstallStart.cpp # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInstallInternal.cpp # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiUpdate.cpp # batocera    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBackup.cpp # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiInstall.cpp # batocera    
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiDownloader.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiThemeInstaller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBezelInstaller.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetPlay.cpp # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetPlaySettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRetroAchievements.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRetroAchievementsSettings.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommSettings.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/RomsFolder.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/SystemPicker.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommPairing.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMusicServicePairing.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommDownload.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiRommSaves.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommConfig.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommClient.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommAuth.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommPlatforms.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommPlatformsData.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommCatalog.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommCollections.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommBios.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommPlaySessions.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommSaveLayout.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommSaves.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommMedia.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommWork.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommCache.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommMediaCache.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommSync.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommDownloader.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSystemInformation.cpp	
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBluetoothDevices.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBluetoothPair.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBluetoothDeviceOptions.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiWifi.cpp # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiImageViewer.cpp # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBatoceraStore.cpp # batocera	
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiBios.cpp # batocera	
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiControllersSettings.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiControllerWait.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiDisplayTrial.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSystemSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiWelcome.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiKeyboardtopads.cpp # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiKeyMappingEditor.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiKeyboardLayout.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiAchievementsPage.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiMobileConfig.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/../external/qrcodegen/qrcodegen.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiSaveState.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiFileBrowser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiFavoriteMusicSelector.cpp

    # Scrapers
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/Scraper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/GamesDBJSONScraper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/GamesDBJSONScraperResources.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ArcadeDBJSONScraper.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/HfsDBScraper.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/IGDBScraper.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/TokenScraper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ScreenScraper.cpp	
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/SteamGridDBApi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/SteamGridDBScraper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/LibretroThumbnailsApi.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/LibretroThumbnailsScraper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ScrapePlan.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/ManualScrape.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/scrapers/TileArtScrape.cpp

    # Views
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/BasicGameListView.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/CarouselGameListView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/DetailedGameListView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/IGameListView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/ISimpleGameListView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/GridGameListView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/VideoGameListView.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/DetailedContainer.cpp	
	${CMAKE_CURRENT_SOURCE_DIR}/src/views/gamelist/GameNameFormatter.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeLayout.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/GameView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/StatusBar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/GalleryView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/AppsView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/MenuView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/PageView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/ScrollPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/StatsView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/Wallpaper.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/WallpaperPatterns.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeViewEdit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeViewInput.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeViewMenus.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeViewPalette.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeViewRender.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/HomeViewWidgets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/MainTabs.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/SystemView.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/views/ViewController.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/views/UIModeController.cpp

    ${CMAKE_CURRENT_SOURCE_DIR}/src/ApiSystem.cpp # batocera
    ${CMAKE_CURRENT_SOURCE_DIR}/src/AudioSetup.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ZaparooSupport.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/LibretroRatio.cpp # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/Win32ApiSystem.cpp # batocera
	${CMAKE_CURRENT_SOURCE_DIR}/src/BluezApiSystem.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/BluezBluetooth.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetworkSettings.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiNetworkWifi.cpp
)

#-------------------------------------------------------------------------------
# define OS specific sources and headers
if(MSVC)
    LIST(APPEND ES_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/src/EmulationStation.rc
    )
endif()

# Keep Directory structure in Visual Studio
if(MSVC)
	file(
		 GLOB_RECURSE source_list RELATIVE
		 "${CMAKE_CURRENT_SOURCE_DIR}"
		 *.cpp *.c
		)
	foreach(source IN LISTS source_list)
		get_filename_component(source_path "${source}" PATH)
		string(REPLACE "/" "\\" source_path_msvc "${source_path}")
		string(REPLACE "src" "" source_path_final "${source_path_msvc}")
		source_group("${source_path_final}" FILES "${source}")
	endforeach()  	
endif()

#-------------------------------------------------------------------------------
# define target
include_directories(${COMMON_INCLUDE_DIRS} ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(NO_ROMM)
	# The rest of the code asks it for things all over the place: a stand-in answers that there is nothing
	list(FILTER ES_SOURCES EXCLUDE REGEX "/(romm/|guis/GuiRomm)")
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/romm/RommStub.cpp)
endif()

if(ANDROID)
	# The installed apps, as the "apps" system
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/AndroidApps.cpp)

	# The emulators of Android, started with an intent (config/emulators.xml)
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/AndroidEmulators.cpp)

	# The consoles and the emulators, as the files of the configuration say (config/systems.xml,
	# config/emulators.xml and the drop-ins of their .d folders): it is what the list of systems is made
	# from on Android
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/systems/SystemsConfig.cpp)
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/systems/SystemsConfigFiles.cpp)

	# The ones of stock, compiled in: they are the default (they are not written on the device, the drop-ins go
	# over them). ../config is the source of truth, and it is not read from the APK: a file that is deleted in
	# the device cannot lose them.
	set(RS_STOCK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../config)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
		${RS_STOCK_DIR}/systems.xml
		${RS_STOCK_DIR}/emulators.xml)
	file(READ ${RS_STOCK_DIR}/systems.xml RS_STOCK_SYSTEMS)
	file(READ ${RS_STOCK_DIR}/emulators.xml RS_STOCK_EMULATORS)
	foreach(stock in ITEMS RS_STOCK_SYSTEMS RS_STOCK_EMULATORS)
		string(FIND "${${stock}}" "@" at)
		if (NOT at EQUAL -1)
			message(FATAL_ERROR "config/: no @ in the files of the consoles (they are compiled in with configure_file, which takes it for a variable)")
		endif()
	endforeach()
	configure_file(
		${CMAKE_CURRENT_SOURCE_DIR}/src/systems/StockConfig.h.in
		${CMAKE_CURRENT_BINARY_DIR}/StockConfig.h
		@ONLY)
	include_directories(${CMAKE_CURRENT_BINARY_DIR})

	# What the user has to give the app
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiAndroidSetup.cpp)

	# The consoles and the emulators of the files of the configuration, to add, change and take out
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/guis/GuiConsolesAndEmulators.cpp)

	# There are no programs to run in the task screen, but apps to install
	list(FILTER ES_SOURCES EXCLUDE REGEX "/tasks/Task(App|Process).cpp")
	list(APPEND ES_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/tasks/TaskProcessAndroid.cpp)

	# The machine is not set from here
	list(FILTER ES_SOURCES EXCLUDE REGEX "/guis/GuiSystemSetup.cpp")

	# The system has its own screensavers
	list(FILTER ES_SOURCES EXCLUDE REGEX "/(SystemScreenSaver|guis/GuiGeneralScreensaverOptions).cpp")

	# SDL's Java side loads "main" and calls SDL_main in it
	add_library(emulationstation SHARED ${ES_SOURCES} ${ES_HEADERS})
	set_target_properties(emulationstation PROPERTIES OUTPUT_NAME main)
else()
	add_executable(emulationstation ${ES_SOURCES} ${ES_HEADERS})
endif()
target_link_libraries(emulationstation ${COMMON_LIBRARIES} es-core)

# special properties for Windows builds
if(MSVC)
    # Always compile with the "WINDOWS" subsystem to avoid console window flashing at startup
    # when --debug is not set (see es-core/src/main.cpp for explanation).
    # The console will still be shown if launched with --debug.
    # Note that up to CMake 2.8.10 this feature is broken: http://public.kitware.com/Bug/view.php?id=12566
    set_target_properties(emulationstation PROPERTIES LINK_FLAGS_DEBUG "/SUBSYSTEM:WINDOWS")
    set_target_properties(emulationstation PROPERTIES LINK_FLAGS_RELWITHDEBINFO "/SUBSYSTEM:WINDOWS")
    set_target_properties(emulationstation PROPERTIES LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS")
    set_target_properties(emulationstation PROPERTIES LINK_FLAGS_MINSIZEREL "/SUBSYSTEM:WINDOWS")
endif()


#-------------------------------------------------------------------------------
# set up CPack install stuff so `make install` does something useful

if(NOT ANDROID)
install(TARGETS emulationstation
    RUNTIME
    DESTINATION bin)
endif()

INCLUDE(InstallRequiredSystemLibraries)

SET(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A flexible graphical emulator front-end")
SET(CPACK_PACKAGE_DESCRIPTION "EmulationStation is a flexible, graphical front-end designed for keyboardless navigation of your multi-platform retro game collection.")

SET(CPACK_RESOURCE_FILE LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE.md")
SET(CPACK_RESOURCE_FILE README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")

SET(CPACK_DEBIAN_PACKAGE_MAINTAINER "Alec Lofquist <allofquist@yahoo.com>")
SET(CPACK_DEBIAN_PACKAGE_SECTION "misc")
SET(CPACK_DEBIAN_PACKAGE_PRIORITY "extra")
SET(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6, libsdl2-2.0-0, libsdl2-mixer-2.0-0, libfreeimage3, libfreetype6, libcurl3, libasound2")
SET(CPACK_DEBIAN_PACKAGE_BUILDS_DEPENDS "debhelper (>= 8.0.0), cmake, g++ (>= 4.8), libsdl2-dev, libsdl2-mixer-dev, libfreeimage-dev, libfreetype6-dev, libcurl4-openssl-dev, libasound2-dev, libgl1-mesa-dev, rapidjson-dev, libgl1-mesa-dev")

SET(CPACK_PACKAGE_VENDOR "emulationstation.org")
SET(CPACK_PACKAGE_VERSION "2.0.0~rc1")
SET(CPACK_PACKAGE_VERSION_MAJOR "2")
SET(CPACK_PACKAGE_VERSION_MINOR "0")
SET(CPACK_PACKAGE_VERSION_PATCH "0")
SET(CPACK_PACKAGE_INSTALL_DIRECTORY "emulationstation_${CMAKE_PACKAGE_VERSION}")
SET(CPACK_PACKAGE_EXECUTABLES "emulationstation" "emulationstation")

SET(CPACK_GENERATOR "TGZ;DEB")

INCLUDE(CPack)
