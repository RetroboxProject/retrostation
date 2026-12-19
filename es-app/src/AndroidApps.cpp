#ifdef __ANDROID__

#include "AndroidApps.h"

#include "CacheMaker.h"
#include "FileData.h"
#include "ImageIO.h"
#include "Log.h"
#include "MetaData.h"
#include "Paths.h"
#include "SystemData.h"
#include "platform/android/AndroidBridge.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/AppsView.h"
#include "views/HomeView.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <thread>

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
			}

			entry->setMetadata(MetaDataId::Name, app.label);

			const std::string icon = iconFile(app.component, app.stamp);
			if (!icon.empty())
			{
				entry->setMetadata(MetaDataId::Image, icon);
				entry->setMetadata(MetaDataId::Thumbnail, icon);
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
		if (sSystem == nullptr || sIcons.finished() == sIconsSeen)
			return;

		// icons were made: the apps get them, and what shows the apps draws them again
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
}

#endif // __ANDROID__
