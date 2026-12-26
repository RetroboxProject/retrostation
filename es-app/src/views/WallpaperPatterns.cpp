#include "views/WallpaperPatterns.h"

#include "renderers/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <utility>

namespace
{
	const float PI = 3.14159265358979f;

	unsigned int lerpRgba(unsigned int a, unsigned int b, float t)
	{
		auto channel = [&](unsigned int shift)
		{
			float x = (float)((a >> shift) & 0xFF), y = (float)((b >> shift) & 0xFF);
			return (unsigned int)(x + (y - x) * t);
		};

		return (channel(24) << 24) | (channel(16) << 16) | (channel(8) << 8) | channel(0);
	}

	// A small deterministic generator: the patterns are the same every time they are drawn
	struct Random
	{
		uint32_t state;
		explicit Random(uint32_t seed) : state(seed ? seed : 1) {}

		uint32_t next()
		{
			state ^= state << 13;
			state ^= state >> 17;
			state ^= state << 5;
			return state;
		}

		float unit() { return (float)(next() & 0xFFFFFF) / (float)0x1000000; }
	};

	// a number between 0 and 1 for a place of a grid
	float hashUnit(int a, int b)
	{
		Random random((uint32_t)(a * 73856093) ^ (uint32_t)(b * 19349663) ^ 0x9E3779B9u);
		random.next();
		return random.unit();
	}

	// What every pattern draws with: the size, the unit it is scaled by and the colors across the screen
	struct Area
	{
		float width, height, pitch, scale;
		unsigned int middle, side;

		// the color at a column of the screen: the middle one, to the side one the further from the middle
		unsigned int colorAt(float x, float alpha = 1.0f) const
		{
			float t = std::min(1.0f, std::fabs(x - width / 2) / (width / 2));
			unsigned int color = lerpRgba(middle, side, t * t);
			float a = std::min(255.0f, (float)(color & 0xFF) * alpha);
			return Renderer::convertColor((color & 0xFFFFFF00) | (unsigned int)a);
		}

		Renderer::Vertex vertex(float x, float y, float alpha = 1.0f) const
		{
			return Renderer::Vertex(Vector2f(x, y), Vector2f(0, 0), colorAt(x, alpha));
		}
	};

	// Many shapes in one draw: the strips are joined with degenerate triangles
	class Batch
	{
	public:
		void strip(const std::vector<Renderer::Vertex>& shape)
		{
			if (shape.size() < 3)
				return;

			if (!mVertices.empty())
			{
				mVertices.push_back(mVertices.back());
				mVertices.push_back(shape.front());
			}

			mVertices.insert(mVertices.end(), shape.begin(), shape.end());
		}

		// (kept: the same shapes are drawn again every frame)
		void draw() const
		{
			if (mVertices.empty())
				return;

			Renderer::bindTexture(0);
			Renderer::drawTriangleStrips(mVertices.data(), (unsigned int)mVertices.size());
		}

		void clear() { mVertices.clear(); }

	private:
		std::vector<Renderer::Vertex> mVertices;
	};

	// a quad from its corners in order around it
	void quad(Batch& batch, const Area& area, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float alpha = 1.0f)
	{
		batch.strip({ area.vertex(x0, y0, alpha), area.vertex(x1, y1, alpha), area.vertex(x3, y3, alpha), area.vertex(x2, y2, alpha) });
	}

	void line(Batch& batch, const Area& area, float x0, float y0, float x1, float y1, float thickness, float alpha = 1.0f)
	{
		float dx = x1 - x0, dy = y1 - y0;
		float length = std::sqrt(dx * dx + dy * dy);
		if (length < 0.001f)
			return;

		float nx = -dy / length * thickness / 2, ny = dx / length * thickness / 2;
		quad(batch, area, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, alpha);
	}

	void ring(Batch& batch, const Area& area, float cx, float cy, float radius, float thickness, float alpha = 1.0f)
	{
		const int segments = std::max(24, std::min(160, (int)(radius / 6)));
		const float inner = std::max(0.0f, radius - thickness);

		std::vector<Renderer::Vertex> shape;
		for (int i = 0; i <= segments; i++)
		{
			float angle = 2 * PI * i / segments;
			float c = std::cos(angle), s = std::sin(angle);
			shape.push_back(area.vertex(cx + c * radius, cy + s * radius, alpha));
			shape.push_back(area.vertex(cx + c * inner, cy + s * inner, alpha));
		}

		batch.strip(shape);
	}

	// ---------------------------------------------------------------------------------------------
	// the patterns

	// The side of a square by its distance to the middle, counted in squares: each step adds the next number of Fibonacci (1, 1, 2, 3,
	// 5...) to the one in the middle, up to almost touching the others
	float squareSide(float distance)
	{
		float side = 34, step = 1, next = 1;
		for (; distance > 0; distance--)
		{
			side += step * std::min(1.0f, distance);
			step = std::exchange(next, step + next);
		}

		return std::min(81.0f, side);
	}

	// a grid of squares over the whole screen, with one in the middle: they grow towards the edges, which cut the last ones
	void squares(Batch& batch, const Area& area)
	{
		const int columns = (int)(area.width / 2 / area.pitch) + 1;
		const int rows = (int)(area.height / 2 / area.pitch) + 1;

		for (int row = -rows; row <= rows; row++)
			for (int column = -columns; column <= columns; column++)
			{
				const float half = squareSide(std::sqrt((float)(row * row + column * column))) * area.scale / 2;
				const float cx = area.width / 2 + column * area.pitch;
				const float cy = area.height / 2 + row * area.pitch;

				quad(batch, area, cx - half, cy - half, cx + half, cy - half, cx + half, cy + half, cx - half, cy + half);
			}
	}

	// concentric rings around the middle, some thicker than the others
	void rings(Batch& batch, const Area& area)
	{
		float cx = area.width / 2, cy = area.height / 2;
		float reach = std::sqrt(cx * cx + cy * cy) + area.pitch;

		int index = 0;
		for (float radius = area.pitch * 0.9f; radius < reach; radius += area.pitch * 0.9f, index++)
		{
			float thickness = area.pitch * (index % 3 == 0 ? 0.42f : 0.2f);
			ring(batch, area, cx, cy, radius, thickness, index % 3 == 0 ? 1.0f : 0.7f);
		}
	}

	// a honeycomb with gaps, each cell a little different
	void hexagons(Batch& batch, const Area& area)
	{
		const float radius = area.pitch * 0.5f;
		const float dx = 1.5f * radius, dy = std::sqrt(3.0f) * radius;
		const float drawn = radius * 0.9f;

		int columns = (int)(area.width / dx) + 2;
		int rows = (int)(area.height / dy) + 2;

		for (int column = -1; column < columns; column++)
			for (int row = -1; row < rows; row++)
			{
				float cx = column * dx + radius * 0.5f;
				float cy = row * dy + (column % 2 != 0 ? dy / 2 : 0);

				float c[6], s[6];
				std::vector<Renderer::Vertex> shape;
				float alpha = 0.45f + 0.55f * hashUnit(column, row);
				for (int i = 0; i < 6; i++)
				{
					c[i] = std::cos(PI / 3 * i);
					s[i] = std::sin(PI / 3 * i);
				}

				// the order of a strip around a convex shape
				static const int ORDER[6] = { 0, 1, 5, 2, 4, 3 };
				for (int i = 0; i < 6; i++)
					shape.push_back(area.vertex(cx + c[ORDER[i]] * drawn, cy + s[ORDER[i]] * drawn, alpha));

				batch.strip(shape);
			}
	}

	// a mesh of triangles, shrunk so there is a gap, each one of its own strength
	void triangles(Batch& batch, const Area& area)
	{
		const float side = area.pitch * 1.1f;
		const float height = side * std::sqrt(3.0f) / 2;

		int columns = (int)(area.width / (side / 2)) + 3;
		int rows = (int)(area.height / height) + 2;

		for (int row = -1; row < rows; row++)
			for (int column = -1; column < columns; column++)
			{
				// up and down triangles alternate along a row, and the rows are staggered
				bool up = ((column + row) % 2 + 2) % 2 == 0;
				float x = column * side / 2;
				float y = row * height;

				float px[3], py[3];
				if (up)
				{
					px[0] = x; py[0] = y + height;
					px[1] = x + side; py[1] = y + height;
					px[2] = x + side / 2; py[2] = y;
				}
				else
				{
					px[0] = x; py[0] = y;
					px[1] = x + side; py[1] = y;
					px[2] = x + side / 2; py[2] = y + height;
				}

				float mx = (px[0] + px[1] + px[2]) / 3, my = (py[0] + py[1] + py[2]) / 3;
				float alpha = 0.3f + 0.7f * hashUnit(column, row);

				std::vector<Renderer::Vertex> shape;
				for (int i = 0; i < 3; i++)
					shape.push_back(area.vertex(mx + (px[i] - mx) * 0.86f, my + (py[i] - my) * 0.86f, alpha));

				batch.strip(shape);
			}
	}

	// ribbons that go across the screen, each with its own wave
	void waves(Batch& batch, const Area& area)
	{
		const int bands = 8;
		const int steps = 72;

		for (int band = 0; band < bands; band++)
		{
			float base = area.height * (0.05f + 0.13f * band);
			float amplitude = area.height * (0.045f + 0.012f * (band % 3));
			float length = area.width * (0.5f + 0.08f * (band % 4));
			float phase = band * 1.3f;
			float thickness = area.height * (0.035f + 0.01f * (band % 2));

			std::vector<Renderer::Vertex> shape;
			for (int i = 0; i <= steps; i++)
			{
				float x = area.width * i / steps;
				float y = base + amplitude * std::sin(2 * PI * x / length + phase);
				shape.push_back(area.vertex(x, y, 0.8f));
				shape.push_back(area.vertex(x, y + thickness, 0.8f));
			}

			batch.strip(shape);
		}
	}

	// traces of a circuit board: lines that go straight or at 45 degrees and end in a pad
	void circuit(Batch& batch, const Area& area)
	{
		const float step = area.pitch * 0.5f;
		const float thickness = std::max(1.5f, 2.0f * area.scale);
		const float pad = thickness * 2.6f;
		const int columns = (int)(area.width / step) + 1, rows = (int)(area.height / step) + 1;
		const int traces = std::max(8, columns * rows / 34);
		const float alpha = 1.5f; // thin lines need more strength than the shapes

		static const int DX[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
		static const int DY[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };

		Random random(2024);
		for (int trace = 0; trace < traces; trace++)
		{
			int gx = (int)(random.unit() * columns), gy = (int)(random.unit() * rows);
			int heading = (int)(random.unit() * 8);
			int segments = 4 + (int)(random.unit() * 8);

			float x = gx * step, y = gy * step;
			float startX = x, startY = y;

			for (int segment = 0; segment < segments; segment++)
			{
				int run = 1 + (int)(random.unit() * 3);
				float nx = x + DX[heading] * step * run, ny = y + DY[heading] * step * run;
				line(batch, area, x, y, nx, ny, thickness, alpha);
				x = nx;
				y = ny;

				// the turns are of 45 degrees
				float turn = random.unit();
				if (turn < 0.35f)
					heading = (heading + 1) % 8;
				else if (turn < 0.7f)
					heading = (heading + 7) % 8;
			}

			// the pads at both ends
			for (int end = 0; end < 2; end++)
			{
				float px = end == 0 ? startX : x, py = end == 0 ? startY : y;
				quad(batch, area, px - pad / 2, py - pad / 2, px + pad / 2, py - pad / 2, px + pad / 2, py + pad / 2, px - pad / 2, py + pad / 2, alpha);
			}
		}
	}

	// an arc of a circle as a thin ribbon
	void arc(Batch& batch, const Area& area, float cx, float cy, float radius, float from, float to, float thickness, float alpha)
	{
		const int steps = 10;
		std::vector<Renderer::Vertex> shape;
		for (int i = 0; i <= steps; i++)
		{
			float angle = from + (to - from) * i / steps;
			float c = std::cos(angle), s = std::sin(angle);
			shape.push_back(area.vertex(cx + c * (radius + thickness / 2), cy + s * (radius + thickness / 2), alpha));
			shape.push_back(area.vertex(cx + c * (radius - thickness / 2), cy + s * (radius - thickness / 2), alpha));
		}

		batch.strip(shape);
	}

	// The circuit of "circuit_loop_svg_py": a grid of tiles, each with wires to some of its four sides, where
	// the wires of two neighbours always meet (the grid is built from the edges between tiles, so no wire
	// ends in the middle of nowhere). A tile is straight (two opposite wires), has curved corners (every
	// pair of perpendicular wires is joined by a quarter circle, which also makes the junctions of three and
	// four) or is a pad (one wire). The circuit is chosen once for the session and is the same afterwards.
	enum Side { UP = 8, DOWN = 4, LEFT = 2, RIGHT = 1 };

	struct CircuitGrid
	{
		int columns = 0, rows = 0;
		std::vector<unsigned char> masks;
	};

	const CircuitGrid& circuitGrid(int columns, int rows)
	{
		static const uint32_t seed = std::random_device()();
		static CircuitGrid grid;

		if (grid.columns != columns || grid.rows != rows)
		{
			const float density = 0.55f;
			Random random(seed);

			// horizontal[r][c] links (r, c) with (r, c + 1); vertical[r][c] links (r, c) with (r + 1, c)
			std::vector<bool> horizontal((size_t)rows * columns), vertical((size_t)rows * columns);
			for (size_t i = 0; i < horizontal.size(); i++)
				horizontal[i] = random.unit() < density;
			for (size_t i = 0; i < vertical.size(); i++)
				vertical[i] = random.unit() < density;

			grid.columns = columns;
			grid.rows = rows;
			grid.masks.assign((size_t)rows * columns, 0);

			for (int row = 0; row < rows; row++)
				for (int col = 0; col < columns; col++)
				{
					unsigned char mask = 0;
					if (row > 0 && vertical[(size_t)(row - 1) * columns + col])
						mask |= UP;
					if (row < rows - 1 && vertical[(size_t)row * columns + col])
						mask |= DOWN;
					if (col > 0 && horizontal[(size_t)row * columns + col - 1])
						mask |= LEFT;
					if (col < columns - 1 && horizontal[(size_t)row * columns + col])
						mask |= RIGHT;
					grid.masks[(size_t)row * columns + col] = mask;
				}
		}

		return grid;
	}

	void circuitLoop(Batch& batch, const Area& area)
	{
		const float tile = area.pitch * 0.5f;
		const float half = tile / 2;
		const float thickness = std::max(1.5f, 2.0f * area.scale);
		const float padRadius = tile * 0.25f;
		const float alpha = 1.4f; // thin lines need more strength than the shapes

		const int columns = (int)(area.width / tile) + 2, rows = (int)(area.height / tile) + 2;
		const CircuitGrid& grid = circuitGrid(columns, rows);

		// the circuit is centered on the screen
		const float offsetX = (area.width - columns * tile) / 2, offsetY = (area.height - rows * tile) / 2;

		static const int FLAGS[4] = { UP, DOWN, LEFT, RIGHT };
		static const float VX[4] = { 0, 0, -1, 1 };
		static const float VY[4] = { -1, 1, 0, 0 };

		for (int row = 0; row < rows; row++)
			for (int col = 0; col < columns; col++)
			{
				const int mask = grid.masks[(size_t)row * columns + col];
				if (mask == 0)
					continue;

				const float cx = offsetX + (col + 0.5f) * tile, cy = offsetY + (row + 0.5f) * tile;

				int sides[4], count = 0;
				for (int i = 0; i < 4; i++)
					if (mask & FLAGS[i])
						sides[count++] = i;

				if (count == 1)
				{
					// a pad with its wire
					int i = sides[0];
					line(batch, area, cx + VX[i] * half, cy + VY[i] * half, cx + VX[i] * padRadius, cy + VY[i] * padRadius, thickness, alpha);
					ring(batch, area, cx, cy, padRadius + thickness / 2, thickness, alpha);
					continue;
				}

				// two opposite wires: straight
				if (count == 2 && (mask == (UP | DOWN) || mask == (LEFT | RIGHT)))
				{
					int a = sides[0], b = sides[1];
					line(batch, area, cx + VX[a] * half, cy + VY[a] * half, cx + VX[b] * half, cy + VY[b] * half, thickness, alpha);
					continue;
				}

				// every pair of perpendicular wires: a quarter circle around the corner they share
				for (int i = 0; i < count; i++)
					for (int j = i + 1; j < count; j++)
					{
						int a = sides[i], b = sides[j];
						if (VX[a] * VX[b] + VY[a] * VY[b] != 0)
							continue;

						float ccx = cx + (VX[a] + VX[b]) * half, ccy = cy + (VY[a] + VY[b]) * half;
						float from = std::atan2(-VY[b], -VX[b]), to = std::atan2(-VY[a], -VX[a]);

						// the short way round
						float delta = to - from;
						while (delta > PI) delta -= 2 * PI;
						while (delta < -PI) delta += 2 * PI;

						arc(batch, area, ccx, ccy, half, from, from + delta, thickness, alpha);
					}
			}
	}
}

namespace WallpaperPatterns
{
	const std::vector<Pattern>& all()
	{
		static const std::vector<Pattern> patterns = {
			{ "squares", "SQUARES" },
			{ "rings", "RINGS" },
			{ "hexagons", "HEXAGONS" },
			{ "triangles", "TRIANGLES" },
			{ "waves", "WAVES" },
			{ "circuit", "CIRCUIT" },
			{ "circuitloop", "CIRCUIT LOOP" },
			{ "none", "NONE" } };
		return patterns;
	}

	void render(const Transform4x4f& trans, const std::string& id, float width, float height, unsigned int middle, unsigned int side)
	{
		if (id == "none")
			return;

		// the shapes only change with the size, the pattern and the colors: they are built once, not each frame
		static Batch batch;
		static std::string builtId;
		static float builtWidth = -1, builtHeight = -1;
		static unsigned int builtMiddle = 0, builtSide = 0;

		if (id != builtId || width != builtWidth || height != builtHeight || middle != builtMiddle || side != builtSide)
		{
			builtId = id;
			builtWidth = width;
			builtHeight = height;
			builtMiddle = middle;
			builtSide = side;
			batch.clear();

			Area area;
			area.width = width;
			area.height = height;
			area.scale = height / 720.0f;
			area.pitch = 88.0f * area.scale;
			area.middle = middle;
			area.side = side;

			if (id == "rings")
				rings(batch, area);
			else if (id == "hexagons")
				hexagons(batch, area);
			else if (id == "triangles")
				triangles(batch, area);
			else if (id == "waves")
				waves(batch, area);
			else if (id == "circuit")
				circuit(batch, area);
			else if (id == "circuitloop")
				circuitLoop(batch, area);
			else
				squares(batch, area);
		}

		Renderer::setMatrix(trans);
		batch.draw();
	}
}
