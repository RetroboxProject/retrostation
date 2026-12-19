// Walking skeleton of RetroStation on Android.
//
// This is NOT EmulationStation yet. It exists to prove, end to end and with very little code, the
// parts that the port depends on:
//
//   * the activity is the home screen and SDL runs inside it;
//   * the list of installed apps and their icons are asked live to Android (AndroidBridge), like
//     any launcher does, and follow installs and removals;
//   * a controller, a keyboard or a finger can pick an app, and the launch goes through the same
//     AndroidBridge::run() that Utils::Platform::ProcessStartInfo::run() will call;
//   * the app is launched and forgotten: while it is not in front, the textures are released, and
//     they come back, lazily, when it is.
//
// When the real sources are linked into libmain.so, this file goes away (see android/README.md).

#include <SDL.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "platform/android/AndroidBridge.h"

namespace
{
	const int ICON_SIZE = 192;
	const int GAP = 24;
	const int MARGIN = 48;
	const int BORDER = 4;

	// Icons are fetched a few per frame, so that a screen full of new ones does not freeze the UI
	const int ICONS_PER_FRAME = 4;

	struct Tile
	{
		AndroidBridge::AppInfo app;
		SDL_Texture* icon = nullptr;
		bool iconMissing = false;
	};

	struct Grid
	{
		std::vector<Tile> tiles;
		int version = -1;
		int selected = 0;
		int firstRow = 0;
		int columns = 1;
		int rowsVisible = 1;
		int left = 0;
	};

	// Single quotes, so that the Kotlin side reads the component back as one word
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

	// Gives the textures back. The tiles keep their place: the icons are loaded again when drawn.
	void freeIcons(Grid& grid)
	{
		for (Tile& tile : grid.tiles)
		{
			if (tile.icon != nullptr)
				SDL_DestroyTexture(tile.icon);

			tile.icon = nullptr;
			tile.iconMissing = false;
		}
	}

	void loadList(Grid& grid)
	{
		freeIcons(grid);
		grid.tiles.clear();

		// The version first: a change during the query is then noticed at the next check
		grid.version = AndroidBridge::appsVersion();

		for (const AndroidBridge::AppInfo& app : AndroidBridge::listApps())
		{
			Tile tile;
			tile.app = app;
			grid.tiles.push_back(std::move(tile));
		}

		grid.selected = std::min(grid.selected, std::max(0, (int)grid.tiles.size() - 1));
		SDL_Log("Loaded %d apps (version %d)", (int)grid.tiles.size(), grid.version);
	}

	void loadIcon(SDL_Renderer* renderer, Tile& tile)
	{
		std::vector<unsigned char> rgba;
		if (!AndroidBridge::loadAppIcon(tile.app.component, ICON_SIZE, rgba))
		{
			tile.iconMissing = true;
			return;
		}

		SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, ICON_SIZE, ICON_SIZE);
		if (texture == nullptr)
		{
			tile.iconMissing = true;
			return;
		}

		SDL_UpdateTexture(texture, nullptr, rgba.data(), ICON_SIZE * 4);
		SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
		tile.icon = texture;
	}

	void layout(Grid& grid, int width, int height)
	{
		const int cell = ICON_SIZE + GAP;
		grid.columns = std::max(1, (width - 2 * MARGIN + GAP) / cell);
		grid.rowsVisible = std::max(1, (height - 2 * MARGIN + GAP) / cell);
		grid.left = (width - (grid.columns * cell - GAP)) / 2;

		const int row = grid.selected / grid.columns;
		if (row < grid.firstRow)
			grid.firstRow = row;
		else if (row >= grid.firstRow + grid.rowsVisible)
			grid.firstRow = row - grid.rowsVisible + 1;
	}

	int firstVisible(const Grid& grid)
	{
		return grid.firstRow * grid.columns;
	}

	int lastVisible(const Grid& grid)
	{
		return std::min((int)grid.tiles.size(), firstVisible(grid) + grid.rowsVisible * grid.columns);
	}

	SDL_Rect tileRect(const Grid& grid, int index)
	{
		const int cell = ICON_SIZE + GAP;
		SDL_Rect rect;
		rect.x = grid.left + (index % grid.columns) * cell;
		rect.y = MARGIN + (index / grid.columns - grid.firstRow) * cell;
		rect.w = ICON_SIZE;
		rect.h = ICON_SIZE;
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

		const AndroidBridge::AppInfo& app = grid.tiles[grid.selected].app;
		const int result = AndroidBridge::run("android-launch " + shellQuote(app.component));
		SDL_Log("Launch of '%s' (%s) returned %d", app.label.c_str(), app.component.c_str(), result);
	}

	void render(SDL_Renderer* renderer, Grid& grid)
	{
		int loaded = 0;

		SDL_SetRenderDrawColor(renderer, 18, 18, 24, 255);
		SDL_RenderClear(renderer);

		for (int i = firstVisible(grid); i < lastVisible(grid); i++)
		{
			Tile& tile = grid.tiles[i];
			if (tile.icon == nullptr && !tile.iconMissing && loaded < ICONS_PER_FRAME)
			{
				loadIcon(renderer, tile);
				loaded++;
			}

			const SDL_Rect rect = tileRect(grid, i);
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
		for (int i = firstVisible(grid); i < lastVisible(grid); i++)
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
	// SDL_main() gets the arguments of StationActivity.getArguments(): the same flags as the desktop
	// binary. This skeleton has nothing to put in --home yet, but it must arrive.
	for (int i = 1; i + 1 < argc; i++)
		if (std::strcmp(argv[i], "--home") == 0)
			SDL_Log("--home %s", argv[i + 1]);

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
	loadList(grid);

	bool running = true;
	while (running)
	{
		int width = 0;
		int height = 0;
		SDL_GetRendererOutputSize(renderer, &width, &height);
		layout(grid, width, height);

		SDL_Event event;
		while (SDL_PollEvent(&event))
		{
			switch (event.type)
			{
			case SDL_QUIT:
				running = false;
				break;

			case SDL_APP_DIDENTERBACKGROUND:
			case SDL_RENDER_DEVICE_RESET:
			case SDL_RENDER_TARGETS_RESET:
				// Not in front, or the textures are gone anyway: give them back
				freeIcons(grid);
				break;

			case SDL_APP_DIDENTERFOREGROUND:
				// Apps may have been installed or removed while away
				if (AndroidBridge::appsVersion() != grid.version)
					loadList(grid);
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

		render(renderer, grid);
	}

	freeIcons(grid);
	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
