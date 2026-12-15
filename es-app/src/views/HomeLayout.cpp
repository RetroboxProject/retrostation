#include "views/HomeLayout.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <utility>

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
		tiles[3].kind = Kind::NowPlaying;   tiles[3].w = 2; tiles[3].h = 1;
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
}
