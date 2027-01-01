#pragma once
#ifndef ES_APP_SCRAPERS_TILE_ART_SCRAPE_H
#define ES_APP_SCRAPERS_TILE_ART_SCRAPE_H

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "MetaData.h"

class FileData;
class Window;

// The pictures of the tiles of Home that come from SteamGridDB (scraped on demand) or from a file, kept in
// ~/.local/share/retrobox/frontend/media/<system>/<name of the game>_<icon|hero|cover|image-...>.<extension>,
// and offered again (with what the game has scraped) the next time a picture is chosen for a tile.
namespace TileArtScrape
{
	struct Picture
	{
		std::string label; // what it is ("ICON", "HERO", ...)
		std::string path;
	};

	// Where the media of a system are kept (what was in "pictures" before is moved here)
	std::string mediaDir(const std::string& systemName);

	// The file of a kind of picture of a game ("icon" or "banner", a banner may be a hero; "screenshot", "media" or
	// "hero", the ones that the scrapers of games leave) if it has one, or ""
	std::string picturePath(FileData* game, const std::string& kind);
	std::string picturePath(const std::string& systemName, const std::string& gamePath, const std::string& kind);

	// The file a game has for a resource of the scrapers, be it in its gamelist or in the media folder
	std::string currentMedia(FileData* game, MetaDataId id);

	// The kind ("icon" or "banner") of a file of the media of the game; "" if it is another file
	std::string pictureKind(FileData* game, const std::string& path);

	// Deletes the pictures of a game that are in the media folder (an app that is deleted leaves none)
	void removePictures(FileData* game);

	// Deletes the pictures of the games of a system that are not among "games" (names of their files)
	void removeOrphans(const std::string& systemName, const std::set<std::string>& games);

	// The pictures already downloaded for a game
	std::vector<Picture> savedPictures(FileData* game);

	// Copies a picture of the person to the media of the game, for its tile (the one that was there of that kind goes). Its path, or ""
	std::string savePicture(FileData* game, const std::string& source);

	// The user picks the game and then the picture among those of SteamGridDB (icons or heroes; box art where
	// there are no icons); it is downloaded and "onSaved" gets its path. Nothing is called if it is cancelled.
	// "only" ("icon" or "banner") asks for that kind alone (and no box art in place of an icon)
	void start(Window* window, FileData* game, const std::function<void(const std::string& path)>& onSaved, const std::string& only = "");

	// What the apps have instead of the scrapers of games: the person picks an icon or a banner, from SteamGridDB or
	// from a file, and it is saved in the media folder as <app>_icon or <app>_banner. "onDone" is called after saving.
	void scrapeApp(Window* window, FileData* app, const std::function<void()>& onDone);
}

#endif // ES_APP_SCRAPERS_TILE_ART_SCRAPE_H
