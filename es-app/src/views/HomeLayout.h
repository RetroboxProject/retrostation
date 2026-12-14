#pragma once
#ifndef ES_APP_VIEWS_HOME_LAYOUT_H
#define ES_APP_VIEWS_HOME_LAYOUT_H

#include <string>
#include <vector>

// The model of the Home tab's dashboard: tiles of 1x1 up to 3x3 cells on a grid with a fixed number
// of rows that grows to the right, saved in the setting "HomeTiles" of es_settings.cfg. No drawing here.
namespace HomeLayout
{
	enum class Kind
	{
		Shortcut,     // an app or a game: `system` and `path` tell which
		DigitalClock,
		AnalogClock,
		Date,
		NowPlaying    // what is running: always one, it can be moved and resized but not removed
	};

	struct Tile
	{
		Tile() : kind(Kind::DigitalClock), w(1), h(1) {}

		Kind kind;
		std::string system; // shortcuts only
		std::string path;   // shortcuts only
		std::string art;    // the picture of the game chosen for the tile (a file of its media); empty: the usual one
		int w, h;

		bool sameShortcut(const std::string& otherSystem, const std::string& otherPath) const
		{
			return kind == Kind::Shortcut && system == otherSystem && path == otherPath;
		}
	};

	struct Cell
	{
		int col, row, w, h;
	};

	enum class Direction { Left, Right, Up, Down };

	static const int ROWS = 3;
	static const int MAX_SIZE = 3;

	// What is shown when nothing has been saved yet
	std::vector<Tile> defaults();

	// The text kept in the setting: `kind|system|path|w|h[|art]` entries joined by ';' (the separators and '%' inside a value are escaped; `art` is left out when empty)
	std::string serialize(const std::vector<Tile>& tiles);
	std::vector<Tile> parse(const std::string& text);

	// Size limits: a tile is between 1x1 and MAX_SIZE x min(MAX_SIZE, ROWS)
	void clampSize(Tile& tile);

	// The now playing tile is at most twice as wide as tall, or the other way round
	bool validShape(const Tile& tile);

	// Adds the now playing tile if the layout has none (it cannot be removed)
	void ensureNowPlaying(std::vector<Tile>& tiles);

	// Places the tiles in the first free spot scanning column by column, in order
	std::vector<Cell> place(const std::vector<Tile>& tiles);

	// The tile nearest to `current` in a direction (-1 if there is none)
	int navigate(const std::vector<Cell>& cells, int current, Direction direction);

	// The columns the layout takes
	int columnCount(const std::vector<Cell>& cells);
}

#endif // ES_APP_VIEWS_HOME_LAYOUT_H
