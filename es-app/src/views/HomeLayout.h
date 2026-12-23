#pragma once
#ifndef ES_APP_VIEWS_HOME_LAYOUT_H
#define ES_APP_VIEWS_HOME_LAYOUT_H

#include <functional>
#include <string>
#include <vector>

// The model of the Home tab's dashboard: tiles of 1x1 up to 3x3 cells on a grid with a fixed number
// of rows that grows to the right (up to MAX_COLUMNS), with gaps where the user wants them, saved in the
// one YAML file per tile in ~/.local/share/retrobox/frontend/home/tiles (see load and save). No drawing here.
namespace HomeLayout
{
	enum class Kind
	{
		Shortcut,     // an app or a game: `system` and `path` tell which
		DigitalClock,
		AnalogClock,
		Date,
		NowPlaying,   // what is running: always one, it can be moved and resized but not removed (not on Android)
		Continue,     // the game that was played last, to go on with it
		AndroidWidget // a widget of an app of Android (Android only): `provider` and `widgetId` tell which
	};

	struct Tile
	{
		Tile() : kind(Kind::DigitalClock), w(1), h(1) {}

		Kind kind;
		std::string system; // shortcuts only
		std::string path;   // shortcuts only
		std::string art;    // the picture of the game chosen for the tile (a file of its media); empty: the usual one
		std::string provider; // Android widgets only: "package/Class" of the widget
		int widgetId = -1;    // Android widgets only: the id the system gave it when it was added
		std::string color;  // widgets only: the color of its background (an id of the imago palette); empty: its own
		std::string picture; // or the kind of picture of its media to show: "icon" or "banner" (empty: the usual one)
		int w, h;
		int col = -1;       // where it is (its top left cell); -1: wherever there is room
		int row = -1;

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
	static const int MAX_COLUMNS = 128; // 128 tiles of 1x1 in a row

	// What is shown when nothing has been saved yet
	std::vector<Tile> defaults();

	// The text the layout used to be kept in, in the setting "HomeTiles" (read to move it to the files): `kind|system|path|w|h[|art[|col|row]]` entries joined by ';' (the separators and '%' inside a value are escaped;
	// `art` is left out when empty, unless the place follows; entries without a place are put wherever there is room)
	std::string serialize(const std::vector<Tile>& tiles);
	std::vector<Tile> parse(const std::string& text);

	// Where the files of the tiles are
	std::string tilesDir();

	// Turns the file name of a shortcut (without folder) into the path the game has; "" when it is not found
	typedef std::function<std::string(const std::string& platform, const std::string& filename)> Resolver;

	// The tiles in the folder. A file that is not right (not valid YAML of the kind, a field missing or out of
	// range) is deleted; so is every tile that takes cells another one has, or that is a second one for the
	// same thing (a widget, or a game or an app), keeping the one that begins first (leftmost, then topmost), or
	// else the last one by file name. `removed` gets the names of the files deleted.
	std::vector<Tile> load(const std::string& dir, const Resolver& resolve, std::vector<std::string>* removed = nullptr);

	// Writes the tiles (a file each, the old files of tiles that are no more are deleted); false if it failed
	bool save(const std::string& dir, const std::vector<Tile>& tiles);

	// What a tile refers to: two tiles with the same identity are for the same thing ("" is none)
	std::string identity(const Tile& tile);

	// Size limits: a tile is between 1x1 and MAX_SIZE x min(MAX_SIZE, ROWS)
	void clampSize(Tile& tile);

	// The now playing tile is at most twice as wide as tall, or the other way round
	bool validShape(const Tile& tile);

	// Adds the now playing tile if the layout has none (it cannot be removed); on Android there is not such a tile
	void ensureNowPlaying(std::vector<Tile>& tiles);

	// Places the tiles: where they say they are (if that is inside the grid and free), the others in the first
	// free spot scanning column by column, in order
	std::vector<Cell> place(const std::vector<Tile>& tiles);

	// Keeps in each tile the place it was given, so it stays where it is when others are added or removed
	void fix(std::vector<Tile>& tiles);

	// Puts a tile with its top left corner on (col, row), over whatever is there (it is what both a drag and a step of the
	// buttons use to move a tile): the tiles it lands on are moved to the nearest
	// free place (the one it leaves, if that is the closest), and the others stay. False, with nothing changed, when it does not
	// fit in the grid or the tiles it covers have nowhere to go.
	bool relocate(std::vector<Tile>& tiles, int index, int col, int row);

	// The tile nearest to `current` in a direction (-1 if there is none)
	int navigate(const std::vector<Cell>& cells, int current, Direction direction);

	// The columns the layout takes
	int columnCount(const std::vector<Cell>& cells);
}

#endif // ES_APP_VIEWS_HOME_LAYOUT_H
