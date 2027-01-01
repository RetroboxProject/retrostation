#include "MediaLibrary.h"

#include <algorithm>
#include <map>
#include <set>

#include "FileData.h"
#include "Paths.h"
#include "Settings.h"
#include "SystemData.h"
#include "scrapers/TileArtScrape.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/AppsView.h"

namespace
{
	bool isApps(const std::string& systemName)
	{
		const std::vector<std::string>& apps = AppsView::appSystems();
		return std::find(apps.cbegin(), apps.cend(), systemName) != apps.cend();
	}

	bool isLibraryOfGames(const SystemData* system)
	{
		return system == nullptr || system->getSystemMetadata().hardwareType != "system";
	}

	// Whether the media of a system are in the folder of the frontend
	bool inFrontend(const std::string& systemName, const SystemData* system)
	{
		return isApps(systemName) || MediaLibrary::own(system);
	}

	std::string prefixOf(const std::string& systemName, const SystemData* system, const std::string& romDir, const std::string& gamePath, const std::string& folder)
	{
		const std::string name = Utils::FileSystem::getStem(gamePath);
		if (!inFrontend(systemName, system))
			return romDir + "/" + folder + "/" + name + "-";

		bool inside = false;
		const std::string relative = Utils::FileSystem::removeCommonPath(gamePath, romDir, inside);
		const std::string subfolders = inside ? Utils::FileSystem::getParent(relative) : "";

		return TileArtScrape::mediaDir(systemName) + "/" + (subfolders.empty() ? "" : subfolders + "/") + name + "/";
	}

	// A file that is not a list of games or a note
	bool isMedia(const std::string& path)
	{
		const std::string extension = Utils::FileSystem::getLowerExtension(path);
		return extension != ".txt" && extension != ".xml" && extension != ".old" && !Utils::FileSystem::isDirectory(path);
	}

	std::vector<FileData*> entries(SystemData* system)
	{
		return system->getRootFolder()->getFilesRecursive(GAME | FOLDER, false, nullptr, false);
	}
}

bool MediaLibrary::own(const SystemData* system)
{
	static const bool own = Settings::getInstance()->getBool("OwnLibrary");
	return own && isLibraryOfGames(system);
}

std::string MediaLibrary::gamelistPath(const std::string& systemName, const std::string& romDir, bool forWrite, const SystemData* system)
{
	std::string path = romDir + "/gamelist.xml";

	if (own(system))
		path = TileArtScrape::mediaDir(systemName) + "/gamelist.xml";
	else if (!Utils::FileSystem::exists(path))
	{
		const std::string local = Paths::getUserEmulationStationPath() + "/gamelists/" + systemName + "/gamelist.xml";
		if (Utils::FileSystem::exists(local))
			return local;
	}

	if (forWrite)
		Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(path));

	return path;
}

std::string MediaLibrary::prefix(FileData* game, const std::string& folder)
{
	FileData* source = game->getSourceFileData();
	return prefixOf(source->getSystemName(), source->getSystem(), source->getSystem()->getStartPath(), source->getPath(), folder);
}

std::string MediaLibrary::prefix(const std::string& systemName, const std::string& gamePath)
{
	// (a system that is not read yet: the folder of the game does for the one of its system)
	SystemData* system = SystemData::getSystem(systemName);
	return prefixOf(systemName, system, system != nullptr ? system->getStartPath() : Utils::FileSystem::getParent(gamePath), gamePath, "images");
}

std::vector<std::string> MediaLibrary::files(const std::string& prefix)
{
	std::vector<std::string> ret;
	for (const std::string& file : Utils::FileSystem::getDirContent(Utils::FileSystem::getParent(prefix + "x")))
		if (Utils::String::startsWith(file, prefix))
			ret.push_back(file);

	std::sort(ret.begin(), ret.end());
	return ret;
}

bool MediaLibrary::isImplicit(const std::string& path, MetaDataId id)
{
	return own() && Utils::String::startsWith(path, TileArtScrape::mediaDir("")) && Utils::FileSystem::getStem(path) == mediaFileName(id);
}

void MediaLibrary::load(SystemData* system, const std::unordered_map<std::string, FileData*>& games)
{
	const std::string dir = TileArtScrape::mediaDir(system->getName());
	if (!own() || !inFrontend(system->getName(), system) || !Utils::FileSystem::isDirectory(dir))
		return;

	// the kinds that a game has in its metadata (the others are looked for when they are needed), by the name of their file
	std::map<std::string, MetaDataId> kinds;
	for (const auto& mdd : MetaDataList::getMDD())
		if (mdd.type == MetaDataType::MD_PATH && !*frontendMediaKind(mdd.id))
			kinds[mediaFileName(mdd.id)] = mdd.id;

	// (games with the same name in a folder, as a disc and its playlist, share their media)
	std::unordered_multimap<std::string, FileData*> folders;
	for (const auto& game : games)
		folders.emplace(prefixOf(system->getName(), system, system->getStartPath(), game.second->getPath(), ""), game.second);

	for (const std::string& file : Utils::FileSystem::getDirContent(dir, true))
	{
		const auto kind = kinds.find(Utils::FileSystem::getStem(file));
		if (kind == kinds.cend() || !isMedia(file))
			continue;

		const auto range = folders.equal_range(Utils::FileSystem::getParent(file) + "/");
		for (auto it = range.first; it != range.second; ++it)
		{
			MetaDataList& metadata = it->second->getMetadata();
			if (!metadata.get(kind->second).empty()) // (what the gamelist says goes first)
				continue;

			const bool changed = metadata.wasChanged();
			metadata.set(kind->second, file);
			if (!changed)
				metadata.resetChangedFlag();
		}
	}
}

bool MediaLibrary::isRomMedia(const std::string& path, const std::string& romDir)
{
	const std::string folder = Utils::FileSystem::getParent(path);
	const std::string name = Utils::String::toLower(Utils::FileSystem::getFileName(folder));
	if (name != "images" && name != "videos" && name != "manuals" && name != "magazines" && name != "downloaded_images" && name != "downloaded_videos")
		return false;

	const std::string above = Utils::FileSystem::getParent(folder);
	return (above == romDir || Utils::FileSystem::getFileName(above) == "media") && isMedia(path);
}

std::vector<std::string> MediaLibrary::otherSide(SystemData* system)
{
	std::vector<std::string> ret;
	if (!system->isGameSystem() || system->isCollection() || (!Settings::HiddenSystemsShowGames() && !system->isVisible()))
		return ret;

	// (the apps have one place only, and the games of an image viewer are pictures)
	if (!isLibraryOfGames(system) || isApps(system->getName()) || system->hasPlatformId(PlatformIds::IMAGEVIEWER))
		return ret;

	std::set<std::string> used;
	for (FileData* game : entries(system))
	{
		used.insert(Utils::FileSystem::getCanonicalPath(game->getPath()));
		for (const auto& mdd : MetaDataList::getMDD())
			if (mdd.type == MetaDataType::MD_PATH)
				used.insert(Utils::FileSystem::getCanonicalPath(game->getMetadata(mdd.id)));
	}

	const std::string romDir = system->getStartPath();
	for (const std::string& file : Utils::FileSystem::getDirContent(own() ? romDir : TileArtScrape::mediaDir(system->getName()), true))
		if ((own() ? isRomMedia(file, romDir) : isMedia(file)) && used.count(Utils::FileSystem::getCanonicalPath(file)) == 0)
			ret.push_back(file);

	return ret;
}

void MediaLibrary::removeOrphans(SystemData* system)
{
	if (!inFrontend(system->getName(), system))
		return;

	std::set<std::string> folders;
	for (FileData* game : entries(system))
		folders.insert(prefix(game));

	std::vector<std::string> orphans;
	for (const std::string& file : Utils::FileSystem::getDirContent(TileArtScrape::mediaDir(system->getName()), true))
		if (isMedia(file) && folders.count(Utils::FileSystem::getParent(file) + "/") == 0)
			orphans.push_back(file);

	removeFiles(orphans);
}

void MediaLibrary::removeFiles(const std::vector<std::string>& files)
{
	for (const std::string& file : files)
	{
		Utils::FileSystem::removeFile(file);
		Utils::FileSystem::removeDirectory(Utils::FileSystem::getParent(file)); // (only goes if it is empty)
	}
}
