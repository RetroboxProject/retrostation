#include "views/HomeLayout.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <utility>

#include "Paths.h"
#ifdef __ANDROID__
#include "AndroidEmulators.h"
#endif
#include "utils/FileSystemUtil.h"

namespace HomeLayout
{
	static std::string escape(const std::string& value)
	{
		std::string out;
		for (char c : value)
		{
			switch (c)
			{
			case '%': out += "%25"; break;
			case ';': out += "%3B"; break;
			case '|': out += "%7C"; break;
			default: out += c;
			}
		}
		return out;
	}

	static std::string unescape(const std::string& value)
	{
		std::string out;
		for (size_t i = 0; i < value.size(); i++)
		{
			if (value[i] == '%' && i + 2 < value.size())
			{
				std::string code = value.substr(i + 1, 2);
				if (code == "25") { out += '%'; i += 2; continue; }
				if (code == "3B") { out += ';'; i += 2; continue; }
				if (code == "7C") { out += '|'; i += 2; continue; }
			}
			out += value[i];
		}
		return out;
	}

	static const char* kindName(Kind kind)
	{
		switch (kind)
		{
		case Kind::Shortcut: return "shortcut";
		case Kind::AnalogClock: return "analog";
		case Kind::Date: return "date";
		case Kind::NowPlaying: return "playing";
		case Kind::Continue: return "continue";
		default: return "digital";
		}
	}

	static bool kindFromName(const std::string& name, Kind& kind)
	{
		if (name == "shortcut") kind = Kind::Shortcut;
		else if (name == "digital") kind = Kind::DigitalClock;
		else if (name == "analog") kind = Kind::AnalogClock;
		else if (name == "date") kind = Kind::Date;
		else if (name == "playing") kind = Kind::NowPlaying;
		else if (name == "continue") kind = Kind::Continue;
		else return false;

		return true;
	}

	static std::vector<std::string> split(const std::string& text, char separator)
	{
		std::vector<std::string> parts;
		std::string current;
		for (char c : text)
		{
			if (c == separator)
			{
				parts.push_back(current);
				current.clear();
			}
			else
				current += c;
		}
		parts.push_back(current);
		return parts;
	}

	std::vector<Tile> defaults()
	{
		std::vector<Tile> tiles(4);
		tiles[0].kind = Kind::DigitalClock; tiles[0].w = 3; tiles[0].h = 1;
		tiles[1].kind = Kind::AnalogClock;  tiles[1].w = 2; tiles[1].h = 2;
		tiles[2].kind = Kind::Date;         tiles[2].w = 1; tiles[2].h = 1;
#ifdef __ANDROID__
		// (without root the emulators of Android are other apps that the frontend does not follow: there is no game
		// that is open to show, the last one played is what the home screen offers)
		tiles[3].kind = AndroidEmulators::canClose() ? Kind::NowPlaying : Kind::Continue;
		tiles[3].w = 2; tiles[3].h = 1;
#else
		tiles[3].kind = Kind::NowPlaying;   tiles[3].w = 2; tiles[3].h = 1;
#endif
		return tiles;
	}

	std::string serialize(const std::vector<Tile>& tiles)
	{
		std::string out;
		for (const Tile& tile : tiles)
		{
			if (!out.empty())
				out += ';';

			out += std::string(kindName(tile.kind)) + '|' + escape(tile.system) + '|' + escape(tile.path) + '|' + std::to_string(tile.w) + '|' + std::to_string(tile.h);
			if (!tile.art.empty() || tile.col >= 0)
				out += '|' + escape(tile.art);
			if (tile.col >= 0 && tile.row >= 0)
				out += '|' + std::to_string(tile.col) + '|' + std::to_string(tile.row);
		}
		return out;
	}

	void clampSize(Tile& tile)
	{
		tile.w = std::min(std::max(tile.w, 1), MAX_SIZE);
		tile.h = std::min(std::max(tile.h, 1), std::min(MAX_SIZE, ROWS));
	}

	bool validShape(const Tile& tile)
	{
		return tile.w <= 2 * tile.h && tile.h <= 2 * tile.w;
	}

	void ensureNowPlaying(std::vector<Tile>& tiles)
	{
#ifdef __ANDROID__
		// Not on Android without root (see defaults): a layout that has the tile loses it
		if (!AndroidEmulators::canClose())
		{
			for (size_t i = 0; i < tiles.size(); i++)
				if (tiles[i].kind == Kind::NowPlaying)
					tiles.erase(tiles.begin() + i--);
			return;
		}
#endif

		bool found = false;
		for (size_t i = 0; i < tiles.size(); i++)
		{
			if (tiles[i].kind != Kind::NowPlaying)
				continue;

			// only one, in a shape it can have
			if (found)
			{
				tiles.erase(tiles.begin() + i--);
				continue;
			}

			found = true;
			if (!validShape(tiles[i]))
			{
				tiles[i].w = 2;
				tiles[i].h = 1;
			}
		}

		if (!found)
		{
			Tile tile;
			tile.kind = Kind::NowPlaying;
			tile.w = 2;
			tile.h = 1;
			tiles.push_back(tile);
		}
	}

	std::vector<Tile> parse(const std::string& text)
	{
		std::vector<Tile> tiles;
		if (text.empty())
			return tiles;

		for (const std::string& entry : split(text, ';'))
		{
			std::vector<std::string> fields = split(entry, '|');
			if (fields.size() != 5 && fields.size() != 6 && fields.size() != 8)
				continue;

			Tile tile;
			if (!kindFromName(fields[0], tile.kind))
				continue;

			tile.system = unescape(fields[1]);
			tile.path = unescape(fields[2]);
			tile.w = atoi(fields[3].c_str());
			tile.h = atoi(fields[4].c_str());
			if (fields.size() >= 6)
				tile.art = unescape(fields[5]);
			if (fields.size() == 8)
			{
				tile.col = atoi(fields[6].c_str());
				tile.row = atoi(fields[7].c_str());
			}
			clampSize(tile);

			if (tile.kind == Kind::Shortcut && (tile.system.empty() || tile.path.empty()))
				continue;

			tiles.push_back(tile);
		}
		return tiles;
	}

	static bool fits(const std::set<std::pair<int, int>>& used, int col, int row, int w, int h)
	{
		if (col < 0 || row < 0 || row + h > ROWS || col + w > MAX_COLUMNS)
			return false;

		for (int dx = 0; dx < w; dx++)
			for (int dy = 0; dy < h; dy++)
				if (used.count(std::make_pair(col + dx, row + dy)) != 0)
					return false;

		return true;
	}

	static void take(std::set<std::pair<int, int>>& used, int col, int row, int w, int h)
	{
		for (int dx = 0; dx < w; dx++)
			for (int dy = 0; dy < h; dy++)
				used.insert(std::make_pair(col + dx, row + dy));
	}

	std::vector<Cell> place(const std::vector<Tile>& tiles)
	{
		std::set<std::pair<int, int>> used;
		std::vector<Cell> cells(tiles.size(), Cell{ -1, -1, 1, 1 });

		auto size = [](const Tile& tile, int& w, int& h)
		{
			w = std::min(std::max(tile.w, 1), MAX_SIZE);
			h = std::min(std::max(tile.h, 1), ROWS);
		};

		// the ones that know where they go
		for (size_t i = 0; i < tiles.size(); i++)
		{
			int w, h;
			size(tiles[i], w, h);

			if (tiles[i].col >= 0 && tiles[i].row >= 0 && fits(used, tiles[i].col, tiles[i].row, w, h))
			{
				take(used, tiles[i].col, tiles[i].row, w, h);
				cells[i] = Cell{ tiles[i].col, tiles[i].row, w, h };
			}
		}

		// the rest, where there is room
		for (size_t i = 0; i < tiles.size(); i++)
		{
			if (cells[i].col >= 0)
				continue;

			int w, h;
			size(tiles[i], w, h);

			bool placed = false;
			for (int col = 0; col + w <= MAX_COLUMNS && !placed; col++)
				for (int row = 0; row + h <= ROWS && !placed; row++)
					if (fits(used, col, row, w, h))
					{
						take(used, col, row, w, h);
						cells[i] = Cell{ col, row, w, h };
						placed = true;
					}

			// a full grid (it cannot be, with the tiles the user can add): after the last column
			if (!placed)
				cells[i] = Cell{ MAX_COLUMNS, 0, w, h };
		}
		return cells;
	}

	void fix(std::vector<Tile>& tiles)
	{
		std::vector<Cell> cells = place(tiles);
		for (size_t i = 0; i < tiles.size(); i++)
		{
			tiles[i].col = cells[i].col;
			tiles[i].row = cells[i].row;
		}
	}

	bool move(std::vector<Tile>& tiles, int index, int dcol, int drow)
	{
		if (index < 0 || index >= (int)tiles.size())
			return false;

		fix(tiles);
		std::vector<Cell> cells = place(tiles);
		const Cell from = cells[index];
		const int col = from.col + dcol, row = from.row + drow;

		if (col < 0 || row < 0 || row + from.h > ROWS || col + from.w > MAX_COLUMNS)
			return false;

		// what is in the way
		std::vector<int> blocking;
		for (int i = 0; i < (int)cells.size(); i++)
		{
			if (i == index)
				continue;

			const Cell& o = cells[i];
			if (col < o.col + o.w && o.col < col + from.w && row < o.row + o.h && o.row < row + from.h)
				blocking.push_back(i);
		}

		if (blocking.empty())
		{
			tiles[index].col = col;
			tiles[index].row = row;
			return true;
		}

		// one tile: it takes the place that was left, if it fits there
		if (blocking.size() != 1)
			return false;

		const int other = blocking[0];
		const Cell& o = cells[other];
		std::set<std::pair<int, int>> used;
		for (int i = 0; i < (int)cells.size(); i++)
			if (i != index && i != other)
				take(used, cells[i].col, cells[i].row, cells[i].w, cells[i].h);

		take(used, col, row, from.w, from.h);
		if (!fits(used, from.col, from.row, o.w, o.h))
			return false;

		tiles[index].col = col;
		tiles[index].row = row;
		tiles[other].col = from.col;
		tiles[other].row = from.row;
		return true;
	}

	bool relocate(std::vector<Tile>& tiles, int index, int col, int row)
	{
		if (index < 0 || index >= (int)tiles.size())
			return false;

		std::vector<Tile> result = tiles;
		fix(result);
		const std::vector<Cell> cells = place(result);
		const Cell from = cells[index];

		if (col < 0 || row < 0 || row + from.h > ROWS || col + from.w > MAX_COLUMNS)
			return false;

		// what stays where it is, and what is in the way
		std::set<std::pair<int, int>> used;
		std::vector<int> displaced;
		for (int i = 0; i < (int)cells.size(); i++)
		{
			if (i == index)
				continue;

			const Cell& o = cells[i];
			if (col < o.col + o.w && o.col < col + from.w && row < o.row + o.h && o.row < row + from.h)
				displaced.push_back(i);
			else
				take(used, o.col, o.row, o.w, o.h);
		}

		take(used, col, row, from.w, from.h);

		// each one that was in the way goes to the free place that is nearest to where it was
		for (int i : displaced)
		{
			const Cell& o = cells[i];
			int bestDistance = -1, bestCol = 0, bestRow = 0;

			for (int c = 0; c + o.w <= MAX_COLUMNS; c++)
				for (int r = 0; r + o.h <= ROWS; r++)
				{
					const int distance = std::abs(c - o.col) + std::abs(r - o.row);
					if ((bestDistance < 0 || distance < bestDistance) && fits(used, c, r, o.w, o.h))
					{
						bestDistance = distance;
						bestCol = c;
						bestRow = r;
					}
				}

			if (bestDistance < 0)
				return false;

			take(used, bestCol, bestRow, o.w, o.h);
			result[i].col = bestCol;
			result[i].row = bestRow;
		}

		result[index].col = col;
		result[index].row = row;
		tiles = result;
		return true;
	}

	int navigate(const std::vector<Cell>& cells, int current, Direction direction)
	{
		if (current < 0 || current >= (int)cells.size())
			return -1;

		const Cell& from = cells[current];
		float cx = from.col + from.w / 2.0f, cy = from.row + from.h / 2.0f;

		int best = -1;
		float bestScore = 0;

		for (int i = 0; i < (int)cells.size(); i++)
		{
			if (i == current)
				continue;

			float dx = cells[i].col + cells[i].w / 2.0f - cx;
			float dy = cells[i].row + cells[i].h / 2.0f - cy;

			float main, cross;
			switch (direction)
			{
			case Direction::Right: main = dx; cross = std::fabs(dy); break;
			case Direction::Left: main = -dx; cross = std::fabs(dy); break;
			case Direction::Down: main = dy; cross = std::fabs(dx); break;
			default: main = -dy; cross = std::fabs(dx); break;
			}

			if (main <= 0)
				continue;

			float score = main + 2.0f * cross;
			if (best < 0 || score < bestScore)
			{
				best = i;
				bestScore = score;
			}
		}
		return best;
	}

	int columnCount(const std::vector<Cell>& cells)
	{
		int columns = 0;
		for (const Cell& cell : cells)
			columns = std::max(columns, cell.col + cell.w);

		return columns;
	}

	// ---------------------------------------------------------------------------------------------
	// the files of the tiles

	std::string tilesDir()
	{
		return Paths::getHomePath() + "/.local/share/retrobox/frontend/home/tiles";
	}

	static const char* widgetName(Kind kind)
	{
		switch (kind)
		{
		case Kind::DigitalClock: return "digital-clock";
		case Kind::AnalogClock: return "analog-clock";
		case Kind::Date: return "date";
		case Kind::NowPlaying: return "now-playing";
		case Kind::Continue: return "continue";
		default: return "";
		}
	}

	static bool widgetFromName(const std::string& name, Kind& kind)
	{
		for (Kind candidate : { Kind::DigitalClock, Kind::AnalogClock, Kind::Date, Kind::NowPlaying, Kind::Continue })
			if (name == widgetName(candidate))
			{
				kind = candidate;
				return true;
			}

		return false;
	}

	std::string identity(const Tile& tile)
	{
		if (tile.kind == Kind::Shortcut)
			return "app:" + tile.system + "/" + Utils::FileSystem::getFileName(tile.path);

		return std::string("widget:") + widgetName(tile.kind);
	}

	static std::string trim(const std::string& text)
	{
		size_t begin = text.find_first_not_of(" \t\r");
		if (begin == std::string::npos)
			return "";

		return text.substr(begin, text.find_last_not_of(" \t\r") - begin + 1);
	}

	// A whole number and nothing else
	static bool toInt(const std::string& text, int& value)
	{
		if (text.empty() || text.size() > 6)
			return false;

		for (size_t i = 0; i < text.size(); i++)
			if (!(isdigit((unsigned char)text[i]) || (i == 0 && text[i] == '-' && text.size() > 1)))
				return false;

		value = atoi(text.c_str());
		return true;
	}

	// The file is a list of "key: value" lines (comments with #, values may be quoted). The error is empty when it is right.
	static bool parseTile(const std::string& content, Tile& tile, std::string& error)
	{
		std::map<std::string, std::string> fields;
		std::istringstream lines(content);
		std::string line;

		while (std::getline(lines, line))
		{
			line = trim(line);
			if (line.empty() || line[0] == '#' || line == "---")
				continue;

			size_t colon = line.find(':');
			if (colon == std::string::npos || colon == 0)
			{
				error = "not a key: value line";
				return false;
			}

			std::string key = trim(line.substr(0, colon));
			std::string value = trim(line.substr(colon + 1));
			if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
				value = value.substr(1, value.size() - 2);

			if (fields.count(key))
			{
				error = "repeated field " + key;
				return false;
			}

			fields[key] = value;
		}

		auto get = [&](const char* key) { auto it = fields.find(key); return it == fields.end() ? std::string() : it->second; };

		const std::string type = get("type");
		if (type == "widget")
		{
			if (!widgetFromName(get("name"), tile.kind))
			{
				error = "unknown widget";
				return false;
			}
		}
		else if (type == "app")
		{
			tile.kind = Kind::Shortcut;
			tile.system = get("platform");
			tile.path = get("filename");
			if (tile.system.empty() || tile.path.empty() || tile.path.find('/') != std::string::npos)
			{
				error = "platform or filename is missing or wrong";
				return false;
			}

			tile.picture = get("picture");
			if (!tile.picture.empty() && tile.picture != "icon" && tile.picture != "banner")
			{
				error = "picture is neither icon nor banner";
				return false;
			}

			tile.art = get("art");
		}
		else
		{
			error = "type is neither app nor widget";
			return false;
		}

		if (!toInt(get("width"), tile.w) || !toInt(get("height"), tile.h) || tile.w < 1 || tile.w > MAX_SIZE || tile.h < 1 || tile.h > std::min(MAX_SIZE, ROWS))
		{
			error = "width or height is missing or out of range";
			return false;
		}

		// orig: col, row (as "2, 1" or "[2, 1]")
		std::string orig = get("orig");
		if (!orig.empty() && orig.front() == '[' && orig.back() == ']')
			orig = orig.substr(1, orig.size() - 2);

		size_t comma = orig.find(',');
		if (comma == std::string::npos || !toInt(trim(orig.substr(0, comma)), tile.col) || !toInt(trim(orig.substr(comma + 1)), tile.row) ||
			tile.col < 0 || tile.row < 0 || tile.row + tile.h > ROWS || tile.col + tile.w > MAX_COLUMNS)
		{
			error = "orig is missing or outside the grid";
			return false;
		}

		if (tile.kind == Kind::NowPlaying && !validShape(tile))
		{
			error = "the shape is not one the now playing tile can have";
			return false;
		}

		return true;
	}

	std::vector<Tile> load(const std::string& dir, const Resolver& resolve, std::vector<std::string>* removed)
	{
		struct Entry
		{
			Tile tile;
			std::string file;
		};

		std::vector<Entry> valid;
		std::vector<std::string> files;

		if (Utils::FileSystem::isDirectory(dir))
			for (const std::string& file : Utils::FileSystem::getDirContent(dir))
				if (file.size() > 4 && file.compare(file.size() - 4, 4, ".yml") == 0)
					files.push_back(file);

		std::sort(files.begin(), files.end());

		auto drop = [&](const std::string& file)
		{
			Utils::FileSystem::removeFile(file);
			if (removed != nullptr)
				removed->push_back(Utils::FileSystem::getFileName(file));
		};

		for (const std::string& file : files)
		{
			std::ifstream in(file);
			std::stringstream content;
			content << in.rdbuf();

			Entry entry;
			entry.file = file;
			std::string error;
			if (!in || !parseTile(content.str(), entry.tile, error))
			{
				drop(file);
				continue;
			}

			valid.push_back(entry);
		}

		// the one that begins first (leftmost, then topmost) keeps its place; between equals, the last by name
		std::stable_sort(valid.begin(), valid.end(), [](const Entry& a, const Entry& b)
		{
			if (a.tile.col != b.tile.col) return a.tile.col < b.tile.col;
			if (a.tile.row != b.tile.row) return a.tile.row < b.tile.row;
			return a.file > b.file;
		});

		std::vector<Tile> tiles;
		std::set<std::pair<int, int>> used;
		std::set<std::string> seen;

		for (Entry& entry : valid)
		{
			Tile& tile = entry.tile;
			if (tile.kind == Kind::Shortcut)
			{
				// (the file name is kept if the game is not there now)
				std::string path = resolve ? resolve(tile.system, tile.path) : "";
				if (!path.empty())
					tile.path = path;
			}

			if (!fits(used, tile.col, tile.row, tile.w, tile.h) || !seen.insert(identity(tile)).second)
			{
				drop(entry.file);
				continue;
			}

			for (int c = 0; c < tile.w; c++)
				for (int r = 0; r < tile.h; r++)
					used.insert({ tile.col + c, tile.row + r });

			tiles.push_back(tile);
		}

		return tiles;
	}

	static std::string fileSafe(const std::string& text)
	{
		std::string out;
		for (char c : text)
			out += (isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_') ? c : '_';

		return out;
	}

	bool save(const std::string& dir, const std::vector<Tile>& tiles)
	{
		if (!Utils::FileSystem::isDirectory(dir) && !Utils::FileSystem::createDirectory(dir))
			return false;

		// the places the tiles take (the ones that have none go where there is room)
		const std::vector<Cell> cells = place(tiles);
		std::set<std::string> written;
		bool ok = true;

		for (size_t i = 0; i < tiles.size(); i++)
		{
			const Tile& tile = tiles[i];
			std::string name;
			std::ostringstream out;

			if (tile.kind == Kind::Shortcut)
			{
				name = "app-" + fileSafe(tile.system) + "-" + fileSafe(Utils::FileSystem::getFileName(tile.path)) + ".yml";
				out << "type: app\nplatform: " << tile.system << "\nfilename: " << Utils::FileSystem::getFileName(tile.path) << "\n";
			}
			else
			{
				name = std::string("widget-") + widgetName(tile.kind) + ".yml";
				out << "type: widget\nname: " << widgetName(tile.kind) << "\n";
			}

			out << "width: " << tile.w << "\nheight: " << tile.h << "\norig: [" << cells[i].col << ", " << cells[i].row << "]\n";
			if (tile.kind == Kind::Shortcut)
			{
				if (!tile.picture.empty())
					out << "picture: " << tile.picture << "\n";
				if (!tile.art.empty())
					out << "art: \"" << tile.art << "\"\n";
			}

			if (!written.insert(name).second)
				continue;

			std::ofstream file(dir + "/" + name, std::ios::trunc);
			file << out.str();
			ok = file.good() && ok;
		}

		// the files of tiles that are no more
		for (const std::string& file : Utils::FileSystem::getDirContent(dir))
			if (file.size() > 4 && file.compare(file.size() - 4, 4, ".yml") == 0 && !written.count(Utils::FileSystem::getFileName(file)))
				Utils::FileSystem::removeFile(file);

		return ok;
	}

}
