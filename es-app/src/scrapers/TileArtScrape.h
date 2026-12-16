#pragma once
#ifndef ES_APP_SCRAPERS_TILE_ART_SCRAPE_H
#define ES_APP_SCRAPERS_TILE_ART_SCRAPE_H

#include <functional>
#include <string>
#include <vector>

class FileData;
class Window;

// The pictures of the tiles of Home that come from SteamGridDB: scraped on demand, kept in
// ~/.local/share/retrobox/frontend/media/<system>/<name of the game>_<icon|hero|cover>.<extension>,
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

	// The file of a kind of picture of a game ("icon" or "banner", a banner may be a hero; "screenshot" or "media", the
	// ones that the scrapers of games leave) if it has one, or ""
	std::string picturePath(FileData* game, const std::string& kind);

	// The kind ("icon" or "banner") of a file of the media of the game; "" if it is another file
	std::string pictureKind(FileData* game, const std::string& path);

	// The pictures already downloaded for a game
	std::vector<Picture> savedPictures(FileData* game);

	// The user picks the game and then the picture among those of SteamGridDB (icons or heroes; box art where
	// there are no icons); it is downloaded and "onSaved" gets its path. Nothing is called if it is cancelled.
	void start(Window* window, FileData* game, const std::function<void(const std::string& path)>& onSaved);
}

#endif // ES_APP_SCRAPERS_TILE_ART_SCRAPE_H
