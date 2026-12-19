// Walking skeleton of RetroStation on Android.
//
// This is NOT EmulationStation yet. It exists to prove, end to end and with very little code, the
// parts that the port depends on:
//
//   * the activity is the home screen and SDL runs inside it;
//   * the arguments of SDL_main() arrive (--home <dir>), as they do on the desktop;
//   * the stubs and icons that AppCatalog.kt writes can be read from C++ (PNGs go through
//     stb_image, the loader that replaces FreeImage in this port);
//   * a controller, a keyboard or a finger can pick an app, and the launch goes through the same
//     AndroidBridge::run() that Utils::Platform::ProcessStartInfo::run() will call;
//   * going to the background and coming back (the normal life of a home screen) does not break
//     the rendering.
//
// When the real sources are linked into libmain.so, this file goes away (see android/README.md).

#include <SDL.h>

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <strings.h>
#include <string>
#include <utility>
#include <vector>

#include "platform/android/AndroidBridge.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "utils/stb_image.h"

namespace
{
	const char* const STUB_EXTENSION = ".androidapp";

	const int TILE_SIZE = 192;
	const int GAP = 24;
	const int MARGIN = 48;
	const int BORDER = 4;

	struct Tile
	{
		std::string name;
		std::string stubPath;
		SDL_Texture* icon = nullptr;
	};

	struct Grid
	{
		std::vector<Tile> tiles;
		int selected = 0;
		int firstRow = 0;
		int columns = 1;
		int rowsVisible = 1;
		int left = 0;
	};

	std::string argumentAfter(int argc, char* argv[], const char* flag)
	{
		for (int i = 1; i + 1 < argc; i++)
			if (std::strcmp(argv[i], flag) == 0)
				return argv[i + 1];

		return std::string();
	}

	bool endsWith(const std::string& text, const char* suffix)
	{
		const size_t length = std::strlen(suffix);
		return text.size() >= length && text.compare(text.size() - length, length, suffix) == 0;
	}

	// Single quotes, so that the Kotlin side reads the path back as one word
	std::string shellQuote(const std::string& text)
	{
		std::string quoted = "'";
		for (char c : text)
		{
			if (c == '\'')
				quoted += "'\\''";
			else
				quoted += c;
		}
		return quoted + "'";
	}

	SDL_Texture* loadIcon(SDL_Renderer* renderer, const std::string& path)
	{
		int width = 0;
		int height = 0;
		int channels = 0;
		unsigned char* pixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
		if (pixels == nullptr)
			return nullptr;

		SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, width, height);
		if (texture != nullptr)
		{
			SDL_UpdateTexture(texture, nullptr, pixels, width * 4);
			SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
		}

		stbi_image_free(pixels);
		return texture;
	}

	void freeIcons(Grid& grid)
	{
		for (Tile& tile : grid.tiles)
		{
			if (tile.icon != nullptr)
				SDL_DestroyTexture(tile.icon);

			tile.icon = nullptr;
		}
	}

	// Reads the stubs that AppCatalog.kt keeps in <appsDir>, and their icons from <appsDir>/images
	void loadGrid(Grid& grid, SDL_Renderer* renderer, const std::string& appsDir)
	{
		freeIcons(grid);
		grid.tiles.clear();

		DIR* dir = opendir(appsDir.c_str());
		if (dir == nullptr)
		{
			SDL_Log("No apps folder: %s", appsDir.c_str());
			return;
		}

		while (dirent* entry = readdir(dir))
		{
			const std::string file = entry->d_name;
			if (!endsWith(file, STUB_EXTENSION))
				continue;

			Tile tile;
			tile.name = file.substr(0, file.size() - std::strlen(STUB_EXTENSION));
			tile.stubPath = appsDir + "/" + file;
			grid.tiles.push_back(std::move(tile));
		}
		closedir(dir);

		std::sort(grid.tiles.begin(), grid.tiles.end(), [](const Tile& a, const Tile& b)
		{
			return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
		});

		for (Tile& tile : grid.tiles)
			tile.icon = loadIcon(renderer, appsDir + "/images/" + tile.name + "-image.png");

		grid.selected = std::min(grid.selected, std::max(0, (int)grid.tiles.size() - 1));
		SDL_Log("Loaded %d apps from %s", (int)grid.tiles.size(), appsDir.c_str());
	}

	void layout(Grid& grid, int width, int height)
	{
		const int cell = TILE_SIZE + GAP;
		grid.columns = std::max(1, (width - 2 * MARGIN + GAP) / cell);
		grid.rowsVisible = std::max(1, (height - 2 * MARGIN + GAP) / cell);
		grid.left = (width - (grid.columns * cell - GAP)) / 2;

		const int row = grid.selected / grid.columns;
		if (row < grid.firstRow)
			grid.firstRow = row;
		else if (row >= grid.firstRow + grid.rowsVisible)
			grid.firstRow = row - grid.rowsVisible + 1;
	}

	SDL_Rect tileRect(const Grid& grid, int index)
	{
		const int cell = TILE_SIZE + GAP;
		SDL_Rect rect;
		rect.x = grid.left + (index % grid.columns) * cell;
		rect.y = MARGIN + (index / grid.columns - grid.firstRow) * cell;
		rect.w = TILE_SIZE;
		rect.h = TILE_SIZE;
		return rect;
	}

	void move(Grid& grid, int dx, int dy)
	{
		const int count = (int)grid.tiles.size();
		if (count == 0)
			return;

		if (dx != 0)
			grid.selected = std::max(0, std::min(count - 1, grid.selected + dx));

		if (dy < 0 && grid.selected >= grid.columns)
			grid.selected -= grid.columns;
		else if (dy > 0 && grid.selected + grid.columns < count)
			grid.selected += grid.columns;
		else if (dy > 0 && grid.selected / grid.columns < (count - 1) / grid.columns)
			grid.selected = count - 1; // the last row is shorter
	}

	void launchSelected(const Grid& grid)
	{
		if (grid.tiles.empty())
			return;

		const Tile& tile = grid.tiles[grid.selected];
		const int result = AndroidBridge::run("android-launch " + shellQuote(tile.stubPath));
		SDL_Log("Launch of '%s' returned %d", tile.name.c_str(), result);
	}

	void render(SDL_Renderer* renderer, const Grid& grid)
	{
		SDL_SetRenderDrawColor(renderer, 18, 18, 24, 255);
		SDL_RenderClear(renderer);

		const int first = grid.firstRow * grid.columns;
		const int last = std::min((int)grid.tiles.size(), first + grid.rowsVisible * grid.columns);

		for (int i = first; i < last; i++)
		{
			const SDL_Rect rect = tileRect(grid, i);
			const Tile& tile = grid.tiles[i];

			if (tile.icon != nullptr)
				SDL_RenderCopy(renderer, tile.icon, nullptr, &rect);
			else
			{
				SDL_SetRenderDrawColor(renderer, 60, 60, 80, 255);
				SDL_RenderFillRect(renderer, &rect);
			}

			if (i == grid.selected)
			{
				SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
				for (int t = 1; t <= BORDER; t++)
				{
					const SDL_Rect outer = { rect.x - t, rect.y - t, rect.w + 2 * t, rect.h + 2 * t };
					SDL_RenderDrawRect(renderer, &outer);
				}
			}
		}

		SDL_RenderPresent(renderer);
	}

	// A finger on a visible tile: returns its index, or -1
	int tileAt(const Grid& grid, int x, int y)
	{
		const int first = grid.firstRow * grid.columns;
		const int last = std::min((int)grid.tiles.size(), first + grid.rowsVisible * grid.columns);

		for (int i = first; i < last; i++)
		{
			const SDL_Rect rect = tileRect(grid, i);
			if (x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h)
				return i;
		}
		return -1;
	}
}

int main(int argc, char* argv[])
{
	const std::string home = argumentAfter(argc, argv, "--home");
	if (home.empty())
	{
		SDL_Log("Missing --home <dir>");
		return 1;
	}
	const std::string appsDir = home + "/roms/apps";

	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0)
	{
		SDL_Log("SDL_Init failed: %s", SDL_GetError());
		return 1;
	}

	SDL_Window* window = SDL_CreateWindow("RetroStation", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN);
	SDL_Renderer* renderer = window != nullptr ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
	if (renderer == nullptr)
	{
		SDL_Log("Window or renderer failed: %s", SDL_GetError());
		SDL_Quit();
		return 1;
	}

	Grid grid;
	loadGrid(grid, renderer, appsDir);

	bool running = true;
	while (running)
	{
		bool reload = false;
		SDL_Event event;

		int width = 0;
		int height = 0;
		SDL_GetRendererOutputSize(renderer, &width, &height);
		layout(grid, width, height);

		while (SDL_PollEvent(&event))
		{
			switch (event.type)
			{
			case SDL_QUIT:
				running = false;
				break;

			case SDL_APP_DIDENTERFOREGROUND:
			case SDL_RENDER_DEVICE_RESET:
			case SDL_RENDER_TARGETS_RESET:
				// The apps may have changed while away, and the textures may be gone
				reload = true;
				break;

			case SDL_CONTROLLERDEVICEADDED:
				SDL_GameControllerOpen(event.cdevice.which);
				break;

			case SDL_CONTROLLERBUTTONDOWN:
				switch (event.cbutton.button)
				{
				case SDL_CONTROLLER_BUTTON_DPAD_LEFT: move(grid, -1, 0); break;
				case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: move(grid, 1, 0); break;
				case SDL_CONTROLLER_BUTTON_DPAD_UP: move(grid, 0, -1); break;
				case SDL_CONTROLLER_BUTTON_DPAD_DOWN: move(grid, 0, 1); break;
				case SDL_CONTROLLER_BUTTON_A: launchSelected(grid); break;
				default: break;
				}
				break;

			case SDL_KEYDOWN:
				switch (event.key.keysym.sym)
				{
				case SDLK_LEFT: move(grid, -1, 0); break;
				case SDLK_RIGHT: move(grid, 1, 0); break;
				case SDLK_UP: move(grid, 0, -1); break;
				case SDLK_DOWN: move(grid, 0, 1); break;
				case SDLK_RETURN:
				case SDLK_KP_ENTER:
				case SDLK_SPACE:
					launchSelected(grid);
					break;
				default: break; // the Back key included: a home screen has nowhere to go back to
				}
				break;

			case SDL_FINGERDOWN:
			{
				const int hit = tileAt(grid, (int)(event.tfinger.x * width), (int)(event.tfinger.y * height));
				if (hit >= 0)
				{
					grid.selected = hit;
					launchSelected(grid);
				}
				break;
			}

			default:
				break;
			}
		}

		if (reload)
			loadGrid(grid, renderer, appsDir);

		render(renderer, grid);
	}

	freeIcons(grid);
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
