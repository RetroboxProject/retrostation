#ifdef __ANDROID__

#include "AndroidApps.h"

#include "FileData.h"
#include "ImageIO.h"
#include "Log.h"
#include "MetaData.h"
#include "Paths.h"
#include "SystemData.h"
#include "platform/android/AndroidBridge.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <map>
#include <set>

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

	// The icon as a PNG file, made once and kept. Empty when there is none.
	std::string iconFile(const std::string& component, bool overwrite)
	{
		const std::string path = iconCacheDir() + "/" + Utils::String::replace(component, "/", "~") + ".png";
		if (!overwrite && Utils::FileSystem::exists(path))
			return path;

		std::vector<unsigned char> rgba;
		if (!AndroidBridge::loadAppIcon(component, ICON_SIZE, rgba) || rgba.size() != (size_t)ICON_SIZE * ICON_SIZE * 4)
			return "";

		Utils::FileSystem::createDirectory(iconCacheDir());
		if (!ImageIO::savePngRGBA32(path, rgba.data(), ICON_SIZE, ICON_SIZE))
			return "";

		return path;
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
		if (version == sVersion && version != -1)
			return;

		if (version == -1)
			return; // the bridge is not ready: try again next time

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

			// (when what is installed changed after the first list, an app may have a new icon)
			const std::string icon = iconFile(app.component, sVersion != -2);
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
