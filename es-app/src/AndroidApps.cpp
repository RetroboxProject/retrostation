#ifdef __ANDROID__

#include "AndroidApps.h"

#include "CacheMaker.h"
#include "CollectionSystemManager.h"
#include "FileData.h"
#include "ImageIO.h"
#include "Library.h"
#include "LocaleES.h"
#include "MediaLibrary.h"
#include "Log.h"
#include "MetaData.h"
#include "Paths.h"
#include "RomsFolder.h"
#include "SystemData.h"
#include "scrapers/TileArtScrape.h"
#include "platform/android/AndroidBridge.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "guis/GuiGameOptions.h"
#include "views/AppsView.h"
#include "views/ViewController.h"
#include "views/HomeView.h"

#include <algorithm>
#include <atomic>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <pugixml.hpp>

namespace
{
	// Where the paths of the entries are: nothing is there, it is only a place to hang them from
	const char* const START_PATH = "/android-apps";

	// What the icons are asked for: the tiles of Home and the drawer draw them at this size or less
	const int ICON_SIZE = 192;

	SystemData* sSystem = nullptr;
	int sVersion = -2;

	std::map<std::string, FileData*> sByComponent; // every entry that was made
	std::set<std::string> sInstalled;              // the components that are there now
	std::vector<FileData*> sList;                  // the entries of those, sorted by name

	// The icon and the name of each app, by its component. They are asked for from the threads that read the library too.
	// A name is not taken out once it is there: what labelOf gave stays valid
	std::map<std::string, std::string> sIconFiles;
	std::map<std::string, std::string> sLabels;
	std::mutex sAppDataLock;

	std::set<std::string> sForgotten; // the components whose pictures were taken away (once is enough)
	std::set<std::string> sKnown; // the components of the last run that were installed: what is not there now is looked for
	std::set<std::string> sHidden; // the apps hidden from the drawer: they have no gamelist that keeps it

	// "com.example/.Main" -> "/android-apps/com.example~.Main": a path is not allowed a slash inside a name
	std::string pathOf(const std::string& component)
	{
		return std::string(START_PATH) + "/" + Utils::String::replace(component, "/", "~");
	}

	std::string iconCacheDir()
	{
		return Paths::getUserEmulationStationPath() + "/cache/android-apps";
	}

	// The icons are PNG files of the cache folder, made one by one in a thread of their own (the same way as the
	// thumbnails of the screenshots): the first time, an app is listed without its icon, and gets it when it is made
	CacheMaker sIcons;
	unsigned int sIconsSeen = 0;

	// (the stamp of the app is in the name: an app that is updated gets its icon made again)
	std::string iconPath(const std::string& component, const std::string& stamp)
	{
		return iconCacheDir() + "/" + Utils::String::replace(component, "/", "~") + "." + stamp + ".png";
	}

	// The path of the icon when it is made, empty while it is not (or when it can not be)
	std::string iconFile(const std::string& component, const std::string& stamp)
	{
		const std::string path = iconPath(component, stamp);

		const CacheMaker::State state = sIcons.request(path, [component](const std::string& destination)
		{
			std::vector<unsigned char> rgba;
			if (!AndroidBridge::loadAppIcon(component, ICON_SIZE, rgba) || rgba.size() != (size_t)ICON_SIZE * ICON_SIZE * 4)
				return false;

			return ImageIO::savePngRGBA32(destination, rgba.data(), ICON_SIZE, ICON_SIZE);
		});

		return state == CacheMaker::State::Ready ? path : "";
	}

	// What was installed the last time, kept in a file: an app that is removed while the frontend is not running
	// has still to lose its pictures and its tile when it is back
	std::string knownFile()
	{
		return iconCacheDir() + "/installed.txt";
	}

	// (it is something the person chose: not in the cache)
	std::string hiddenFile()
	{
		return Paths::getUserEmulationStationPath() + "/android-hidden-apps.txt";
	}

	// A set of components in a file, one a line
	void loadSet(const std::string& path, std::set<std::string>& components)
	{
		std::ifstream file(path);
		std::string line;
		while (std::getline(file, line))
			if (!line.empty())
				components.insert(line);
	}

	void saveSet(const std::string& path, const std::set<std::string>& components)
	{
		Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(path));

		std::ofstream file(path, std::ios::trunc);
		for (const std::string& component : components)
			file << component << "\n";
	}

	const char* const MARKED_SYSTEM = "androidapps";
	const char* const MARKED_EXTENSION = ".androidapp";

	// "com.example~.Main" (the name of the file, without its extension) -> "com.example/.Main"
	std::string componentOfStem(const std::string& stem)
	{
		return Utils::String::replace(stem, "~", "/");
	}

	// It was uninstalled. A name that is not in the list may be an app that is only being updated (or one that has no launcher
	// for a moment, or that only has widgets), so the system is asked
	bool isGone(const std::string& component)
	{
		return sInstalled.count(component) == 0 && AndroidBridge::run("android-installed " + component) == AndroidBridge::RESULT_NOT_FOUND;
	}

	// The app of a tile of Home: a shortcut to it (from the drawer, or as a game) or one of its widgets. Empty when it is of no app
	std::string componentOfTile(const HomeLayout::Tile& tile)
	{
		if (tile.kind == HomeLayout::Kind::AndroidWidget)
			return tile.provider;

		if (tile.kind == HomeLayout::Kind::Shortcut && tile.system == sSystem->getName())
			return componentOfStem(Utils::FileSystem::getFileName(tile.path));

		if (tile.kind == HomeLayout::Kind::Shortcut && tile.system == MARKED_SYSTEM)
			return componentOfStem(Utils::FileSystem::getStem(tile.path));

		return "";
	}
}

namespace AndroidApps
{
	SystemData* system()
	{
		if (sSystem != nullptr)
			return sSystem;

		SystemMetadata meta;
		meta.name = "apps";
		meta.fullName = "Apps";
		meta.themeFolder = "apps";
		meta.releaseYear = 0;

		// A start path that does not exist: the constructor reads nothing
		SystemEnvironmentData* env = new SystemEnvironmentData();
		env->mStartPath = START_PATH;
		env->mLaunchCommand = "";

		sSystem = new SystemData(meta, env, nullptr, false, false, false);
		return sSystem;
	}

	void refresh()
	{
		const int version = AndroidBridge::appsVersion();
		if (version == -1)
			return; // the bridge is not ready: try again next time

		// (the icons that were made since are given to their apps too)
		const unsigned int icons = sIcons.finished();
		if (version == sVersion && icons == sIconsSeen)
			return;

		sIconsSeen = icons;

		SystemData* apps = system();
		FolderData* root = apps->getRootFolder();

		const bool changed = version != sVersion;
		const bool firstTime = sVersion == -2;
		if (firstTime)
		{
			loadSet(knownFile(), sKnown);
			loadSet(hiddenFile(), sHidden);
		}

		sInstalled.clear();
		sList.clear();

		for (const AndroidBridge::AppInfo& app : AndroidBridge::listApps())
		{
			sInstalled.insert(app.component);

			FileData*& entry = sByComponent[app.component];
			if (entry == nullptr)
			{
				entry = new FileData(GAME, pathOf(app.component), apps);
				root->addChild(entry);

				if (sHidden.count(app.component) != 0)
					entry->setMetadata(MetaDataId::Hidden, "true");
			}

			entry->setMetadata(MetaDataId::Name, app.label);
			{
				std::lock_guard<std::mutex> lock(sAppDataLock);
				std::string& label = sLabels[app.component];
				if (label != app.label)
					label = app.label;
			}

			const std::string icon = iconFile(app.component, app.stamp);
			if (!icon.empty())
			{
				entry->setMetadata(MetaDataId::Image, icon);
				entry->setMetadata(MetaDataId::Thumbnail, icon);

				std::lock_guard<std::mutex> lock(sAppDataLock);
				sIconFiles[app.component] = icon;
			}

			sList.push_back(entry);
		}

		std::vector<std::pair<std::string, FileData*>> keyed;
		for (FileData* entry : sList)
			keyed.emplace_back(Utils::String::toLower(entry->getName()), entry);

		std::sort(keyed.begin(), keyed.end(), [](const std::pair<std::string, FileData*>& a, const std::pair<std::string, FileData*>& b)
		{
			return a.first < b.first;
		});

		for (size_t i = 0; i < keyed.size(); i++)
			sList[i] = keyed[i].second;

		sVersion = version;
		LOG(LogInfo) << "AndroidApps: " << sList.size() << " apps";

		// An app that is gone takes with it its pictures, and all the tiles of Home that are of it
		if (!sInstalled.empty())
		{
			std::set<std::string> candidates = sKnown;
			for (const auto& entry : sByComponent)
				candidates.insert(entry.first);

			for (const std::string& component : candidates)
			{
				if (sForgotten.count(component) == 0 && isGone(component))
				{
					FileData*& entry = sByComponent[component];
					if (entry == nullptr)
					{
						entry = new FileData(GAME, pathOf(component), apps);
						root->addChild(entry);
					}

					LOG(LogInfo) << "AndroidApps: " << component << " is gone: its pictures are taken away";
					TileArtScrape::removePictures(entry);
					sForgotten.insert(component);

					// a game made of it goes too (taking it out of the list does not uninstall anything: it is gone already)
					SystemData* marked = SystemData::getSystem(MARKED_SYSTEM);
					if (marked != nullptr)
						for (FileData* game : marked->getRootFolder()->getFilesRecursive(GAME))
							if (componentOfMarked(game) == component)
								GuiGameOptions::deleteGame(game);
				}
			}

			// (an app that came back is not forgotten any more)
			for (const std::string& component : sInstalled)
				sForgotten.erase(component);

			sKnown = sInstalled;
			saveSet(knownFile(), sKnown);

			if (changed)
				HomeView::removeTiles([](const HomeLayout::Tile& tile)
				{
					const std::string component = componentOfTile(tile);
					return !component.empty() && isGone(component);
				});
		}
	}

	std::vector<FileData*> installed()
	{
		refresh();
		return sList;
	}

	int version()
	{
		return AndroidBridge::appsVersion();
	}

	void update()
	{
		// (they are of no use until something shows an app, or a game that is one)
		const int current = version();
		if (current == -1 || (sSystem == nullptr && SystemData::getSystem(MARKED_SYSTEM) == nullptr) || (current == sVersion && sIcons.finished() == sIconsSeen))
			return;

		// icons were made, or the apps are not the same: what shows them draws them again
		refresh();
		HomeView::invalidate(false);
		AppsView::invalidate();
	}

	namespace
	{
		std::mutex sWallpaperMutex;
		std::string sWallpaper;
		std::atomic<int> sWallpaperVersion(0);
		std::atomic<bool> sWallpaperAsked(false);
		std::atomic<bool> sWallpaperRunning(false);
	}

	void refreshSystemWallpaper()
	{
		sWallpaperAsked = true;

		// one at a time: the export takes a moment
		if (sWallpaperRunning.exchange(true))
			return;

		std::thread([]()
		{
			const std::string directory = Paths::getUserEmulationStationPath() + "/cache";
			Utils::FileSystem::createDirectory(directory);

			const std::string path = AndroidBridge::systemWallpaper(directory);
			if (!path.empty())
			{
				Utils::FileSystem::forgetFile(path); // asked about before it was there, maybe

				std::lock_guard<std::mutex> lock(sWallpaperMutex);
				if (path != sWallpaper)
				{
					sWallpaper = path;
					sWallpaperVersion++;
				}
			}
			else
				LOG(LogDebug) << "AndroidApps: the wallpaper of the system could not be exported";

			sWallpaperRunning = false;
		}).detach();
	}

	std::string systemWallpaper()
	{
		if (!sWallpaperAsked)
			refreshSystemWallpaper();

		std::lock_guard<std::mutex> lock(sWallpaperMutex);
		return sWallpaper;
	}

	int systemWallpaperVersion()
	{
		return sWallpaperVersion;
	}

	std::string componentOf(const FileData* file)
	{
		if (file == nullptr || file->getSystem() != sSystem || sSystem == nullptr)
			return "";

		for (const auto& entry : sByComponent)
			if (entry.second == file)
				return entry.first;

		return "";
	}

	bool launch(const FileData* file)
	{
		const std::string component = componentOf(file);
		if (component.empty())
			return false;

		LOG(LogInfo) << "AndroidApps: launching " << component;
		return AndroidBridge::run("android-launch " + component) == 0;
	}

	void saveHidden(const FileData* app)
	{
		const std::string component = componentOf(app);
		if (component.empty())
			return;

		if (app->getHidden())
			sHidden.insert(component);
		else
			sHidden.erase(component);

		saveSet(hiddenFile(), sHidden);
	}

	const char* markedSystemName()
	{
		return MARKED_SYSTEM;
	}

	bool isMarkedGame(const FileData* file)
	{
		return file != nullptr && file->getSystemName() == MARKED_SYSTEM;
	}

	std::string componentOfMarked(const FileData* file)
	{
		if (!isMarkedGame(file))
			return "";

		return componentOfStem(Utils::FileSystem::getStem(file->getPath()));
	}

	std::string iconOf(const FileData* game)
	{
		const std::string component = componentOfMarked(game);
		if (component.empty())
			return "";

		std::lock_guard<std::mutex> lock(sAppDataLock);
		const auto icon = sIconFiles.find(component);
		return icon != sIconFiles.cend() ? icon->second : "";
	}

	const std::string& labelOf(const FileData* game)
	{
		static const std::string none;

		const std::string component = componentOfMarked(game);
		if (component.empty())
			return none;

		std::lock_guard<std::mutex> lock(sAppDataLock);
		const auto label = sLabels.find(component);
		return label != sLabels.cend() ? label->second : none;
	}

	std::set<std::string> markedComponents()
	{
		// (by their files: the library may not have been read yet)
		std::set<std::string> components;

		const std::string roms = RomsFolder::current();
		if (!roms.empty())
			for (const std::string& file : Utils::FileSystem::getDirContent(roms + "/" + MARKED_SYSTEM))
				if (Utils::FileSystem::getExtension(file) == MARKED_EXTENSION)
					components.insert(componentOfStem(Utils::FileSystem::getStem(file)));

		return components;
	}

	// Only the new game is read: the other systems and what is on the screen stay as they are
	static void addToLibrary(const std::string& path, FileData* app)
	{
		if (Library::pending())
			return; // (they are still to be read, or being read behind: it begins again by itself)

		SystemData* games = SystemData::getSystem(MARKED_SYSTEM);
		const bool isNew = games == nullptr;
		FileData* game = nullptr;

		if (isNew)
		{
			// the first one: its system is read, from the file and the entry just written
			games = SystemData::loadSystem(MARKED_SYSTEM);
			if (games == nullptr)
				return;

			SystemData::sSystemVector.push_back(games);
			CollectionSystemManager::get()->updateSystemsList();
			game = games->getRootFolder()->FindByPath(path);
		}
		else
		{
			game = new FileData(GAME, path, games);
			game->setMetadata(MetaDataId::Name, app->getName());
			game->setMetadata(MetaDataId::Hidden, app->getHidden() ? "true" : "false");
			games->getRootFolder()->addChild(game);
		}

		if (game != nullptr)
			CollectionSystemManager::get()->refreshCollectionSystems(game);

		ViewController::get()->systemChanged(games, isNew);
	}

	bool mark(FileData* app, std::string& error)
	{
		const std::string component = componentOf(app);
		if (component.empty())
		{
			error = "NOT AN APP";
			return false;
		}

		const std::string roms = RomsFolder::current();
		if (roms.empty())
		{
			error = _("CHOOSE THE FOLDER OF THE ROMS FIRST");
			return false;
		}

		const std::string directory = roms + "/" + MARKED_SYSTEM;
		const std::string fileName = Utils::String::replace(component, "/", "~") + MARKED_EXTENSION;
		Utils::FileSystem::createDirectory(directory);

		// the file of the game: what is in it is only for whoever looks (the component is in its name)
		{
			std::ofstream file(directory + "/" + fileName, std::ios::trunc);
			file << component << "\n";
			if (!file)
			{
				error = _("THE GAME COULD NOT BE WRITTEN") + ":\n" + directory;
				return false;
			}
		}

		// the icon that was chosen for the app goes with the game (the one the app comes with needs no copy: see iconOf)
		const std::string icon = TileArtScrape::picturePath(app, "icon");
		if (!icon.empty())
		{
			const std::string copy = MediaLibrary::prefix(MARKED_SYSTEM, directory + "/" + fileName) + "icon" + Utils::FileSystem::getExtension(icon);
			Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(copy));
			Utils::FileSystem::copyFile(icon, copy);
		}

		// its entry in the gamelist, written here: the games are loaded again after, and read it
		const std::string listFile = MediaLibrary::gamelistPath(MARKED_SYSTEM, directory, true);
		pugi::xml_document doc;
		doc.load_file(listFile.c_str());

		pugi::xml_node root = doc.child("gameList");
		if (!root)
			root = doc.append_child("gameList");

		const std::string path = "./" + fileName;
		for (pugi::xml_node game = root.child("game"); game; )
		{
			pugi::xml_node next = game.next_sibling("game");
			if (path == game.child("path").text().as_string())
				root.remove_child(game);
			game = next;
		}

		pugi::xml_node entry = root.append_child("game");
		entry.append_child("path").text().set(path.c_str());
		entry.append_child("name").text().set(app->getName().c_str());
		if (app->getHidden()) // (from now on the game is what is hidden or not)
			entry.append_child("hidden").text().set("true");

		if (!doc.save_file(listFile.c_str(), "\t"))
		{
			error = _("THE GAME COULD NOT BE WRITTEN") + ":\n" + listFile;
			return false;
		}

		Utils::FileSystem::FileSystemCache::reset();
		LOG(LogInfo) << "AndroidApps: " << component << " is a game now (" << listFile << ")";

		addToLibrary(directory + "/" + fileName, app);
		return true;
	}

	void onMarkedDeleted(FileData* game)
	{
		if (!isMarkedGame(game))
			return;

		// (hidden or shown as a game, it stays so in the drawer)
		const auto app = sByComponent.find(componentOfMarked(game));
		if (app != sByComponent.end())
		{
			app->second->setMetadata(MetaDataId::Hidden, game->getHidden() ? "true" : "false");
			saveHidden(app->second);
		}

		AppsView::invalidate();
	}

	// A screen of Android about an app, that is in the drawer or is a game
	static bool openScreen(const std::string& command, const FileData* file)
	{
		const std::string component = isMarkedGame(file) ? componentOfMarked(file) : componentOf(file);
		if (component.empty())
			return false;

		system(); // (from now on the apps are watched, even if the drawer was never open: this one may be uninstalled there)

		LOG(LogInfo) << "AndroidApps: " << command << " " << component;
		return AndroidBridge::run(command + " " + component) == 0;
	}

	bool showInfo(const FileData* file)
	{
		return openScreen("android-app-info", file);
	}

	bool uninstall(const FileData* file)
	{
		return openScreen("android-uninstall", file);
	}
}

#endif // __ANDROID__
