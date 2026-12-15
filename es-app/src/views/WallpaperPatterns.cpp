#include "views/WallpaperPatterns.h"

#include "renderers/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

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

		void flush()
		{
			if (mVertices.empty())
				return;

			Renderer::bindTexture(0);
			Renderer::drawTriangleStrips(mVertices.data(), (unsigned int)mVertices.size());
			mVertices.clear();
		}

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

	// the grid of squares of imago: the same sizes, the small ones in the middle and the big ones towards the sides
	void squares(Batch& batch, const Area& area)
	{
		static const float SIZES[] = { 50, 54, 58, 62, 66, 68, 72 }; // by the distance to the middle
		int columns = std::max(1, (int)(area.width / area.pitch));
		int rows = std::max(1, (int)(area.height / area.pitch));
		float offsetX = (area.width - columns * area.pitch) / 2;
		float offsetY = (area.height - rows * area.pitch) / 2;

		for (int row = 0; row < rows; row++)
			for (int column = 0; column < columns; column++)
			{
				float distance = std::fabs(column + 0.5f - columns / 2.0f);
				float side = SIZES[std::min(6, (int)distance)] * area.scale;
				float cx = offsetX + (column + 0.5f) * area.pitch;
				float cy = offsetY + (row + 0.5f) * area.pitch;

				quad(batch, area, cx - side / 2, cy - side / 2, cx + side / 2, cy - side / 2, cx + side / 2, cy + side / 2, cx - side / 2, cy + side / 2);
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
		const float thickness = std::max(2.0f, 3.0f * area.scale);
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
			{ "none", "NONE" } };
		return patterns;
	}

	void render(const Transform4x4f& trans, const std::string& id, float width, float height, unsigned int middle, unsigned int side)
	{
		if (id == "none")
			return;

		Area area;
		area.width = width;
		area.height = height;
		area.scale = height / 720.0f;
		area.pitch = 88.0f * area.scale;
		area.middle = middle;
		area.side = side;

		Batch batch;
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
		else
			squares(batch, area);

		Renderer::setMatrix(trans);
		batch.flush();
	}
}
