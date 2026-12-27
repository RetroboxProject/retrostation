#include "GameSession.h"
#include "GuiGameOptions.h"
#include "views/HomeView.h"
#include "guis/GuiRommDownload.h"
#include "romm/RommDownloader.h"
#include "guis/GuiGamelistFilter.h"
#include "scrapers/Scraper.h"
#include "views/gamelist/IGameListView.h"
#include "views/UIModeController.h"
#include "views/ViewController.h"
#include "components/SwitchComponent.h"
#include "CollectionSystemManager.h"
#include "FileFilterIndex.h"
#include "FileSorts.h"
#include "GuiMetaDataEd.h"
#include "SystemData.h"
#include "Gamelist.h"
#include "LocaleES.h"
#include "guis/GuiMenu.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiLoading.h"
#include "scrapers/ThreadedScraper.h"
#include "ThreadedHasher.h"
#include "guis/GuiMenu.h"
#include "ApiSystem.h"
#include "ZaparooSupport.h"
#include "guis/GuiImageViewer.h"
#include "views/SystemView.h"
#include "GuiAchievementsPage.h"
#include "scrapers/ManualScrape.h"
#include "scrapers/TileArtScrape.h"
#include "views/AppsView.h"
#ifdef __ANDROID__
#include "AndroidApps.h"
#endif
#include "SaveStateRepository.h"
#include "guis/GuiSaveState.h"
#include "guis/GuiRommSaves.h"
#include "SystemConf.h"

GuiGameOptions::GuiGameOptions(Window* window, FileData* game) : GuiSideMenu(window, game->getName()), mReloadAll(false)
{
	mHasAdvancedGameOptions = false;

	mGame = game;
	mSystem = game->getSystem();

	auto logo = game->getMarqueePath();
	if (Utils::FileSystem::exists(logo))
	{
		auto image = std::make_shared<ImageComponent>(mWindow, true);  // image expire immediately
		image->setIsLinear(true);
		image->setImage(logo);
		mMenu.setSubTitle("fake");
		mMenu.setTitleImage(image, true);
	}

	addChild(&mMenu);

	bool isImageViewer = game->getSourceFileData()->getSystem()->hasPlatformId(PlatformIds::IMAGEVIEWER);
	bool hasManual = ApiSystem::getInstance()->isScriptingSupported(ApiSystem::ScriptId::PDFEXTRACTION) && Utils::FileSystem::exists(game->getMetadata(MetaDataId::Manual));
	bool hasMagazine = ApiSystem::getInstance()->isScriptingSupported(ApiSystem::ScriptId::PDFEXTRACTION) && Utils::FileSystem::exists(game->getMetadata(MetaDataId::Magazine));
	bool hasMap = Utils::FileSystem::exists(game->getMetadata(MetaDataId::Map));
	bool hasVideo = Utils::FileSystem::exists(game->getMetadata(MetaDataId::Video));
	bool hasAlternateMedias = game->getSourceFileData()->getFileMedias().size() > 0;
	bool hasCheevos = game->hasCheevos();
	bool hasZaparoo = Zaparoo::isZaparooEnabled();

	// the info of a game has its manual, its video and its pictures, and a button to play it: the menu
	// does not need those entries (what it keeps is not in the info)
	// an app is not a game: it is edited here (its data, its pictures, its options), and not much else
	const bool isApp = AppsView::isApp(game);

	// an app of the phone is not a file that can be deleted: it is uninstalled (below)
	// (and one that is marked as a game is taken out of the games, or uninstalled)
#ifdef __ANDROID__
	const bool isInstalledApp = isApp && !AndroidApps::componentOf(game).empty();
	const bool isMarkedApp = AndroidApps::isMarkedGame(game);
#else
	const bool isInstalledApp = false;
	const bool isMarkedApp = false;
#endif
	const bool hasInfo = game->getType() == GAME && !isImageViewer && !isApp && ViewController::homeEnabled();
	if (hasInfo)
	{
		hasManual = false;
		hasVideo = false;
		hasAlternateMedias = false;
	}

	if (hasManual || hasMap || hasCheevos || hasMagazine || hasVideo || hasAlternateMedias)
	{
		mMenu.addGroup(_("GAME MEDIA"));

		if (hasManual)
		{
			mMenu.addEntry(_("VIEW GAME MANUAL"), false, [window, game, this]
			{
				GuiImageViewer::showPdf(window, game->getMetadata(MetaDataId::Manual));
				close();
			}, ":/icons/book-2-fill.svg");
		}

		if (hasMagazine)
		{
			mMenu.addEntry(_("VIEW GAME MAGAZINE"), false, [window, game, this]
			{
				GuiImageViewer::showPdf(window, game->getMetadata(MetaDataId::Magazine));
				close();
			}, ":/icons/newspaper-fill.svg");
		}

		if (hasMap)
		{
			mMenu.addEntry(_("VIEW GAME MAP"), false, [window, game, this]
			{
				auto imagePath = game->getMetadata(MetaDataId::Map);
				GuiImageViewer::showImage(window, imagePath, Utils::FileSystem::getLowerExtension(imagePath) != ".pdf");
				close();
			}, ":/icons/map-2-fill.svg");
		}

		if (hasVideo)
		{
			mMenu.addEntry(_("VIEW FULLSCREEN VIDEO"), false, [window, game, this]
			{
				auto imagePath = game->getMetadata(MetaDataId::Video);
				GuiVideoViewer::playVideo(mWindow, imagePath);
				close();
			}, ":/icons/film-fill.svg");
		}

		if (hasAlternateMedias)
		{
			mMenu.addEntry(_("VIEW GAME MEDIA"), false, [window, game, this]
			{
				auto imageList = game->getSourceFileData()->getFileMedias();
				GuiImageViewer::showImages(mWindow, imageList);
				close();
			}, ":/icons/image-fill.svg");
		}

		if (hasCheevos)
		{
			if (!game->isFeatureSupported(EmulatorFeatures::cheevos))
			{
				std::string coreList = game->getSourceFileData()->getSystem()->getCompatibleCoreNames(EmulatorFeatures::cheevos);
				std::string msg = _U("\uF06A  ");
				msg += _("CURRENT CORE IS NOT COMPATIBLE") + ": " + Utils::String::toUpper(game->getCore(true).empty()? game->getEmulator(true): game->getCore(true));
				if (!coreList.empty())
				{
					msg += _U("\r\n\uF05A  ");
					msg += _("COMPATIBLE CORE(S)") + ": " + Utils::String::toUpper(coreList);
				}

				mMenu.addWithDescription(_("VIEW THIS GAME'S ACHIEVEMENTS"), msg, nullptr, [window, game, this]
				{
					GuiAchievementsPage::show(window, game);
					close();
				}, ":/icons/trophy-fill.svg", false, true);
			}
			else
			{
				mMenu.addEntry(_("VIEW THIS GAME'S ACHIEVEMENTS"), false, [window, game, this]
				{
					GuiAchievementsPage::show(window, game);
					close();
				}, ":/icons/trophy-fill.svg");
			}
		}
	}


	// Always the last of its group: first what adds something, then what changes it, and what takes it away at the end
	const auto addDeletion = [&]
	{
		if (!UIModeController::getInstance()->isUIModeFull() || isInstalledApp)
			return;

		mMenu.addEntry(isMarkedApp ? _("TAKE OUT OF THE GAMES") : isApp ? _("DELETE APP") : isImageViewer ? _("DELETE ITEM") : _("DELETE GAME"), false, [this, game, isApp, isMarkedApp]
		{
			if (warnIfRunning(game))
				return;

			mWindow->pushGui(new GuiMsgBox(mWindow, isMarkedApp ? _("The app will stop being a game and go back to the drawer.\nIt is not uninstalled.") : isApp ? _("This will delete the app and its pictures!\nAre you sure?") : _("This will delete the actual game file(s)!\nAre you sure?"), _("YES"),
				[this, game]
			{
				deleteGame(game);
				close();
			},
				_("NO"), nullptr));
		}, isMarkedApp ? ":/icons/arrow-go-back-line.svg" : ":/icons/delete-bin-fill.svg");
	};

	// The settings of Android about the app
	const auto addAppInfo = [&]
	{
#ifdef __ANDROID__
		if (!UIModeController::getInstance()->isUIModeFull() || (!isInstalledApp && !isMarkedApp))
			return;

		mMenu.addEntry(_("APP INFO"), false, [this, game]
		{
			if (!AndroidApps::showInfo(game))
				mWindow->pushGui(new GuiMsgBox(mWindow, _("THE INFO OF THE APP COULD NOT BE OPENED"), _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
			else
				close();
		}, isMarkedApp ? ":/icons/smartphone-fill.svg" : ":/icons/information-fill.svg"); // (a game has its own info too)
#endif
	};

	// Android asks the user in its own dialog; when the app is gone the list of apps changes, and its pictures, its tile and
	// the game made of it are taken away (see AndroidApps::refresh)
	const auto addUninstall = [&]
	{
#ifdef __ANDROID__
		if (!UIModeController::getInstance()->isUIModeFull() || (!isInstalledApp && !isMarkedApp))
			return;

		mMenu.addEntry(_("UNINSTALL APP"), false, [this, game]
		{
			if (warnIfRunning(game))
				return;

			if (!AndroidApps::uninstall(game))
				mWindow->pushGui(new GuiMsgBox(mWindow, _("THE APP COULD NOT BE UNINSTALLED"), _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
			else
				close();
		}, ":/icons/delete-bin-fill.svg");
#endif
	};

	if (game->getType() == GAME)
	{
		mMenu.addGroup(isApp ? _("APP") : _("GAME"));

		if (hasInfo)
		{
			mMenu.addEntry(_("INFO"), false, [game, this]
			{
				FileData* g = game;
				this->close();
				ViewController::get()->showGameInfo(g);
			}, ":/icons/information-fill.svg");
		}

		if (!isApp && SaveStateRepository::isEnabled(game))
		{
			mMenu.addEntry(_("SAVESTATES"), false, [window, game, this]
			{
				// close() deletes this callback
				Window* w = window;
				FileData* g = game;
				auto open = [w, g]
				{
					w->pushGui(new GuiSaveState(w, g, [g](SaveState* state)
					{
						LaunchGameOptions options;
						options.saveStateInfo = state;
						ViewController::get()->launch(g, options);
					}));
				};

				this->close();

				// RomM: sync first
				if (!GuiRommSaves::syncBeforeChoice(w, g, open))
					open();
			}, ":/icons/save-3-fill.svg");
		}
		else if (!hasInfo)
		{
			mMenu.addEntry(isImageViewer ? _("OPEN") : _("LAUNCH"), false, [window, game, this]
			{
				ViewController::get()->launch(game);
				this->close();
			}, ":/icons/play-large-fill.svg");
		}

		if (!isApp && game->isNetplaySupported())
		{
			mMenu.addEntry(_("START A NETPLAY GAME"), false, [window, game, this]
				{
					GuiSettings* msgBox = new GuiSettings(mWindow, _("NETPLAY"));
					msgBox->setSubTitle(game->getName());
					msgBox->addGroup(_("START GAME"));
					msgBox->addEntry(_U("\uF144 ") + _("HOST A NETPLAY GAME"), false, [window, msgBox, game]
						{
							if (ApiSystem::getInstance()->getIpAddress() == "NOT CONNECTED")
							{
								window->pushGui(new GuiMsgBox(window, _("YOU ARE NOT CONNECTED TO A NETWORK"), _("OK"), nullptr));
								return;
							}
							LaunchGameOptions options;
							options.netPlayMode = SERVER;
							ViewController::get()->launch(game, options);
							msgBox->close();
						});
					msgBox->addGroup(_("OPTIONS"));
					// pubic announce
					auto public_announce = std::make_shared<SwitchComponent>(mWindow);
					public_announce->setState(SystemConf::getInstance()->getBool("global.netplay_public_announce"));
					msgBox->addWithLabel(_("PUBLICLY ANNOUNCE GAME"), public_announce);
					msgBox->addSaveFunc([public_announce] { SystemConf::getInstance()->setBool("global.netplay_public_announce", public_announce->getState()); });

					// passwords
					msgBox->addInputTextConfigRow(_("PLAYER PASSWORD"), "global.netplay.password", false);
					msgBox->addInputTextConfigRow(_("VIEWER PASSWORD"), "global.netplay.spectatepassword", false);
					mWindow->pushGui(msgBox);
					close();
				}, ":/icons/team-fill.svg");
		}

		SystemData* all = SystemData::getSystem("all");
		if (all != nullptr && game != nullptr && game->getType() != FOLDER && !isImageViewer && !isApp)
		{
			mMenu.addEntry(_("FIND SIMILAR GAMES..."), false, [this, game, all]
			{
				auto index = all->getIndex(true);

				FileFilterIndex* copyOfIndex = new FileFilterIndex();
				copyOfIndex->copyFrom(index);

				index->resetFilters();
				index->setTextFilter(game->getName(), true);

				// Create As Popup And Set Exit Function
				// We need to restore index when we are finished as we are using all games collection
				ViewController::get()->getGameListView(all, true, [index, copyOfIndex]()
				{
					index->copyFrom((FileFilterIndex*)copyOfIndex);
					delete copyOfIndex;
				});

				close();
			}, ":/icons/search-eye-line.svg");
		}

		if (game->isRemote())
		{
			// RomM game not downloaded yet : nothing to delete, offer to download it for offline play
			mMenu.addEntry(_("DOWNLOAD FROM ROMM"), false, [this, game]
			{
				Window* window = mWindow;
				close();
				GuiRommDownload::downloadThenRun(window, game, [window] { window->displayNotificationMessage(_("GAME DOWNLOADED")); });
			}, ":/icons/download-2-fill.svg");
		}
		else if (!isApp)
		{
			addAppInfo();
			addDeletion();
			addUninstall();
		}
	}

	if (hasZaparoo || (ApiSystem::getInstance()->isScriptingSupported(ApiSystem::ScriptId::NFC) && ApiSystem::getInstance()->nfc_is_available())) {
	  if(hasZaparoo) {
	    mMenu.addGroup("ZAPAROO");
	  } else {
	    mMenu.addGroup(_("NFC"));
	  }
		mMenu.addEntry(_("WRITE AN NFC TAG FOR THIS GAME"), false, [this, game, hasZaparoo]
		{
			mWindow->pushGui(new GuiMsgBox(mWindow, Utils::String::format(_("In order to write the launch command for\n'%s'\npress the write button and then place an NFC tag on the writer").c_str(), game->getName().c_str()), _("WRITE"),
				[this, game, hasZaparoo]
				{
					mWindow->pushGui(new GuiLoading<bool>(mWindow, _("PLACE A TAG ON THE WRITER..."),
					[this, game, hasZaparoo](auto gui)
					{
					  if(hasZaparoo) {
					    return Zaparoo::writeZaparooCard(game->getFullPath());
					  } else {
					    return ApiSystem::getInstance()->nfc_write(game->getFullPath());
					  }
					},
					[this](bool ok)
					{
						if (!ok) {
							mWindow->pushGui(new GuiMsgBox(mWindow, _("AN ERROR OCCURRED"),
							_("CLOSE"), nullptr, ICON_ERROR));
						} else {
							mWindow->pushGui(new GuiMsgBox(mWindow, _("THE TAG WAS WRITTEN SUCCESSFULLY"),
							_("OK"), nullptr, ICON_INFORMATION));
						}
					}));
					return;
				},
				_("CANCEL"), nullptr));
		}, ":/icons/rfid-line.svg");
	}

	bool isCustomCollection = (mSystem->isCollection() && game->getType() == FOLDER && CollectionSystemManager::get()->isCustomCollection(mSystem->getName()));
	bool isAppendableToCollection = (game->getType() == GAME) && !isApp && (mSystem->isGameSystem() || mSystem->isGroupSystem());

	if (UIModeController::getInstance()->isUIModeFull())
	{
		if (isCustomCollection || isAppendableToCollection)
			mMenu.addGroup(_("COLLECTIONS"));

		if (isAppendableToCollection)
		{
			const auto addToggle = [this, game](const std::string& name, const std::string& label, bool isIn, const std::string& icon)
			{
				mMenu.addEntry(Utils::String::format((isIn ? _("REMOVE FROM %s") : _("ADD TO %s")).c_str(), label.c_str()), false, [this, game, name]
				{
					CollectionSystemManager::get()->toggleGameInCollection(game, name);
					close();
				}, icon);
			};

			int addToCollectionCount = 0;
			for (auto customCollection : CollectionSystemManager::get()->getCustomCollectionSystems())
				if (customCollection.second.filteredIndex == nullptr && customCollection.second.isEnabled && !CollectionSystemManager::get()->inInCustomCollection(game, customCollection.first))
					addToCollectionCount++;

			// (the ones that it can be added to, and then the ones that it can be taken out of)
			for (const bool isIn : { false, true })
			{
				if (game->getFavorite() == isIn)
					addToggle("Favorites", _("FAVORITES"), isIn, isIn ? ":/icons/star-off-line.svg" : ":/icons/star-fill.svg");

				if (!isIn && addToCollectionCount > 1)
				{
					mMenu.addEntry(_("ADD TO CUSTOM COLLECTION..."), false, [this, game]
					{
						auto pThis = this;
						Window* window = mWindow;

						GuiSettings* msgBox = new GuiSettings(mWindow, _("ADD TO CUSTOM COLLECTION..."));
						msgBox->setTag("popup");

						for (auto customCollection : CollectionSystemManager::get()->getCustomCollectionSystems())
						{
							if (customCollection.second.filteredIndex != nullptr || !customCollection.second.isEnabled)
								continue;

							std::string collectionName = customCollection.first;
							if (CollectionSystemManager::get()->inInCustomCollection(game, collectionName))
								continue;

							msgBox->addEntry(Utils::String::toUpper(collectionName), false, [pThis, window, msgBox, collectionName, game]
							{
								auto parent = pThis;
								CollectionSystemManager::get()->toggleGameInCollection(game, collectionName);
								msgBox->close();
								parent->close();
							});
						}

						mWindow->pushGui(msgBox);
					//	close();
					}, ":/icons/folder-add-fill.svg");
				}

				for (auto customCollection : CollectionSystemManager::get()->getCustomCollectionSystems())
				{
					if (customCollection.second.filteredIndex != nullptr || !customCollection.second.isEnabled)
						continue;

					const std::string name = customCollection.first;
					if (CollectionSystemManager::get()->inInCustomCollection(game, name) == isIn && (isIn || addToCollectionCount <= 1))
						addToggle(name, Utils::String::toUpper(name), isIn, isIn ? ":/icons/folder-reduce-fill.svg" : ":/icons/folder-add-fill.svg");
				}
			}
		}

		if (isCustomCollection)
			mMenu.addEntry(_("DELETE COLLECTION"), false, std::bind(&GuiGameOptions::deleteCollection, this), ":/icons/delete-bin-fill.svg");
	}

	bool fromPlaceholder = game->isPlaceHolder();
	if (isImageViewer)
		fromPlaceholder = true;
	else if (game->getType() == FOLDER && ((FolderData*)game)->isVirtualStorage())
		fromPlaceholder = true;
	else if (game->getType() == FOLDER && mSystem->isCollection()) // >getName() == CollectionSystemManager::get()->getCustomCollectionsBundle()->getName())
		fromPlaceholder = true;

	if (!fromPlaceholder && !isCustomCollection && UIModeController::getInstance()->isUIModeFull())
	{
		mMenu.addGroup(_("OPTIONS"));

		// a shortcut to the game on the Home tab's dashboard
		if (game->getType() == GAME && !game->isRemote() && ViewController::homeEnabled())
			mMenu.addEntry(_("PIN TO HOME"), false, [this, game]
			{
				HomeView::pinShortcut(mWindow, game->getSourceFileData());
				close();
			}, ":/icons/pushpin-fill.svg");

		// (the apps have no game to find: they are given an icon and a banner)
		if (isApp)
			mMenu.addEntry(_("SCRAPE APP"), false, [this, game]
			{
				// (closing the menu destroys this very lambda: what it needs is copied first)
				Window* window = mWindow;
				FileData* target = game;
				close();
				TileArtScrape::scrapeApp(window, target, [target] { ViewController::get()->onFileChanged(target, FILE_METADATA_CHANGED); });
			}, ":/icons/camera-fill.svg");
		else
			mMenu.addEntry(_("SCRAPE"), false, [this, game]
			{
				ScraperSearchParams scraperParams;
				scraperParams.game = game;
				scraperParams.system = game->getSourceFileData()->getSystem();

				ManualScrape::start(mWindow, scraperParams, [game, scraperParams](const ScraperSearchResult& result)
				{
					game->importP2k(result.p2k);
					game->getMetadata().importScrappedMetadata(result.mdl, result.importIds);

					// The language and region come from the name of the game: only if the name was scraped
					if (result.importIds.count(MetaDataId::Name) != 0)
						game->detectLanguageAndRegion(true);

					game->getMetadata().setScrapeDate(result.scraper);

					updateGamelist(scraperParams.system);

					ViewController::get()->onFileChanged(game, FILE_METADATA_CHANGED);
				});

				close();
			}, ":/icons/camera-fill.svg");

		if (game->getType() == FOLDER)
			mMenu.addEntry(_("EDIT FOLDER METADATA"), false, std::bind(&GuiGameOptions::openMetaDataEd, this), ":/icons/edit-fill.svg");
		else
			mMenu.addEntry(_("EDIT THIS GAME'S METADATA"), false, std::bind(&GuiGameOptions::openMetaDataEd, this), ":/icons/edit-fill.svg");

		if (game->getType() != FOLDER && game->getSourceFileData()->getSystem()->hasConfiguration())
		{
			mHasAdvancedGameOptions = true;
			mMenu.addEntry(_("EMULATOR AND OPTIONS"), false, [this, game]
			{
				GuiMenu::popGameConfigurationGui(mWindow, game);
				close();
			}, ":/icons/equalizer-fill.svg");
		}

		if (!isApp && ApiSystem::hasLauncherSettings() && ApiSystem::getInstance()->isScriptingSupported(ApiSystem::ScriptId::EVMAPY) && game->getType() != FOLDER)
		{
			if (game->hasKeyboardMapping())
			{
				mMenu.addEntry(_("EDIT PADTOKEY PROFILE"), false, [this, game]
				{
					GuiMenu::editKeyboardMappings(mWindow, game, true);
					close();
				}, ":/icons/keyboard-box-fill.svg");
			}
			else if (game->isFeatureSupported(EmulatorFeatures::Features::padTokeyboard))
			{
				mMenu.addEntry(_("CREATE PADTOKEY PROFILE"), false, [this, game]
				{
					GuiMenu::editKeyboardMappings(mWindow, game, true);
					close();
				}, ":/icons/keyboard-box-fill.svg");
			}
		}

		if (isApp)
		{
			addAppInfo();

#ifdef __ANDROID__
			if (isInstalledApp)
			{
				// the app becomes a game of the library (system "androidapps") and leaves the drawer; to bring it back, the
				// game is deleted from its list (that does not uninstall it)
				mMenu.addEntry(_("MARK AS GAME"), false, [this, game]
				{
					Window* window = mWindow;
					std::string error;
					if (!AndroidApps::mark(game, window, error))
						window->pushGui(new GuiMsgBox(window, error, _("OK"), nullptr, GuiMsgBoxIcon::ICON_ERROR));
					// (the games are loaded again: this menu is gone with them)
				}, ":/icons/retrobox-gamepad.svg");
			}
#endif

			// hidden from the drawer of apps (the tile of Home stays)
			mMenu.addEntry(game->getHidden() ? _("SHOW IN THE APPS") : _("HIDE FROM THE APPS"), false, [this, game]
			{
				FileData* target = game->getSourceFileData();
				target->setMetadata(MetaDataId::Hidden, target->getHidden() ? "false" : "true");
				updateGamelist(target->getSystem());
				close();
			}, game->getHidden() ? ":/icons/eye-fill.svg" : ":/icons/eye-off-fill.svg");

			addUninstall();
			addDeletion();
		}
	}
	else if (game->hasKeyboardMapping())
	{
		mMenu.addEntry(_("VIEW PAD TO KEYBOARD INFORMATION"), false, [this, game]
		{
			GuiMenu::editKeyboardMappings(mWindow, game, false);
			close();
		}, ":/icons/keyboard-box-fill.svg");
	}

	layout();
}

GuiGameOptions::~GuiGameOptions()
{
	if (mSystem == nullptr)
		return;

	for (auto it = mSaveFuncs.cbegin(); it != mSaveFuncs.cend(); it++)
		(*it)();
}

std::string GuiGameOptions::getCustomCollectionName()
{
	std::string editingSystem = mSystem->getName();

	// need to check if we're editing the collections bundle, as we will want to edit the selected collection within
	if (editingSystem == CollectionSystemManager::get()->getCustomCollectionsBundle()->getName())
	{
		FileData* file = getGamelist()->getCursor();
		// do we have the cursor on a specific collection?
		if (file->getType() == FOLDER)
			return file->getName();

		return file->getSystem()->getName();
	}

	return editingSystem;
}

bool GuiGameOptions::warnIfRunning(FileData* file)
{
	if (!GameSession::isRunningGame(file))
		return false;

	mWindow->pushGui(new GuiMsgBox(mWindow, GameSession::runningIsApp() ? _("THIS APP IS RUNNING") : _("THIS GAME IS RUNNING"), _("OK"), nullptr));
	return true;
}

void GuiGameOptions::deleteGame(FileData* file)
{
	if (file->getType() != GAME)
		return;

	auto sourceFile = file->getSourceFileData();

	// the running game is still in use, and its entry is needed to end the session
	// (the menus tell the user before getting here)
	if (GameSession::isRunningGame(sourceFile))
		return;

	auto sys = sourceFile->getSystem();
	if (sys->isGroupChildSystem())
		sys = sys->getParentGroupSystem();

#ifdef __ANDROID__
	// a game that is an app: only the game goes (the app is in the drawer again)
	if (AndroidApps::isMarkedGame(sourceFile))
		AndroidApps::onMarkedDeleted(sourceFile);
#endif

	// an app takes with it its pictures and its tile of Home
	if (AppsView::isApp(sourceFile))
	{
		TileArtScrape::removePictures(sourceFile);
		HomeView::unpinShortcut(sourceFile);
	}

	CollectionSystemManager::get()->deleteCollectionFiles(sourceFile);
	Romm::onGameDeleting(sourceFile);
	sourceFile->deleteGameFiles();

	// Still in RomM: stays in the list, as a cloud game
	if (Romm::onGameDeleted(sourceFile))
		return;

	auto view = ViewController::get()->getGameListView(sys, false);
	if (view != nullptr)
		view.get()->remove(sourceFile);
	else
	{
		sys->getRootFolder()->removeFromVirtualFolders(sourceFile);
		delete sourceFile;
	}
}

void GuiGameOptions::openMetaDataEd()
{
	if (ThreadedScraper::isRunning() || ThreadedHasher::isRunning())
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("THIS FUNCTION IS DISABLED WHILE THE SCRAPER IS RUNNING")));
		return;
	}

	// open metadata editor
	// get the FileData that hosts the original metadata
	FileData* file = mGame;
	ScraperSearchParams p;
	p.game = file;
	p.system = file->getSystem();

	std::function<void()> deleteBtnFunc = nullptr;

	if (file->getType() == GAME)
	{
		auto sourceFile = file->getSourceFileData();
		deleteBtnFunc = [this, sourceFile]
		{
			if (!warnIfRunning(sourceFile))
				deleteGame(sourceFile);
		};
	}

	SystemData* system = file->getSystem();
	if (system->isGroupChildSystem())
		system = system->getParentGroupSystem();

	mWindow->pushGui(new GuiMetaDataEd(mWindow, &file->getMetadata(), file->getMetadata().getMDD(), p, Utils::FileSystem::getFileName(file->getPath()),
		std::bind(&ViewController::onFileChanged, ViewController::get(), file, FILE_METADATA_CHANGED), deleteBtnFunc, file));

	close();
}

bool GuiGameOptions::input(InputConfig* config, Input input)
{
	if (mHasAdvancedGameOptions && config->isMappedTo("x", input) && input.value)
	{
		GuiMenu::popGameConfigurationGui(mWindow, mGame);
		close();
		return true;
	}

	return GuiSideMenu::input(config, input);
}

std::vector<HelpPrompt> GuiGameOptions::getHelpPrompts()
{
	auto prompts = GuiSideMenu::getHelpPrompts();

	if (mHasAdvancedGameOptions)
		prompts.push_back(HelpPrompt("x", _("EMULATOR AND OPTIONS")));

	return prompts;
}

IGameListView* GuiGameOptions::getGamelist()
{
	return ViewController::get()->getGameListView(mSystem).get();
}

void GuiGameOptions::deleteCollection()
{
	if (getCustomCollectionName() == CollectionSystemManager::get()->getCustomCollectionsBundle()->getName())
		return;

	mWindow->pushGui(new GuiMsgBox(mWindow, _("Are you sure you want to delete this item?"), _("YES"),
		[this]
		{
			std::map<std::string, CollectionSystemData> customCollections = CollectionSystemManager::get()->getCustomCollectionSystems();
			auto customCollection = customCollections.find(getCustomCollectionName());
			if (customCollection == customCollections.cend())
				return;

			if (CollectionSystemManager::get()->deleteCustomCollection(&customCollection->second))
			{
				mWindow->renderSplashScreen("");

				CollectionSystemManager::get()->loadEnabledListFromSettings();
				CollectionSystemManager::get()->updateSystemsList();
				ViewController::get()->goToStart();
				ViewController::get()->reloadAll(mWindow);

				mWindow->closeSplashScreen();
			}
			delete this;
		},
		_("NO"), [this]
		{
			delete this;
		}));


}



