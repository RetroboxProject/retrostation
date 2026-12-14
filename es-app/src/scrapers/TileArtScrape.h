#pragma once
#ifndef ES_APP_SCRAPERS_TILE_ART_SCRAPE_H
#define ES_APP_SCRAPERS_TILE_ART_SCRAPE_H

#include <functional>
#include <string>
#include <vector>

class FileData;
class Window;

// The pictures of the tiles of Home that come from SteamGridDB: scraped on demand, kept in
// ~/.local/share/retrobox/frontend/pictures/<system>/<name of the game>_<icon|hero|cover>.<extension>,
// and offered again (with what the game has scraped) the next time a picture is chosen for a tile.
namespace TileArtScrape
{
	struct Picture
	{
		std::string label; // what it is ("ICON", "HERO", ...)
		std::string path;
	};

	// Where the pictures of a system are kept
	std::string picturesDir(const std::string& systemName);

	// The pictures already downloaded for a game
	std::vector<Picture> savedPictures(FileData* game);

	// The user picks the game and then the picture among those of SteamGridDB (icons or heroes; box art where
	// there are no icons); it is downloaded and "onSaved" gets its path. Nothing is called if it is cancelled.
	void start(Window* window, FileData* game, const std::function<void(const std::string& path)>& onSaved);
}

#endif // ES_APP_SCRAPERS_TILE_ART_SCRAPE_H
