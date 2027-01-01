#pragma once
#ifndef ES_APP_MEDIA_LIBRARY_H
#define ES_APP_MEDIA_LIBRARY_H

#include <string>
#include <unordered_map>
#include <vector>

#include "MetaData.h"

class FileData;
class SystemData;

// Where the gamelists and the media of the games are. By default, in the media folder of the frontend, whose gamelists
// say nothing of the media: a file is the one of a game by its folder and its name.
//   media/<system>/gamelist.xml
//   media/<system>/<folders of the game>/<name of the game>/<kind>.<extension>
// Without "OwnLibrary" (compatible with Batocera), with the games: gamelist.xml in the folder of the system and the
// media in <images|videos|manuals|magazines>/<name of the game>-<kind>.<extension> under it.
// The apps are no games for anybody else: their media are always in the folder of the frontend. What is no library of
// games (<hardware>system</hardware>: the emulators, the screenshots...) keeps what it brings, in its folder.
namespace MediaLibrary
{
	// Whether the library (of a system) is in the folder of the frontend. The setting is read once: a change takes effect
	// at the next start, so that what is loaded is saved where it was read from
	bool own(const SystemData* system = nullptr);

	// The gamelist.xml of a system whose games are in "romDir"
	std::string gamelistPath(const std::string& systemName, const std::string& romDir, bool forWrite, const SystemData* system = nullptr);

	// What the files of the media of a game start with: <prefix><kind>.<extension> is the one of a kind.
	// "folder" is the one it goes to when the media are with the games
	std::string prefix(FileData* game, const std::string& folder = "images");
	std::string prefix(const std::string& systemName, const std::string& gamePath);

	// The files whose path starts with a prefix, sorted
	std::vector<std::string> files(const std::string& prefix);

	// Whether a file needs no entry in the gamelist: it is found again by where it is and its name
	bool isImplicit(const std::string& path, MetaDataId id);

	// Gives the games of a system the media that are in their folders of the frontend
	void load(SystemData* system, const std::unordered_map<std::string, FileData*>& games);

	// Whether a file is one of the media that are with the games of the system in "romDir"
	bool isRomMedia(const std::string& path, const std::string& romDir);

	// The media of a system that the other way of keeping the library left, and that no game uses
	std::vector<std::string> otherSide(SystemData* system);

	// Removes from the media of the frontend what is of no game of the system
	void removeOrphans(SystemData* system);

	// Removes files, and the folders that are left empty
	void removeFiles(const std::vector<std::string>& files);
}

#endif // ES_APP_MEDIA_LIBRARY_H
