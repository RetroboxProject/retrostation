// The tiles of Home: what is saved is what is read back, and what is wrong in their files goes without taking the rest.
//
//   tests/home-layout.sh
#include "views/HomeLayout.h"

#include "Paths.h"
#include "utils/FileSystemUtil.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using HomeLayout::Cell;
using HomeLayout::Kind;
using HomeLayout::Tile;

namespace
{
	int sChecks = 0;
	int sFailures = 0;

	void check(bool ok, const std::string& what)
	{
		sChecks++;
		if (!ok)
		{
			sFailures++;
			printf("FAILED: %s\n", what.c_str());
		}
	}

	Tile widget(Kind kind, int col, int row, int w = 1, int h = 1)
	{
		Tile tile;
		tile.kind = kind;
		tile.col = col;
		tile.row = row;
		tile.w = w;
		tile.h = h;
		return tile;
	}

	Tile shortcut(const std::string& path, int col, int row)
	{
		Tile tile = widget(Kind::Shortcut, col, row);
		tile.system = "snes";
		tile.path = path;
		return tile;
	}

	std::string dir() { return HomeLayout::tilesDir(); }

	std::string inRoms(const std::string&, const std::string& filename) { return "/roms/snes/" + filename; }

	void empty()
	{
		for (const std::string& file : Utils::FileSystem::getDirContent(dir()))
			Utils::FileSystem::removeFile(file);
	}

	void write(const std::string& name, const std::string& text)
	{
		std::ofstream(dir() + "/" + name) << text;
	}

	// Saved and read, more than once: each time it has to be the same
	std::vector<Tile> roundTrips(std::vector<Tile> tiles)
	{
		empty();
		for (int i = 0; i < 3; i++)
		{
			std::vector<std::string> removed;
			check(HomeLayout::save(dir(), tiles), "the tiles are saved");
			tiles = HomeLayout::load(dir(), inRoms, &removed);
			check(removed.empty(), "nothing that was saved is wrong");
		}
		return tiles;
	}

	void testRoundTrip()
	{
		Tile clock = widget(Kind::DigitalClock, 0, 0, 3, 1);
		clock.color = "royal-blue";
		Tile game = shortcut("/roms/snes/Game: \"One\" (Europe) #1.sfc", 3, 1);
		game.art = "/media/snes/a \"quoted\" \\ name: 1.png";

		const std::vector<Tile> tiles = roundTrips({ clock, game, widget(Kind::RandomGame, 0, 1, 2, 2) });
		check(tiles.size() == 3, "all of them come back");
		if (tiles.size() != 3)
			return;

		// (they are read by columns, and then by rows)
		check(tiles[0].kind == Kind::DigitalClock && tiles[0].w == 3 && tiles[0].h == 1 && tiles[0].color == "royal-blue", "a widget keeps its size and color");
		check(tiles[1].kind == Kind::RandomGame && tiles[1].col == 0 && tiles[1].row == 1, "a widget keeps its place");
		check(tiles[2].sameShortcut(game.system, game.path), "a game keeps its file: " + tiles[2].path);
		check(tiles[2].art == game.art, "a game keeps its picture: " + tiles[2].art);
	}

	void testRemoved()
	{
		roundTrips({ widget(Kind::DigitalClock, 0, 0), widget(Kind::Date, 1, 0) });
		check(HomeLayout::save(dir(), { widget(Kind::Date, 1, 0) }), "the tiles are saved");
		const std::vector<Tile> tiles = HomeLayout::load(dir(), inRoms);
		check(tiles.size() == 1 && tiles[0].kind == Kind::Date, "a tile that was taken out does not come back");
	}

	void testWrongFiles()
	{
		roundTrips({ widget(Kind::DigitalClock, 0, 0, 2, 1) });
		write("widget-now-playing.yml", "type: widget\nname: now-playing\nwidth: 2\nheight: 1\norig: [0, 1]\n");
		write("bad-text.yml", "this is not a tile\n");
		write("bad-place.yml", "type: widget\nname: date\nwidth: 1\nheight: 1\norig: [0, 3]\n");
		write("over-the-clock.yml", "type: widget\nname: continue\nwidth: 1\nheight: 1\norig: [1, 0]\n");

		std::vector<std::string> removed;
		const std::vector<Tile> tiles = HomeLayout::load(dir(), inRoms, &removed);
		check(tiles.size() == 1 && tiles[0].kind == Kind::DigitalClock, "the one that is right stays");
		check(removed.size() == 3, "the ones that are wrong are told, and the widget that there is no more is not");
		check(Utils::FileSystem::getDirContent(dir()).size() == 1, "and the files of all of them are gone");
	}

	void testUnreadFiles()
	{
		roundTrips({ widget(Kind::DigitalClock, 0, 0) });
		check(symlink("/nowhere/tile.yml", (dir() + "/not-there.yml").c_str()) == 0, "a file that cannot be opened is made");
		check(mkdir((dir() + "/not-read.yml").c_str(), 0755) == 0, "and one that cannot be read");

		std::vector<std::string> removed;
		const std::vector<Tile> tiles = HomeLayout::load(dir(), inRoms, &removed);
		check(tiles.size() == 1 && removed.empty(), "a file that cannot be read is not taken for a wrong one");
		HomeLayout::save(dir(), tiles);
		check(Utils::FileSystem::getDirContent(dir()).size() == 3, "and it stays when the tiles are saved");
	}

	void testPlaces()
	{
		std::vector<Tile> tiles = { widget(Kind::DigitalClock, 0, 0, 2, 2), widget(Kind::Date, -1, -1), widget(Kind::Continue, 1, 1) };
		std::vector<Cell> cells = HomeLayout::place(tiles);
		check(cells[0].col == 0 && cells[0].row == 0, "a tile goes where it says");
		check(cells[1].col == 0 && cells[1].row == 2, "one with no place goes to the first that is free");
		check(cells[2].col != 1 || cells[2].row != 1, "one whose place is taken goes to another");

		HomeLayout::fix(tiles);
		check(HomeLayout::relocate(tiles, 1, 0, 0), "a tile can be put over another");
		cells = HomeLayout::place(tiles);
		check(cells[1].col == 0 && cells[1].row == 0, "it gets the place");
		check(cells[0].col != 0 || cells[0].row != 0, "and the other one moves");
		check(!HomeLayout::relocate(tiles, 0, 0, HomeLayout::ROWS - 1), "a tile does not go out of the grid");
		check(!HomeLayout::relocate(tiles, 0, HomeLayout::MAX_COLUMNS - 1, 0), "by the end either");
	}
}

int main()
{
	testRoundTrip();
	testRemoved();
	testWrongFiles();
	testUnreadFiles();
	testPlaces();

	printf("%s: %d of %d\n", sFailures == 0 ? "ok" : "FAILED", sChecks - sFailures, sChecks);
	return sFailures == 0 ? 0 : 1;
}
