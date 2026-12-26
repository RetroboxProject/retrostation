#ifndef __ANDROID__
#include "guis/GuiGeneralScreensaverOptions.h"
#endif
#include "guis/GuiMenu.h"
#include "GameSession.h"

#include "components/ButtonGlyph.h"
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
#include "watchers/BatteryLevelWatcher.h"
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


// The settings that belong to a theme, by the name they have in the file that keeps them while another theme is used
static const std::vector<std::pair<std::string, std::string>> THEME_SETTINGS =
{
	{ "colorset", "ThemeColorSet" }, { "iconset", "ThemeIconSet" }, { "menu", "ThemeMenu" }, { "systemview", "ThemeSystemView" },
	{ "gamelistview", "ThemeGamelistView" }, { "region", "ThemeRegionName" },
	{ "GamelistViewStyle", "GamelistViewStyle" }, { "DefaultGridSize", "DefaultGridSize" }
};

// The other ones: the options of the theme (for all the systems or for one) and the view of each system
static bool isThemeSetting(const std::string& name)
{
	return Utils::String::startsWith(name, "subset.") || Utils::String::endsWith(name, ".defaultView") || Utils::String::endsWith(name, ".gridSize");
}

static void clearThemeSettings()
{
	auto settings = Settings::getInstance();
	for (const auto& setting : THEME_SETTINGS)
		settings->setString(setting.second, "");

	settings->clearStrings("subset.", "");
	settings->clearStrings("", ".defaultView");
	settings->clearStrings("", ".gridSize");

	for (auto system : SystemData::sSystemVector)
		system->setSystemViewMode("automatic", Vector2f(0, 0), false);
}

// The theme that there is to configure: the one of the system that is being viewed or, without one (the games may not be
// loaded, or not yet), the one that the menus take their look from. Null when there is no theme.
static std::shared_ptr<ThemeData> themeToConfigure()
{
	auto system = ViewController::get()->getState().getSystem();
	if (system != nullptr && system->getTheme() != nullptr)
		return system->getTheme();

	return std::shared_ptr<ThemeData>(ThemeData::getDefaultTheme(), [](ThemeData*) { });
}

struct ThemeConfigOption
{
	std::string defaultSettingName;
	std::string subset;
	std::shared_ptr<OptionListComponent<std::string>> component;
};

static std::shared_ptr<OptionListComponent<std::string>> addGamelistStyleOption(Window* mWindow, GuiSettings* themeconfig, const std::shared_ptr<ThemeData>& theme, const std::string& systemTheme, bool showGridFeatures)
{
	// gamelist_style
	std::shared_ptr<OptionListComponent<std::string>> gamelist_style = nullptr;

	if (systemTheme.empty() || showGridFeatures && theme->hasView("grid"))
		themeconfig->addGroup(_("GAMELIST STYLE"));

	if (systemTheme.empty())
	{
		gamelist_style = std::make_shared< OptionListComponent<std::string> >(mWindow, _("GAMELIST VIEW STYLE"), false);

		std::vector<std::pair<std::string, std::string>> styles;
		styles.push_back(std::pair<std::string, std::string>("automatic", _("automatic")));

		auto mViews = theme->getViewsOfTheme();
		for (auto it = mViews.cbegin(); it != mViews.cend(); ++it)
		{
			if (it->first == "basic" || it->first == "detailed" || it->first == "grid" || it->first == "video" || it->first == "gamecarousel")
				styles.push_back(std::pair<std::string, std::string>(it->first, _(it->first.c_str())));
			else
				styles.push_back(*it);
		}

		auto viewPreference = theme->usableView(Settings::getInstance()->getString("GamelistViewStyle"));
		if (!theme->hasView(viewPreference))
			viewPreference = "automatic";

		for (auto it = styles.cbegin(); it != styles.cend(); it++)
			gamelist_style->add(it->second, it->first, viewPreference == it->first);

		if (!gamelist_style->hasSelection())
			gamelist_style->selectFirstItem();

		if (mViews.size() > 1)
			themeconfig->addWithLabel(_("GAMELIST VIEW STYLE"), gamelist_style);
	}

	return gamelist_style;
}

static std::shared_ptr<OptionListComponent<std::string>> addGridSizeOption(Window* mWindow, GuiSettings* themeconfig, SystemData* system, const std::shared_ptr<ThemeData>& theme, const std::string& systemTheme, bool showGridFeatures)
{
	// Default grid size
	std::shared_ptr<OptionListComponent<std::string>> mGridSize = nullptr;
	if (showGridFeatures && theme->hasView("grid"))
	{
		Vector2f gridOverride =
			systemTheme.empty() ? Vector2f::parseString(Settings::getInstance()->getString("DefaultGridSize")) :
			system->getGridSizeOverride();

		auto ovv = std::to_string((int)gridOverride.x()) + "x" + std::to_string((int)gridOverride.y());

		mGridSize = std::make_shared<OptionListComponent<std::string>>(mWindow, _("DEFAULT GRID SIZE"), false);

		bool found = false;
		for (auto it = GuiGamelistOptions::gridSizes.cbegin(); it != GuiGamelistOptions::gridSizes.cend(); it++)
		{
			bool sel = (gridOverride == Vector2f(0, 0) && *it == "automatic") || ovv == *it;
			if (sel)
				found = true;

			mGridSize->add(_(it->c_str()), *it, sel);
		}

		if (!found)
			mGridSize->selectFirstItem();

		themeconfig->addWithLabel(_("DEFAULT GRID SIZE"), mGridSize);
	}

	return mGridSize;
}

static void addThemeSubsets(Window* mWindow, GuiSettings* themeconfig, const std::shared_ptr<ThemeData>& theme, const std::vector<Subset>& themeSubSets, const std::string& systemTheme, const std::string& viewName, std::map<std::string, ThemeConfigOption>& options)
{
	auto subsetNames = theme->getSubSetNames(viewName);

	// push appliesTo at end of list
	std::stable_sort(subsetNames.begin(), subsetNames.end(), [themeSubSets](const std::string& a, const std::string& b) -> bool
	{
		auto sa = ThemeData::getSubSet(themeSubSets, a);
		auto sb = ThemeData::getSubSet(themeSubSets, b);

		bool aHasApplies = sa.size() > 0 && !sa.cbegin()->appliesTo.empty();
		bool bHasApplies = sb.size() > 0 && !sb.cbegin()->appliesTo.empty();

		return aHasApplies < bHasApplies;
	});

	bool hasThemeOptionGroup = false;
	bool hasApplyToGroup = false;
	for (std::string subset : subsetNames) // theme->getSubSetNames(viewName)
	{
		std::string settingName = "subset." + subset;
		std::string perSystemSettingName = systemTheme.empty() ? "" : "subset." + systemTheme + "." + subset;

		if (subset == "colorset") settingName = "ThemeColorSet";
		else if (subset == "iconset") settingName = "ThemeIconSet";
		else if (subset == "menu") settingName = "ThemeMenu";
		else if (subset == "systemview") settingName = "ThemeSystemView";
		else if (subset == "gamelistview") settingName = "ThemeGamelistView";
		else if (subset == "region") settingName = "ThemeRegionName";

		auto themeColorSets = ThemeData::getSubSet(themeSubSets, subset);

		if (themeColorSets.size() > 0)
		{
			auto selectedColorSet = themeColorSets.end();
			auto selectedName = !perSystemSettingName.empty() ? Settings::getInstance()->getString(perSystemSettingName) : Settings::getInstance()->getString(settingName);

			if (!perSystemSettingName.empty() && selectedName.empty())
				selectedName = Settings::getInstance()->getString(settingName);

			for (auto it = themeColorSets.begin(); it != themeColorSets.end() && selectedColorSet == themeColorSets.end(); it++)
				if (it->name == selectedName)
					selectedColorSet = it;

			std::string displayName;
			if (!themeColorSets.empty())
				displayName = themeColorSets.cbegin()->subSetDisplayName;

			std::shared_ptr<OptionListComponent<std::string>> item = std::make_shared<OptionListComponent<std::string> >(mWindow, displayName.empty() ? _(("THEME " + Utils::String::toUpper(subset)).c_str()) : displayName, false);
			item->setTag(!perSystemSettingName.empty() ? perSystemSettingName : settingName);

			std::string defaultName;
			for (auto it = themeColorSets.begin(); it != themeColorSets.end(); it++)
			{
				std::string displayName = it->displayName;

				if (!systemTheme.empty())
				{
					std::string defaultValue = Settings::getInstance()->getString(settingName);
					if (defaultValue.empty())
						defaultValue = theme->getDefaultSubSetValue(subset);

					if (it->name == defaultValue)
					{
						defaultName = Utils::String::toUpper(displayName);
						// displayName = displayName + " (" + _("DEFAULT") + ")";
					}
				}

				item->add(displayName, it->name, it == selectedColorSet);
			}

			if (selectedColorSet == themeColorSets.end())
				item->selectFirstItem();

			if (!themeColorSets.empty())
			{
				if (!displayName.empty())
				{
					bool hasApplyToSubset = themeColorSets.cbegin()->appliesTo.size() > 0;

					std::string prefix;

					if (systemTheme.empty())
					{
						for (auto subsetName : themeColorSets.cbegin()->appliesTo)
						{
							std::string pfx = theme->getViewDisplayName(subsetName);
							if (!pfx.empty())
							{
								if (prefix.empty())
									prefix = pfx;
								else
									prefix = prefix + ", " + pfx;
							}
						}

						prefix = Utils::String::toUpper(prefix);
					}

					if (hasApplyToSubset && !hasApplyToGroup)
					{
						hasApplyToGroup = true;
						themeconfig->addGroup(_("GAMELIST THEME OPTIONS"));
					}
					else if (!hasApplyToSubset && !hasThemeOptionGroup)
					{
						hasThemeOptionGroup = true;
						themeconfig->addGroup(_("THEME OPTIONS"));
					}

					if (displayName == "-" && item->size() <= 1)
					{
						ComponentListRow row;
						row.selectable = false;

						auto font = ThemeData::getMenuTheme()->TextSmall.font;
						auto text = std::make_shared<TextComponent>(mWindow, "", font, 0);
						text->setLineSpacing(1.0f);
						row.addElement(text, true);

						themeconfig->addRow(row);
					}
					else if (!prefix.empty())
						themeconfig->addWithDescription(displayName, prefix, item);
					else if (!defaultName.empty())
						themeconfig->addWithDescription(displayName, _("DEFAULT VALUE") + " : " + defaultName, item);
					else
						themeconfig->addWithLabel(displayName + prefix, item);
				}
				else
				{
					if (!hasThemeOptionGroup)
					{
						hasThemeOptionGroup = true;
						themeconfig->addGroup(_("THEME OPTIONS"));
					}

					themeconfig->addWithLabel(_(("THEME " + Utils::String::toUpper(subset)).c_str()), item);
				}
			}

			ThemeConfigOption opt;
			opt.component = item;
			opt.subset = subset;
			opt.defaultSettingName = settingName;
			options[!perSystemSettingName.empty() ? perSystemSettingName : settingName] = opt;
		}
		else
		{
			ThemeConfigOption opt;
			opt.component = nullptr;
			options[!perSystemSettingName.empty() ? perSystemSettingName : settingName] = opt;
		}
	}
}

static void addSystemGamelistOptions(Window* mWindow, GuiSettings* themeconfig, SystemData* system, const std::string& systemTheme)
{
	if (!systemTheme.empty())
	{
		themeconfig->addGroup(_("GAMELIST OPTIONS"));

		// Show favorites first in gamelists
		auto fav = Settings::getInstance()->getString(system->getName() + ".FavoritesFirst");
		auto favoritesFirst = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW FAVORITES ON TOP"), false);
		std::string defFav = Settings::getInstance()->getBool("FavoritesFirst") ? _("YES") : _("NO");
		favoritesFirst->add(_("AUTO"), "", fav == "" || fav == "auto");
		favoritesFirst->add(_("YES"), "1", fav == "1");
		favoritesFirst->add(_("NO"), "0", fav == "0");
		themeconfig->addWithDescription(_("SHOW FAVORITES ON TOP"), _("DEFAULT VALUE") + " : " + defFav, favoritesFirst);
		themeconfig->addSaveFunc([themeconfig, favoritesFirst, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".FavoritesFirst", favoritesFirst->getSelected()))
				themeconfig->setVariable("reloadAll", true);
		});

		// Show favorites first in gamelists
		auto defHid = Settings::ShowHiddenFiles() ? _("YES") : _("NO");
		auto curhid = Settings::getInstance()->getString(system->getName() + ".ShowHiddenFiles");
		auto hiddenFiles = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW HIDDEN FILES"), false);
		hiddenFiles->add(_("AUTO"), "", curhid == "" || curhid == "auto");
		hiddenFiles->add(_("YES"), "1", curhid == "1");
		hiddenFiles->add(_("NO"), "0", curhid == "0");
		themeconfig->addWithDescription(_("SHOW HIDDEN FILES"), _("DEFAULT VALUE") + " : " + defHid, hiddenFiles);
		themeconfig->addSaveFunc([themeconfig, hiddenFiles, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".ShowHiddenFiles", hiddenFiles->getSelected()))
				themeconfig->setVariable("reloadAll", true);
		});

		// Directory depth to index
		auto globalDepth = Settings::IndexDirectoryDepth();
		auto defDepth = globalDepth <= 0 ? _("UNLIMITED") : std::to_string(globalDepth);
		auto curDepth = Settings::getInstance()->getString(system->getName() + ".IndexDirectoryDepth");
		auto dirDepth = std::make_shared<OptionListComponent<std::string>>(mWindow, _("DIRECTORY DEPTH TO INDEX"), false);
		dirDepth->add(_("AUTO"), "", curDepth == "" || curDepth == "auto");
		dirDepth->add(_("UNLIMITED"), "0", curDepth == "0");
		for (int i = 1; i <= 10; i++)
			dirDepth->add(std::to_string(i), std::to_string(i), curDepth == std::to_string(i));
		if (!dirDepth->hasSelection()) // keep a hand-edited value (e.g. "15") selectable
			dirDepth->add(curDepth, curDepth, true);
		themeconfig->addWithDescription(_("DIRECTORY DEPTH TO INDEX"), _("DEFAULT VALUE") + " : " + defDepth, dirDepth);
		themeconfig->addSaveFunc([themeconfig, dirDepth, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".IndexDirectoryDepth", dirDepth->getSelected()))
			{
				themeconfig->setVariable("reloadAll", true);
				themeconfig->setVariable("forceReloadGames", true);
			}
		});

		// Folder View Mode
		auto folderView = Settings::getInstance()->getString("FolderViewMode");
		auto defFol = folderView.empty() ? "" : Utils::String::toUpper(_(folderView.c_str()));
		auto curFol = Settings::getInstance()->getString(system->getName() + ".FolderViewMode");

		auto foldersBehavior = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW FOLDERS"), false);
		foldersBehavior->add(_("AUTO"), "", curFol == "" || curFol == "auto"); //  + " (" + defFol + ")"
		foldersBehavior->add(_("always"), "always", curFol == "always");
		foldersBehavior->add(_("never"), "never", curFol == "never");
		foldersBehavior->add(_("having multiple games"), "having multiple games", curFol == "having multiple games");

		themeconfig->addWithDescription(_("SHOW FOLDERS"), _("DEFAULT VALUE") + " : " + defFol, foldersBehavior);
		themeconfig->addSaveFunc([themeconfig, foldersBehavior, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".FolderViewMode", foldersBehavior->getSelected()))
				themeconfig->setVariable("reloadAll", true);
		});

		// Show parent folder in gamelists
		auto defPf = Settings::getInstance()->getBool("ShowParentFolder") ? _("YES") : _("NO");
		auto curPf = Settings::getInstance()->getString(system->getName() + ".ShowParentFolder");
		auto parentFolder = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW '..' PARENT FOLDER"), false);
		parentFolder->add(_("AUTO"), "", curPf == "" || curPf == "auto");
		parentFolder->add(_("YES"), "1", curPf == "1");
		parentFolder->add(_("NO"), "0", curPf == "0");
		themeconfig->addWithDescription(_("SHOW '..' PARENT FOLDER"), _("DEFAULT VALUE") + " : " + defPf, parentFolder);
		themeconfig->addSaveFunc([themeconfig, parentFolder, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".ShowParentFolder", parentFolder->getSelected()))
				themeconfig->setVariable("reloadAll", true);
		});

		themeconfig->addGroup(_("ICONS"));

		// Tags
		auto defShowTag = Settings::getInstance()->getString("ShowTags");
		if (defShowTag == "1")
			defShowTag = _("AFTER NAME");
		else if (defShowTag == "2")
			defShowTag = _("NO");
		else
			defShowTag = _("BEFORE NAME");

		auto curShowTag = Settings::getInstance()->getString(system->getName() + ".ShowTags");
		auto showTags = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW TAGS ICONS"), false);
		showTags->addRange({ { _("AUTO"), "auto" }, { _("BEFORE NAME"), "0" }, { _("AFTER NAME"), "1" }, { _("NO") , "2" } }, curShowTag);

		themeconfig->addWithDescription(_("SHOW TAGS ICONS"), _("DEFAULT VALUE") + " : " + defShowTag, showTags);
		themeconfig->addSaveFunc([themeconfig, showTags, system]
			{
				if (Settings::getInstance()->setString(system->getName() + ".ShowTags", showTags->getSelected()))
					themeconfig->setVariable("reloadAll", true);
			});


		// Show flags
		auto defSF = Settings::getInstance()->getString("ShowFlags");
		if (defSF == "1")
			defSF = _("BEFORE NAME");
		else if (defSF == "2")
			defSF = _("AFTER NAME");
		else
			defSF = _("NO");

		auto curSF = Settings::getInstance()->getString(system->getName() + ".ShowFlags");
		auto showRegionFlags = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW REGION FLAG"), false);

		showRegionFlags->addRange({
			{ _("AUTO"), "auto" },
			{ _("NO"), "0" },
			{ _("BEFORE NAME") , "1" },
			{ _("AFTER NAME"), "2" } },
			curSF);

		themeconfig->addWithDescription(_("SHOW REGION FLAG"), _("DEFAULT VALUE") + " : " + defSF, showRegionFlags);
		themeconfig->addSaveFunc([themeconfig, showRegionFlags, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".ShowFlags", showRegionFlags->getSelected()))
				themeconfig->setVariable("reloadAll", true);
		});

		// Show SaveStates
		auto defSS = Settings::getInstance()->getBool("ShowSaveStates") ? _("YES") : _("NO");
		auto curSS = Settings::getInstance()->getString(system->getName() + ".ShowSaveStates");
		auto showSaveStates = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW SAVESTATE ICON"), false);
		showSaveStates->add(_("AUTO"), "", curSS == "" || curSS == "auto");
		showSaveStates->add(_("YES"), "1", curSS == "1");
		showSaveStates->add(_("NO"), "0", curSS == "0");
		themeconfig->addWithDescription(_("SHOW SAVESTATE ICON"), _("DEFAULT VALUE") + " : " + defSS, showSaveStates);
		themeconfig->addSaveFunc([themeconfig, showSaveStates, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".ShowSaveStates", showSaveStates->getSelected()))
				themeconfig->setVariable("reloadAll", true);
		});

		// Show Manual
		auto defMM = Settings::getInstance()->getBool("ShowManualIcon") ? _("YES") : _("NO");
		auto curMM = Settings::getInstance()->getString(system->getName() + ".ShowManualIcon");
		auto showManual = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW MANUAL ICON"), false);
		showManual->add(_("AUTO"), "", curMM == "" || curMM == "auto");
		showManual->add(_("YES"), "1", curMM == "1");
		showManual->add(_("NO"), "0", curMM == "0");
		themeconfig->addWithDescription(_("SHOW MANUAL ICON"), _("DEFAULT VALUE") + " : " + defMM, showManual);
		themeconfig->addSaveFunc([themeconfig, showManual, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".ShowManualIcon", showManual->getSelected()))
				themeconfig->setVariable("reloadAll", true);
		});

		// Show Cheevos
		auto defCI = Settings::getInstance()->getBool("ShowCheevosIcon") ? _("YES") : _("NO");
		auto curCI = Settings::getInstance()->getString(system->getName() + ".ShowCheevosIcon");
		auto showCheevos = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW RETROACHIEVEMENTS ICON"), false);
		showCheevos->add(_("AUTO"), "", curCI == "" || curCI == "auto");
		showCheevos->add(_("YES"), "1", curCI == "1");
		showCheevos->add(_("NO"), "0", curCI == "0");
		themeconfig->addWithDescription(_("SHOW RETROACHIEVEMENTS ICON"), _("DEFAULT VALUE") + " : " + defCI, showCheevos);
		themeconfig->addSaveFunc([themeconfig, showCheevos, system]
			{
				if (Settings::getInstance()->setString(system->getName() + ".ShowCheevosIcon", showCheevos->getSelected()))
					themeconfig->setVariable("reloadAll", true);
			});

		// Show gun icons
		auto defGI = Settings::getInstance()->getBool("ShowGunIconOnGames") ? _("YES") : _("NO");
		auto curGI = Settings::getInstance()->getString(system->getName() + ".ShowGunIconOnGames");
		auto showGun = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW GUN ICON"), false);
		showGun->add(_("AUTO"), "", curGI == "" || curGI == "auto");
		showGun->add(_("YES"), "1", curGI == "1");
		showGun->add(_("NO"), "0", curGI == "0");
		themeconfig->addWithDescription(_("SHOW GUN ICON"), _("DEFAULT VALUE") + " : " + defGI, showGun);
		themeconfig->addSaveFunc([themeconfig, showGun, system]
			{
				if (Settings::getInstance()->setString(system->getName() + ".ShowGunIconOnGames", showGun->getSelected()))
					themeconfig->setVariable("reloadAll", true);
			});

		// Show wheel icons
		auto defWI = Settings::getInstance()->getBool("ShowWheelIconOnGames") ? _("YES") : _("NO");
		auto curWI = Settings::getInstance()->getString(system->getName() + ".ShowWheelIconOnGames");
		auto showWheel = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW WHEEL ICON"), false);
		showWheel->add(_("AUTO"), "", curWI == "" || curWI == "auto");
		showWheel->add(_("YES"), "1", curWI == "1");
		showWheel->add(_("NO"), "0", curWI == "0");
		themeconfig->addWithDescription(_("SHOW WHEEL ICON"), _("DEFAULT VALUE") + " : " + defWI, showWheel);
		themeconfig->addSaveFunc([themeconfig, showWheel, system]
			{
				if (Settings::getInstance()->setString(system->getName() + ".ShowWheelIconOnGames", showWheel->getSelected()))
					themeconfig->setVariable("reloadAll", true);
			});

		// Show trackball icons
		auto defTI = Settings::getInstance()->getBool("ShowTrackballIconOnGames") ? _("YES") : _("NO");
		auto curTI = Settings::getInstance()->getString(system->getName() + ".ShowTrackballIconOnGames");
		auto showTrackball = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW TRACKBALL ICON"), false);
		showTrackball->add(_("AUTO"), "", curTI == "" || curTI == "auto");
		showTrackball->add(_("YES"), "1", curTI == "1");
		showTrackball->add(_("NO"), "0", curTI == "0");
		themeconfig->addWithDescription(_("SHOW TRACKBALL ICON"), _("DEFAULT VALUE") + " : " + defTI, showTrackball);
		themeconfig->addSaveFunc([themeconfig, showTrackball, system]
			{
				if (Settings::getInstance()->setString(system->getName() + ".ShowTrackballIconOnGames", showTrackball->getSelected()))
					themeconfig->setVariable("reloadAll", true);
			});

		// Show spinner icons
		auto defSI = Settings::getInstance()->getBool("ShowSpinnerIconOnGames") ? _("YES") : _("NO");
		auto curSI = Settings::getInstance()->getString(system->getName() + ".ShowSpinnerIconOnGames");
		auto showSpinner = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW SPINNER ICON"), false);
		showSpinner->add(_("AUTO"), "", curSI == "" || curSI == "auto");
		showSpinner->add(_("YES"), "1", curSI == "1");
		showSpinner->add(_("NO"), "0", curSI == "0");
		themeconfig->addWithDescription(_("SHOW SPINNER ICON"), _("DEFAULT VALUE") + " : " + defSI, showSpinner);
		themeconfig->addSaveFunc([themeconfig, showSpinner, system]
			{
				if (Settings::getInstance()->setString(system->getName() + ".ShowSpinnerIconOnGames", showSpinner->getSelected()))
					themeconfig->setVariable("reloadAll", true);
			});

		// Show filenames
		auto defFn = Settings::getInstance()->getBool("ShowFilenames") ? _("YES") : _("NO");
		auto curFn = Settings::getInstance()->getString(system->getName() + ".ShowFilenames");

		auto showFilenames = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SHOW FILENAMES INSTEAD"), false);
		showFilenames->add(_("AUTO"), "", curFn == "");
		showFilenames->add(_("YES"), "1", curFn == "1");
		showFilenames->add(_("NO"), "0", curFn == "0");
		themeconfig->addWithDescription(_("SHOW FILENAMES INSTEAD"), _("DEFAULT VALUE") + " : " + defFn, showFilenames);
		themeconfig->addSaveFunc([themeconfig, showFilenames, system]
		{
			if (Settings::getInstance()->setString(system->getName() + ".ShowFilenames", showFilenames->getSelected()))
			{
				SystemData::resetSettings();
				FileData::resetSettings();

		//		themeconfig->setVariable("reloadCollections", true);
				themeconfig->setVariable("reloadAll", true);
			}
		});


		// File extensions
		if (!system->isCollection() && system->isGameSystem())
		{
			auto hiddenExts = Utils::String::split(Settings::getInstance()->getString(system->getName() + ".HiddenExt"), ';');

			auto hiddenCtrl = std::make_shared<OptionListComponent<std::string>>(mWindow, _("FILE EXTENSIONS"), true);

			for (auto ext : system->getExtensions())
			{
				std::string extid = Utils::String::toLower(Utils::String::replace(ext, ".", ""));
				hiddenCtrl->add(ext, extid, std::find(hiddenExts.cbegin(), hiddenExts.cend(), extid) == hiddenExts.cend());
			}

			themeconfig->addWithLabel(_("FILE EXTENSIONS"), hiddenCtrl);
			themeconfig->addSaveFunc([themeconfig, system, hiddenCtrl]
			{
				std::string hiddenSystems;

				std::vector<std::string> sel = hiddenCtrl->getSelectedObjects();

				for (auto ext : system->getExtensions())
				{
					std::string extid = Utils::String::toLower(Utils::String::replace(ext, ".", ""));
					if (std::find(sel.cbegin(), sel.cend(), extid) == sel.cend())
					{
						if (hiddenSystems.empty())
							hiddenSystems = extid;
						else
							hiddenSystems = hiddenSystems + ";" + extid;
					}
				}

				if (Settings::getInstance()->setString(system->getName() + ".HiddenExt", hiddenSystems))
				{
					Settings::getInstance()->saveFile();

					themeconfig->setVariable("reloadAll", true);
					themeconfig->setVariable("forceReloadGames", true);
				}
			});
		}
	}
}

void GuiMenu::openThemeConfiguration(Window* mWindow, GuiComponent* s, std::shared_ptr<OptionListComponent<std::string>> theme_set, SystemData* system)
{
	if (theme_set != nullptr && Settings::getInstance()->getString("ThemeSet") != theme_set->getSelected())
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("YOU MUST APPLY THE THEME BEFORE EDITING ITS CONFIGURATION"), _("OK")));
		return;
	}

	Window* window = mWindow;

	// (without a system it is the theme itself; with one, only what is different in it)
	const std::string systemTheme = system != nullptr ? system->getThemeFolder() : "";
	auto theme = system != nullptr ? system->getTheme() : themeToConfigure();
	if (theme == nullptr)
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("THERE IS NO THEME TO CONFIGURE HERE"), _("OK")));
		return;
	}

	auto themeconfig = new GuiSettings(mWindow, (systemTheme.empty() ? _("THEME CONFIGURATION") : _("VIEW CUSTOMIZATION")).c_str());

	auto themeSubSets = theme->getSubSets();

	std::string viewName;
	bool showGridFeatures = true;
	if (!systemTheme.empty())
	{
		auto glv = ViewController::get()->getGameListView(system);
		viewName = glv->getName();
		std::string baseType = theme->getCustomViewBaseType(viewName);

		showGridFeatures = (viewName == "grid" || baseType == "grid");
	}

	// gamelist_style
	const auto gamelist_style = addGamelistStyleOption(mWindow, themeconfig, theme, systemTheme, showGridFeatures);

	// Default grid size
	const auto mGridSize = addGridSizeOption(mWindow, themeconfig, system, theme, systemTheme, showGridFeatures);

	std::map<std::string, ThemeConfigOption> options;

	addThemeSubsets(mWindow, themeconfig, theme, themeSubSets, systemTheme, viewName, options);

	addSystemGamelistOptions(mWindow, themeconfig, system, systemTheme);

	if (systemTheme.empty())
	{
		themeconfig->addGroup(_("TOOLS"));

		themeconfig->addEntry(_("RESET CUSTOMIZATIONS"), false, [s, themeconfig, window]
		{
			themeconfig->setVariable("resetTheme", true);
			themeconfig->setVariable("reloadAll", true);
			themeconfig->close();
		});
	}

	//  theme_colorset, theme_iconset, theme_menu, theme_systemview, theme_gamelistview, theme_region,
	themeconfig->addSaveFunc([systemTheme, system, theme, themeconfig, options, gamelist_style, mGridSize, window]
	{
		bool reloadAll = false;

		for (auto option : options)
		{
			ThemeConfigOption& opt = option.second;

			std::string value;

			if (opt.component != nullptr)
			{
				value = opt.component->getSelected();

				if (!systemTheme.empty() && !value.empty())
				{
					std::string defaultValue = Settings::getInstance()->getString(opt.defaultSettingName);
					if (defaultValue.empty())
						defaultValue = theme->getDefaultSubSetValue(opt.subset);

					if (value == defaultValue)
						value = "";
				}
				else if (systemTheme.empty() && value == theme->getDefaultSubSetValue(opt.subset))
					value = "";
			}

			if (value != Settings::getInstance()->getString(option.first))
				reloadAll |= Settings::getInstance()->setString(option.first, value);
		}

		Vector2f gridSizeOverride(0, 0);

		if (mGridSize != nullptr)
		{
			std::string str = mGridSize->getSelected();
			std::string value = "";

			size_t divider = str.find('x');
			if (divider != std::string::npos)
			{
				std::string first = str.substr(0, divider);
				std::string second = str.substr(divider + 1, std::string::npos);

				gridSizeOverride = Vector2f((float)atof(first.c_str()), (float)atof(second.c_str()));
				value = Utils::String::replace(Utils::String::replace(gridSizeOverride.toString(), ".000000", ""), "0 0", "");
			}

			if (systemTheme.empty())
				reloadAll |= Settings::getInstance()->setString("DefaultGridSize", value);
		}
		else if (systemTheme.empty())
			reloadAll |= Settings::getInstance()->setString("DefaultGridSize", "");

		if (systemTheme.empty())
			reloadAll |= Settings::getInstance()->setString("GamelistViewStyle", gamelist_style == nullptr ? "" : gamelist_style->getSelected());
		else
		{
			std::string viewMode = gamelist_style == nullptr ? system->getSystemViewMode() : gamelist_style->getSelected();
			reloadAll |= system->setSystemViewMode(viewMode, gridSizeOverride);
		}

		if (themeconfig->getVariable("resetTheme"))
		{
			clearThemeSettings();
			for (const char* option : { ".FavoritesFirst", ".ShowHiddenFiles", ".IndexDirectoryDepth", ".FolderViewMode", ".ShowFilenames", ".ShowParentFolder" })
				Settings::getInstance()->clearStrings("", option);

			Settings::getInstance()->saveFile();
			std::string path = Paths::getUserEmulationStationPath() + "/themesettings/" + Settings::getInstance()->getString("ThemeSet") + ".cfg";
			if (Utils::FileSystem::exists(path))
				Utils::FileSystem::removeFile(path);
		}

		if (reloadAll || themeconfig->getVariable("reloadAll"))
		{
			if (themeconfig->getVariable("forceReloadGames"))
			{
				ViewController::reloadAllGames(window, false);
			}
			else if (systemTheme.empty())
			{
				CollectionSystemManager::get()->updateSystemsList();
				ViewController::get()->reloadAll(window);
				window->closeSplashScreen();
			}
			else
			{
				system->loadTheme();
				system->resetFilters();

				ViewController::get()->reloadSystemListViewTheme(system);
				ViewController::get()->reloadGameListView(system);
			}
		}
	});

	mWindow->pushGui(themeconfig);
}

// The icons beside the name of a game. `parent`, the menu that they are opened from, loads the lists again when it closes
void GuiMenu::openIconsSettings(GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("ICONS").c_str());
	const auto reload = [parent] { parent->setVariable("reloadAll", true); };

	s->addOptionList(_("SHOW TAGS ICONS"), { { _("BEFORE NAME"), "auto" },{ _("AFTER NAME") , "1" },{ _("NO"), "2" } }, "ShowTags", true, reload);
	s->addOptionList(_("SHOW REGION FLAG"), { { _("NO"), "auto" },{ _("BEFORE NAME") , "1" },{ _("AFTER NAME"), "2" } }, "ShowFlags", true, reload);
	s->addSwitch(_("SHOW SAVESTATE ICON"), "ShowSaveStates", true, reload);
	s->addSwitch(_("SHOW MANUAL ICON"), "ShowManualIcon", true, reload);
	s->addSwitch(_("SHOW RETROACHIEVEMENTS ICON"), "ShowCheevosIcon", true, reload);
	s->addSwitch(_("SHOW GUN ICON"), "ShowGunIconOnGames", true, reload);
	s->addSwitch(_("SHOW WHEEL ICON"), "ShowWheelIconOnGames", true, reload);
	s->addSwitch(_("SHOW TRACKBALL ICON"), "ShowTrackballIconOnGames", true, reload);
	s->addSwitch(_("SHOW SPINNER ICON"), "ShowSpinnerIconOnGames", true, reload);

	mWindow->pushGui(s);
}

// How one moves around the frontend: the screens, the library and the buttons. `parent`, the menu that it is opened from, loads the
// views again when it closes
void GuiMenu::openNavigationSettings(Window* window, GuiSettings* parent)
{
	auto s = new GuiSettings(window, _("NAVIGATION").c_str());

	if (ViewController::homeEnabled())
	{
		s->addGroup(_("HOME"));
#ifndef __ANDROID__ // (the home app starts in Home)
		s->addOptionList(_("START IN"), { { _("home"), "home" },{ _("library"), "library" } }, "StartupSection", true);
#endif
		if (GameSession::canMinimize())
			s->addOptionList(_("WHEN MINIMIZING, GO TO"), _("What is seen when you leave a game or an app without closing it."), { { _("home"), "home" },{ _("now playing"), "now-playing" } }, "MinimizedSection", true, nullptr);
		s->removeLastRowIfGroup(); // (on Android without root there is nothing to choose)
	}

	s->addGroup(_("LIBRARY"));

	// (the consoles are not known until the library is read)
	if (!SystemData::sSystemVector.empty())
	{
		const std::string sort = Settings::getInstance()->getString("SortSystems");
		const bool grouped = SystemData::IsManufacturerSupported && (sort == "manufacturer" || sort == "subgroup");

		std::string startupSystem = Settings::getInstance()->getString("StartupSystem");
		auto systems = std::make_shared<OptionListComponent<std::string>>(window, _("START ON SYSTEM"), false);
		systems->add(_("NONE"), "", startupSystem == "");
		systems->add(_("RESTORE LAST SELECTED"), "lastsystem", startupSystem == "lastsystem");

		std::string manufacturer;
		for (auto system : SystemData::sSystemVector)
		{
			if (!system->isVisible())
				continue;

			if (grouped && manufacturer != system->getSystemMetadata().manufacturer)
			{
				manufacturer = system->getSystemMetadata().manufacturer;
				systems->addGroup(manufacturer);
			}

			systems->add(system->getName(), system->getName(), startupSystem == system->getName());
		}

		if (!systems->hasSelection())
			systems->selectFirstItem();

		s->addWithLabel(_("START ON SYSTEM"), systems);
		s->addSaveFunc([systems]
		{
			if (Settings::getInstance()->setString("StartupSystem", systems->getSelected()))
				Settings::getInstance()->setString("LastSystem", "");
		});
	}

	s->addSwitch(_("START ON GAMELIST"), "StartupOnGameList", true);
	if (ViewController::homeEnabled())
		s->addSwitch(_("OPEN THE GAME INFO WITH A"), _("A shows the info of a game, with its play button, instead of launching it. Hold A for the options"), "GameInfoOnPress", true, nullptr);

	s->addSwitch(_("CHANGE CONSOLE WITH LEFT AND RIGHT"), _("In the lists of games, without going back to the consoles. L2 and R2 do it too."), "QuickSystemSelect", true, nullptr);
	s->addSwitch(_("JUMP TO ANOTHER LETTER WITH L2 AND R2"), _("In the lists of games, instead of changing console."), "QuickJumpLetter", true, nullptr);

	s->addGroup(_("BUTTONS"));

	const auto reload = [parent] { parent->setVariable("reloadAll", true); };
	const auto buttonsChanged = [reload]
	{
		InputConfig::AssignActionButtons();
		reload();
	};
	s->addSwitch(_("SWITCH CONFIRM & CANCEL BUTTONS IN EMULATIONSTATION"), _("Switches the South and East buttons in the frontend only: the games keep theirs."), "InvertButtons", true, buttonsChanged);
	s->addSwitch(_("OPEN THE SETTINGS WITH SELECT"), _("Start opens the options of the screen. When this is off, it is the other way around, as in Batocera."), "SelectOpensMenu", true, buttonsChanged);
	s->addSwitch(_("ACCESS GAME OPTIONS WITH NORTH BUTTON"), _("Switches to short-press North for Savestates & long-press South button for Game Options"), "GameOptionsAtNorth", true, reload);

	window->pushGui(s);
}

void GuiMenu::openUISettings()
{
	GuiMenu* menu = ownMenu();
	Window* window = mWindow;

	auto s = new GuiSettings(mWindow, _("USER INTERFACE SETTINGS").c_str());

	// theme set
	auto themeSets = ThemeData::getThemeSets();
	auto theme = themeToConfigure();

	s->addWithDescription(_("NAVIGATION"), _("What the buttons do in the frontend, and where it starts."), makeArrow(mWindow), [window, s] { openNavigationSettings(window, s); });

	s->addGroup(_("APPEARANCE"));

	if (!themeSets.empty())
	{
		auto selectedSet = themeSets.find(Settings::getInstance()->getString("ThemeSet"));
		if (selectedSet == themeSets.end())
			selectedSet = themeSets.begin();

		auto theme_set = std::make_shared<OptionListComponent<std::string> >(mWindow, _("THEME SET"), false);

		std::vector<std::string> themeList;
		for (auto it = themeSets.begin(); it != themeSets.end(); it++)
			themeList.push_back(it->first);

		std::sort(themeList.begin(), themeList.end(), [](const std::string& a, const std::string& b) -> bool { return Utils::String::toLower(a).compare(Utils::String::toLower(b)) < 0; });

		for (auto themeName : themeList)
			theme_set->add(themeName, themeName, themeName == selectedSet->first);

		//for (auto it = themeSets.begin(); it != themeSets.end(); it++)
		//	theme_set->add(it->first, it->first, it == selectedSet);

		s->addWithLabel(_("THEME SET"), theme_set);
		s->addSaveFunc([s, theme_set, window]
		{
			std::string oldTheme = Settings::getInstance()->getString("ThemeSet");
			if (oldTheme != theme_set->getSelected())
			{
				saveSubsetSettings();

				Settings::getInstance()->setString("ThemeSet", theme_set->getSelected());

				// theme changed without setting options, forcing options to avoid crash/blank theme
				clearThemeSettings();
				loadSubsetSettings(theme_set->getSelected());

				s->setVariable("reloadCollections", true);
				s->setVariable("reloadAll", true);
				s->setVariable("reloadGuiMenu", true);

				Scripting::fireEvent("theme-changed", theme_set->getSelected(), oldTheme);
			}
		});

		if (theme != nullptr && (theme->hasSubsets() || theme->hasView("grid")))
		{
			s->addSubMenu(_("THEME CONFIGURATION"), [this, s, theme_set]() { openThemeConfiguration(mWindow, s, theme_set); });
		}
		else if (theme != nullptr) // GameList view style only, acts like Retropie for simple themes
		{
			auto gamelist_style = std::make_shared< OptionListComponent<std::string> >(mWindow, _("GAMELIST VIEW STYLE"), false);
			std::vector<std::pair<std::string, std::string>> styles;
			styles.push_back(std::pair<std::string, std::string>("automatic", _("automatic")));

			auto mViews = theme->getViewsOfTheme();
			for (auto it = mViews.cbegin(); it != mViews.cend(); ++it)
				styles.push_back(*it);

			auto viewPreference = theme->usableView(Settings::getInstance()->getString("GamelistViewStyle"));
			if (!theme->hasView(viewPreference))
				viewPreference = "automatic";

			for (auto it = styles.cbegin(); it != styles.cend(); it++)
				gamelist_style->add(it->second, it->first, viewPreference == it->first);

			s->addWithLabel(_("GAMELIST VIEW STYLE"), gamelist_style);
			s->addSaveFunc([s, gamelist_style, window] {
				if (Settings::getInstance()->setString("GamelistViewStyle", gamelist_style->getSelected()))
				{
					s->setVariable("reloadAll", true);
					s->setVariable("reloadGuiMenu", true);
				}
			});
		}
	}

	auto fontScale = std::make_shared< OptionListComponent<std::string> >(mWindow, _("FONT SCALE"), false);
	fontScale->addRange({ { _("AUTO"), "" },{ "100%", "1.0" },{ "110%", "1.1" },{ "125%", "1.25" },{ "133%", "1.31" },{ "150%", "1.5" },{ "175%", "1.75" },{ "200%", "2" },{ "75%", "0.75" } ,{ "50%", "0.5" } },
		Settings::getInstance()->getString("FontScale"));
	s->addWithLabel(_("THEME FONT SCALE"), fontScale);
	s->addSaveFunc([s, fontScale] { if (Settings::getInstance()->setString("FontScale", fontScale->getSelected())) s->setVariable("reboot", true); });

	s->addOptionList(_("SIZE OF THE MENUS"), _("With their windows and the notifications. The larger, the easier to touch."),
		{ { "75%", "0.75" },{ "100%", "1.0" },{ "110%", "1.1" },{ "125%", "1.25" },{ "133%", "1.31" },{ "150%", "1.5" },{ "175%", "1.75" },{ "200%", "2" } }, "MenuFontScale", true, [s]
	{
		s->setVariable("reloadAll", true);
		s->setVariable("reloadGuiMenu", true);
	});

	auto fullScreenMenus = std::make_shared< OptionListComponent<std::string> >(mWindow, _("FULL SCREEN MENUS"), false);
	fullScreenMenus->addRange({ { _("AUTO"), "" },{ _("YES"), "true" },{ _("NO"), "false" } }, Settings::getInstance()->getString("FullScreenMenu"));
	s->addWithLabel(_("FULL SCREEN MENUS"), fullScreenMenus);
	s->addSaveFunc([s, fullScreenMenus] { if (Settings::getInstance()->setString("FullScreenMenu", fullScreenMenus->getSelected())) s->setVariable("reboot", true); });

	if (ViewController::homeEnabled())
		s->addOptionList(_("BUTTONS OF THE DOCK"), _("The ones at the bottom of Home. In automatic they are dark or light, as the theme, with colored icons."),
			{ { _("AUTO"), "" },{ _("COLORFUL"), "color" },{ _("DARK WITH COLORED ICONS"), "dark-color" },{ _("DARK WITH WHITE ICONS"), "dark-white" },{ _("LIGHT WITH COLORED ICONS"), "light-color" },{ _("LIGHT WITH GRAY ICONS"), "light-gray" } }, "DockStyle", true, nullptr);

	// (seen at once in the help of this menu)
	auto glyphs = s->addOptionList(_("BUTTON ICONS"), _("The ones of the help, and wherever a button is shown. If the theme has none, they show where the button is."), ButtonGlyph::sets(), "ButtonGlyphs", true, nullptr);
	glyphs->setSelectedChangedCallback([s](const std::string& set)
	{
		Settings::getInstance()->setString("ButtonGlyphs", set);
		s->updateHelpPrompts();
	});

	s->addGroup(_("DISPLAY OPTIONS"));
#ifndef __ANDROID__ // (the system has its own)
	s->addEntry(_("SCREENSAVER SETTINGS"), true, [this] { mWindow->pushGui(new GuiGeneralScreensaverOptions(mWindow)); });
#endif
	s->addOptionList(_("LIST TRANSITION"), { { _("auto"), "auto" },{ _("fade"), "fade" },{ _("slide"), "slide" },{ _("fade & slide"), "fade & slide" },{ _("instant"), "instant" } }, "TransitionStyle", true);
	s->addOptionList(_("GAME LAUNCH TRANSITION"), { { _("auto"), "auto" },{ _("fade"), "fade" },{ _("fast fade"), "fast fade" },{ _("slide"), "slide" },{ _("fast slide"), "fast slide" },{ _("instant"), "instant" } }, "GameTransitionStyle", true);
	s->addSwitch(_("ON-SCREEN HELP"), "ShowHelpPrompts", true, [s] { s->setVariable("reloadAll", true); });
	s->addSwitch(_("ON-SCREEN KEYBOARD"), "UseOSK", true);

	s->addGroup(_("INDICATORS"));
	// What is at the top of the main screens, and what is in it: the indicators of the frontend (the controllers, the clock, the
	// network, the battery), nothing, or (Android) the bar of the system made transparent, with the controllers small under it.
	// The clock and the battery are of the indicators: with the other two the rows say so when they are used. Without Home there is
	// no such bar: the clock and the battery are the ones of the lists
	{
		std::shared_ptr<OptionListComponent<std::string>> top;
		std::vector<std::pair<std::string, std::string>> tops = { { _("INDICATORS"), "indicators" }, { _("NOTHING"), "none" } };
#ifdef __ANDROID__
		tops.push_back(std::make_pair(_("TRANSPARENT BAR OF ANDROID"), std::string("system")));
#endif
		// (the bar of Android takes its strip from the screen: everything is laid out again)
		const std::string before = Settings::getInstance()->getString("TopBarMode");
		if (ViewController::homeEnabled())
			top = s->addOptionList(_("TOP OF THE SCREEN"), tops, "TopBarMode", true, [s, before]
			{
				if (before == "system" || Settings::getInstance()->getString("TopBarMode") == "system")
					s->setVariable("reloadAll", true);
			});

		Window* window = mWindow;
		const std::function<bool()> onlyIndicators = [window, top]
		{
			if (top == nullptr || top->getSelected() == "indicators")
				return false;

			window->displayNotificationMessage(top->getSelected() == "none" ? _("NOTHING IS SHOWN AT THE TOP: THIS OPTION DOES NOT APPLY") : _("THE BAR OF ANDROID SHOWS ITS OWN INDICATORS: THIS OPTION DOES NOT APPLY"));
			return true;
		};

		s->addSwitch(_("SHOW CLOCK"), "DrawClock", true)->setBlocked(onlyIndicators);
		s->addSwitch(_("SHOW CLOCK IN 12-HOUR FORMAT"), "ClockMode12", true)->setBlocked(onlyIndicators);
		s->addSwitch(_("SHOW SECONDS ON CLOCK"), "ClockSeconds", true)->setBlocked(onlyIndicators);

		if (BatteryLevelWatcher::current().hasBattery)
			s->addOptionList(_("SHOW BATTERY STATUS"), { { _("NO"), "" },{ _("ICON"), "icon" },{ _("ICON AND TEXT"), "text" } }, "ShowBattery", true)->setBlocked(onlyIndicators);
	}
	s->addOptionList(_("NOTIFICATIONS POSITION"), { { _("TOP RIGHT"), "topright" },{ _("TOP LEFT"), "topleft" } }, "OsdPosition", true);

	s->addGroup(_("GAMELIST OPTIONS"));
	s->addSwitch(_("SHOW FAVORITES ON TOP"), "FavoritesFirst", true, [s] { s->setVariable("reloadAll", true); });
	s->addSwitch(_("SHOW HIDDEN FILES"), "ShowHiddenFiles", true, [s] { s->setVariable("reloadAll", true); });
	s->addOptionList(_("SHOW FOLDERS"), { { _("always"), "always" },{ _("never") , "never" },{ _("having multiple games"), "having multiple games" } }, "FolderViewMode", true, [s] { s->setVariable("reloadAll", true); });
	s->addSwitch(_("SHOW FOLDERS FIRST"), "ShowFoldersFirst", true, [s] { s->setVariable("reloadAll", true); });
	s->addSwitch(_("SHOW '..' PARENT FOLDER"), "ShowParentFolder", true, [s] { s->setVariable("reloadAll", true); });
	s->addSwitch(_("SHOW FILENAMES INSTEAD"), "ShowFilenames", true, [s]
		{
			SystemData::resetSettings();
			FileData::resetSettings();

			s->setVariable("reloadCollections", true);
			s->setVariable("reloadAll", true);
		});
	s->addSwitch(_("IGNORE LEADING ARTICLES WHEN SORTING"), _("Ignore 'The' and 'A' if at the start."), "IgnoreLeadingArticles", true, [s] { s->setVariable("reloadAll", true); });
	s->addSwitch(_("GAME MEDIA DURING FAST SCROLLING"), "ScrollLoadMedias", true);
	if (ViewController::homeEnabled())
		s->addSwitch(_("TITLE BAR IN THE GAME INFO"), _("The name of the game and the button to go back at the top, as in the menus"), "GameInfoHeader", true, nullptr);
	s->addEntry(_("ICONS"), true, [this, s] { openIconsSettings(s); });

	s->onFinalize([s, menu, window]
	{
		if (s->getVariable("reboot"))
			askForReboot(window);

		if (s->getVariable("reloadCollections"))
			CollectionSystemManager::get()->updateSystemsList();

		if (s->getVariable("reloadAll"))
		{
			ViewController::get()->reloadAll(window);
			window->closeSplashScreen();
		}

		if (s->getVariable("reloadGuiMenu"))
			reopen(menu, window);
	});

	mWindow->pushGui(s);
}



void GuiMenu::saveSubsetSettings()
{
	std::string fileData;

	for (const auto& setting : THEME_SETTINGS)
	{
		const std::string value = Settings::getInstance()->getString(setting.second);
		if (!value.empty())
			fileData += setting.first + "=" + value + "\r";
	}

	for (const auto& setting : Settings::getInstance()->getStringMap())
		if (!setting.second.empty() && isThemeSetting(setting.first))
			fileData += setting.first + "=" + setting.second + "\r";

	std::string path = Paths::getUserEmulationStationPath() + "/themesettings";
	if (!Utils::FileSystem::exists(path))
		Utils::FileSystem::createDirectory(path);

	std::string themeSet = Settings::getInstance()->getString("ThemeSet");
	std::string fileName = path + "/" + themeSet + ".cfg";

	if (fileData.empty())
	{
		if (Utils::FileSystem::exists(fileName))
			Utils::FileSystem::removeFile(fileName);
	}
	else
		Utils::FileSystem::writeAllText(fileName, fileData);

}

void GuiMenu::loadSubsetSettings(const std::string themeName)
{
	std::string path = Paths::getUserEmulationStationPath() + "/themesettings";
	if (!Utils::FileSystem::exists(path))
		Utils::FileSystem::createDirectory(path);

	std::string fileName = path + "/" + themeName + ".cfg";
	if (!Utils::FileSystem::exists(fileName))
		return;

	std::string line;
	std::ifstream systemConf(fileName);
	if (systemConf && systemConf.is_open())
	{
		while (std::getline(systemConf, line, '\r'))
		{
			int idx = line.find("=");
			if (idx == std::string::npos || line.find("#") == 0 || line.find(";") == 0)
				continue;

			std::string name = line.substr(0, idx);
			std::string value = line.substr(idx + 1);
			if (!name.empty() && !value.empty())
			{
				auto known = std::find_if(THEME_SETTINGS.cbegin(), THEME_SETTINGS.cend(), [&name](const auto& setting) { return setting.first == name; });
				if (known != THEME_SETTINGS.cend())
					Settings::getInstance()->setString(known->second, value);
				else if (isThemeSetting(name))
					Settings::getInstance()->setString(name, value);
			}
		}
		systemConf.close();

		for (auto system : SystemData::sSystemVector)
		{
			auto defaultView = Settings::getInstance()->getString(system->getName() + ".defaultView");
			auto gridSizeOverride = Vector2f::parseString(Settings::getInstance()->getString(system->getName() + ".gridSize"));
			system->setSystemViewMode(defaultView, gridSizeOverride, false);
		}
	}
	else
		LOG(LogError) << "Unable to open " << fileName;
}
