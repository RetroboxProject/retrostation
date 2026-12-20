#include "Sound.h"
#include "views/HomeView.h"

#include "guis/GuiSettings.h"
#include "components/OptionListComponent.h"
#include "components/SwitchComponent.h"
#include "views/ViewController.h"
#include "views/MainTabs.h"
#include "views/SystemView.h"
#include "views/GalleryView.h"
#include "views/AppsView.h"
#include "views/StatsView.h"
#include "GameSession.h"
#include "guis/GuiMenu.h"
#include "ApiSystem.h"
#include "guis/GuiFileBrowser.h"
#include "guis/GuiTileArtPicker.h"
#include "guis/GuiSideMenu.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "scrapers/TileArtScrape.h"
#include "views/ImagoPalette.h"
#include "views/WallpaperPatterns.h"
#include "Paths.h"
#include "views/UIModeController.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "utils/TimeUtil.h"
#include "FileData.h"
#include <map>
#include <unordered_map>
#include "SystemData.h"
#include "Settings.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"

#ifdef __ANDROID__
#include "platform/android/AndroidBridge.h"
#endif
#include <algorithm>
#include <chrono>
#include <functional>
#include <cmath>
#include <cstring>
#include "resources/TextureResource.h"

static const float PI = 3.14159265f;

// What is laid over the page to make a surface: the color of the text, faint (so white over a dark page, and
// dark over a light one)
static unsigned int faint(unsigned int alpha)
{
	return (ThemeData::getMenuTheme()->Text.color & 0xFFFFFF00) | (alpha & 0xFF);
}

static unsigned int withAlpha(unsigned int rgba, unsigned int alpha)
{
	return (rgba & 0xFFFFFF00) | (alpha & 0xFF);
}

// the directions that are held: the time before they repeat and the time between repeats

HomeView::HomeView(Window* window)
	: GuiComponent(window),
	mTileSelected(0), mOKButton("OK"), mRunning(nullptr), mDockFocus(false), mDock(0), mScroll(0), mClockElapsed(0), mNow(time(nullptr))
{
	mLocal = *localtime(&mNow);

	// before setSize(): the layout it triggers needs them
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("NO TILES: PRESS SELECT TO ADD SOME"));
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);

	mEditHint = std::unique_ptr<TextComponent>(new TextComponent(window));

	mTitle = std::unique_ptr<TextComponent>(new TextComponent(window));
	mTitle->setText(_("HOME"));
	mInfoName = std::unique_ptr<TextComponent>(new TextComponent(window));
	mInfoDetail = std::unique_ptr<TextComponent>(new TextComponent(window));

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		mDockIcon[i] = std::unique_ptr<ImageComponent>(new ImageComponent(window));
		mDockIcon[i]->setIsLinear(true);
	}

	for (int i = 0; i < 2; i++)
	{
		mDockDisc[i] = std::unique_ptr<ImageComponent>(new ImageComponent(window));
		mDockDisc[i]->setIsLinear(true);
		mDockShadow[i] = std::unique_ptr<ImageComponent>(new ImageComponent(window));
		mDockShadow[i]->setIsLinear(true);
	}

	mDockRing = std::unique_ptr<ImageComponent>(new ImageComponent(window));
	mDockRing->setIsLinear(true);

	mWallpaper = std::unique_ptr<WallpaperView>(new WallpaperView(window));

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	reload();
}

// ---------------------------------------------------------------------------------------------
// geometry

namespace
{
	// A finger on a tile for this long lifts it; on an empty place for this long, it begins the editing of the tiles
	const int LIFT_MS = 280;
	const int EMPTY_HOLD_MS = 450;
}

float HomeView::chipHeight() const
{
	return mainTopInset() * 0.8f / 1.1f;
}

// The area under the row of sections and over the help bar
Renderer::Rect HomeView::viewport() const
{
	int top = (int)(mainTopInset() + chipHeight() + mainTopInset() * 0.25f / 1.1f);
	int bottom = (int)(mSize.y() * 0.08f + dockHeight() + mSize.y() * 0.025f);
	int margin = (int)(mSize.x() * 0.03f);
	return Renderer::Rect(margin, top, std::max(1, (int)mSize.x() - 2 * margin), std::max(1, (int)mSize.y() - top - bottom));
}

// ---------------------------------------------------------------------------------------------
// the card of the running game and the dock

float HomeView::dockHeight() const
{
	return std::max(48.0f, mSize.y() * 0.09f);
}

// The bar of icons, over the help bar
Renderer::Rect HomeView::dockRect() const
{
	float h = dockHeight();
	float w = h * 1.5f * DOCK_COUNT;
	return Renderer::Rect((int)((mSize.x() - w) / 2), (int)(mSize.y() * 0.935f - h), (int)w, (int)h);
}

int HomeView::dockAt(int x, int y) const
{
	// (out of the screen while the tiles are edited, and on its way)
	if (mDockSlide > 0.0f)
		return -1;

	Renderer::Rect dock = dockRect();
	if (x < dock.x || x >= dock.x + dock.w || y < dock.y || y >= dock.y + dock.h)
		return -1;

	return std::min(DOCK_COUNT - 1, (x - dock.x) * DOCK_COUNT / dock.w);
}

float HomeView::cellSize() const
{
	return (float)viewport().h / (float)HomeLayout::ROWS;
}

// The size of what scrolls: the width of the dashboard
float HomeView::contentExtent() const
{
	// (while the tiles are edited there is room to drop one past the last: two more columns)
	return std::max(HomeLayout::columnCount(mCells) + (mTileMode == TileMode::Edit ? 2 : 0), mTileSelected < 0 ? mCursorCol + 1 : 0) * cellSize();
}

void HomeView::clampScroll()
{
	mScroll = std::min(std::max(mScroll, 0.0f), std::max(0.0f, contentExtent() - (float)viewport().w));
}

// ---------------------------------------------------------------------------------------------
// loading

namespace
{
	// What the tiles ask for while they are being built, looked up once: every tile of a shortcut would otherwise go
	// over all the games of its system, and the one that continues over all the games of the library
	struct GameIndex
	{
		std::map<std::string, std::unordered_map<std::string, FileData*>> byPath;
		FileData* last = nullptr;
		bool lastKnown = false;
	};

	GameIndex* sIndex = nullptr;
}

FileData* HomeView::findGame(const std::string& systemName, const std::string& path)
{
	SystemData* system = SystemData::getSystem(systemName);
	if (system == nullptr)
		return nullptr;

	if (sIndex != nullptr)
	{
		auto inserted = sIndex->byPath.emplace(systemName, std::unordered_map<std::string, FileData*>());
		if (inserted.second)
			for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME))
				inserted.first->second.emplace(game->getPath(), game);

		auto found = inserted.first->second.find(path);
		return found != inserted.first->second.end() ? found->second : nullptr;
	}

	for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME))
		if (game->getPath() == path)
			return game;

	return nullptr;
}

// The path of the game of a system that has a file name (the tiles of the files keep only that)
static std::string pathOfFile(const std::string& platform, const std::string& filename)
{
	SystemData* system = SystemData::getSystem(platform);
	if (system == nullptr)
		return "";

	for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME))
		if (Utils::FileSystem::getFileName(game->getPath()) == filename)
			return game->getPath();

	return "";
}

// The tiles saved. When there is no folder of them yet, what was in the setting "HomeTiles" (or the default layout)
// goes to it first
static std::vector<HomeLayout::Tile> loadSavedTiles(std::vector<std::string>* removed)
{
	const std::string dir = HomeLayout::tilesDir();

	if (!Utils::FileSystem::isDirectory(dir))
	{
		const std::string saved = Settings::getInstance()->getString("HomeTiles");

		// nothing saved: the default layout; a layout emptied on purpose was saved as "-"
		std::vector<HomeLayout::Tile> tiles = saved.empty() ? HomeLayout::defaults() : HomeLayout::parse(saved);
		HomeLayout::ensureNowPlaying(tiles);

		if (HomeLayout::save(dir, tiles) && !saved.empty())
		{
			Settings::getInstance()->setString("HomeTiles", "");
			Settings::getInstance()->saveFile();
		}
	}

	return HomeLayout::load(dir, pathOfFile, removed);
}

void HomeView::reloadTiles()
{
	std::vector<std::string> removed;
	mTiles = loadSavedTiles(&removed);
	if (!removed.empty())
		mWindow->displayNotificationMessage(std::to_string(removed.size()) + " " + _("TILES REMOVED BECAUSE THEIR FILES WERE NOT RIGHT"));

	HomeLayout::ensureNowPlaying(mTiles);
	mCells = HomeLayout::place(mTiles);
	HomeLayout::fix(mTiles); // each tile keeps the place it has: they only move when the user moves them
	if (mTileSelected < 0)
		mTileSelected = tileAtCell(mCursorCol, mCursorRow); // still an empty cell, unless a tile came to it
	else
		mTileSelected = std::min(mTileSelected, std::max(0, (int)mTiles.size() - 1));
}

// The tile that has a cell (-1 if it is empty)
int HomeView::tileAtCell(int col, int row) const
{
	for (int i = 0; i < (int)mCells.size(); i++)
		if (col >= mCells[i].col && col < mCells[i].col + mCells[i].w && row >= mCells[i].row && row < mCells[i].row + mCells[i].h)
			return i;

	return -1;
}

// The cursor goes on empty cells too, up to two columns past the last one with a tile
int HomeView::lastCursorColumn() const
{
	return std::min(HomeLayout::MAX_COLUMNS - 1, HomeLayout::columnCount(mCells) + 1);
}

void HomeView::saveTiles()
{
	HomeLayout::save(HomeLayout::tilesDir(), mTiles);
}

void HomeView::reload()
{
	reloadTiles();
	relayout();
}

// Builds the texts, icons and positions for the current size
void HomeView::relayout()
{
	auto theme = ThemeData::getMenuTheme();

	float y = mainTopInset();

	mEditHint->setFont(theme->TextSmall.font);
	mEditHint->setHorizontalAlignment(ALIGN_RIGHT);
	mEditHint->setVerticalAlignment(ALIGN_CENTER);
	mEditHint->setPosition((float)viewport().x, y);
	mEditHint->setSize((float)viewport().w - chipHeight() * 1.3f, chipHeight()); // (the button + is at the end)

	// the name of the dashboard, where the chips of the drawer are
	applyTitle();
	mTitle->setFont(Font::get((int)std::max(12.0f, chipHeight() * 0.62f), theme->Title.font->getPath()));
	mTitle->setHorizontalAlignment(ALIGN_LEFT);
	mTitle->setVerticalAlignment(ALIGN_CENTER);
	mTitle->setPosition((float)viewport().x + chipHeight() * 0.1f, y);
	mTitle->setSize((float)viewport().w * 0.5f, chipHeight());

	relayoutInfo();

	mEmpty->setFont(theme->Text.font);
	mEmpty->setColor(theme->Text.color);
	mEmpty->setPosition(0, mSize.y() * 0.45f);
	mEmpty->setSize(mSize.x(), mSize.y() * 0.1f);

	relayoutTiles();
	relayoutDock();
	refreshClock();

	clampScroll();
	ensureVisible();
}

void HomeView::relayoutDock()
{
	// Remix Icon's, which a theme can replace with the icons of its menu (menuIcons, the same element
	// that carries the icons of the main menu: the names are iconDockApps, iconDockLibrary,
	// iconDockSettings and iconDockPower); they are drawn in the color of the menu text
	static const char* themeNames[DOCK_COUNT] = { "iconDockApps", "iconDockLibrary", "iconDockScreenshots", "iconDockStats", "iconDockSettings", "iconDockPower" };
	static const char* defaults[DOCK_COUNT] = { ":/dock/apps.svg", ":/dock/library.svg", ":/dock/screenshots.svg", ":/dock/stats.svg", ":/dock/settings.svg", ":/dock/power.svg" };

	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect dock = dockRect();
	float cell = (float)dock.w / DOCK_COUNT;
	float side = dock.h * 0.56f;

	// the pictures of the circles, sized for this dock (the SVGs are written once for each size)
	const float diameter = dock.h * 0.92f;
	const float line = uiLine();
	const float halo = std::max(1.5f, line * 0.4f);
	const float outer = 2 * halo + line;
	const float lift = 1.1f;

	const std::string folder = Paths::getUserEmulationStationPath() + "/cache/dock";
	Utils::FileSystem::createDirectory(folder);

	// (a file that is missing, damaged or left by an older version is written again)
	const auto write = [&folder](const std::string& name, const std::string& svg)
	{
		const std::string path = folder + "/" + name + ".svg";
		if (!Utils::FileSystem::exists(path) || Utils::FileSystem::readAllText(path) != svg)
		{
			FILE* file = fopen(path.c_str(), "wb");
			if (file != nullptr)
			{
				fwrite(svg.data(), 1, svg.size(), file);
				fclose(file);
				Utils::FileSystem::forgetFile(path); // (it was asked for before it existed: the first start did not draw them)
			}
			else
				LOG(LogError) << "Cannot write the dock picture " << path;
		}
		return path;
	};

	const std::string tag = std::to_string((int)std::round(diameter * 10)) + "_" + std::to_string((int)std::round(line * 10));

	// everything is drawn in a box whose side is 1000 units, the circle in the middle
	const auto px = [](float value) { return std::to_string((int)std::round(value)); };
	const auto num = [](float value) { return std::to_string((int)std::round(value)); };

	for (int i = 0; i < 2; i++)
	{
		const float d = i == 1 ? diameter * lift : diameter;

		// the circle, white so that the color of each icon tints it
		mDockDisc[i]->setImage(write("disc_" + px(d), "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + px(d) + "\" height=\"" + px(d) + "\" viewBox=\"0 0 1000 1000\"><circle cx=\"500\" cy=\"500\" r=\"500\" fill=\"#ffffff\"/></svg>"));
		mDockDisc[i]->setResize((float)std::round(d), (float)std::round(d));
		mDockDisc[i]->setOrigin(0.5f, 0.5f);

		// the soft shadow: a gradient from the edge of the circle outwards (it is only outside of it, the circle covers the rest)
		mDockShadow[i]->setImage(write("shadow_" + px(d), "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + px(d * 2) + "\" height=\"" + px(d * 2) + "\" viewBox=\"0 0 2000 2000\"><defs><radialGradient id=\"g\" cx=\"1000\" cy=\"1000\" r=\"1000\" gradientUnits=\"userSpaceOnUse\">"
			"<stop offset=\"0.5\" stop-color=\"#000000\" stop-opacity=\"1\"/><stop offset=\"0.6\" stop-color=\"#000000\" stop-opacity=\"0.8\"/>"
			"<stop offset=\"0.7\" stop-color=\"#000000\" stop-opacity=\"0.4\"/><stop offset=\"0.8\" stop-color=\"#000000\" stop-opacity=\"0.15\"/>"
			"<stop offset=\"0.9\" stop-color=\"#000000\" stop-opacity=\"0.03\"/><stop offset=\"1\" stop-color=\"#000000\" stop-opacity=\"0\"/></radialGradient></defs>"
			"<circle cx=\"1000\" cy=\"1000\" r=\"1000\" fill=\"url(#g)\"/></svg>"));
		mDockShadow[i]->setResize((float)(2 * (int)std::round(d)), (float)(2 * (int)std::round(d)));
		mDockShadow[i]->setOrigin(0.5f, 0.5f);
	}

	// the ring of the cursor: a dark halo on each side of a white stroke, all of it outside of the circle (units: 1000 = the diameter)
	{
		const float d = diameter * lift;
		const float u = 1000.0f / d; // units for one pixel
		const float h = halo * u, l = line * u, o = outer * u;
		const float size = 1000.0f + 2 * o;
		const float middle = 500.0f + h + l / 2; // radius of the middle of the main stroke

		std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + px(size / u) + "\" height=\"" + px(size / u) + "\" viewBox=\"0 0 " + num(size) + " " + num(size) + "\" fill=\"none\">";
		const auto ring = [&](float radius, float width, const char* color)
		{
			svg += "<circle cx=\"" + num(size / 2) + "\" cy=\"" + num(size / 2) + "\" r=\"" + std::to_string(radius) + "\" stroke=\"" + color + "\" stroke-width=\"" + std::to_string(width) + "\"/>";
		};
		ring(500.0f + h / 2, h, "#000000");
		ring(middle, l, "#ffffff");
		ring(500.0f + h + l + h / 2, h, "#000000");
		svg += "</svg>";

		mDockRing->setImage(write("ring2_" + tag, svg));
		mDockRing->setResize((float)std::round(size / u), (float)std::round(size / u));
		mDockRing->setOrigin(0.5f, 0.5f);
	}

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		std::string path = theme->getMenuIcon(themeNames[i]);
		mDockIcon[i]->setImage(path.empty() ? defaults[i] : path);
		mDockIcon[i]->setMaxSize(side, side);
		mDockIcon[i]->setOrigin(0.5f, 0.5f);
		mDockIcon[i]->setPosition(dock.x + (i + 0.5f) * cell, dock.y + dock.h / 2.0f);
	}
}

// What a game offers as the picture of a tile: each image of its media that exists, and those downloaded for tiles
std::vector<HomeView::Art> HomeView::artworkOf(FileData* game)
{
	std::vector<Art> choices;
	if (game == nullptr)
		return choices;

	FileData* source = game->getSourceFileData();
	for (const MetaDataDecl& decl : MetaDataList::getMDD())
	{
		if (decl.type != MetaDataType::MD_PATH || decl.id == MetaDataId::Video || decl.id == MetaDataId::Manual || decl.id == MetaDataId::Magazine)
			continue;

		std::string path = source->getMetadata().get(decl.key);
		if (path.empty() || !Utils::FileSystem::isImage(path) || !Utils::FileSystem::exists(path))
			continue;

		bool seen = false;
		for (const Art& art : choices)
			seen |= art.path == path;

		if (!seen)
			choices.push_back({ Utils::String::toUpper(decl.displayName), path });
	}

	// and what was scraped from SteamGridDB for the tiles
	for (const TileArtScrape::Picture& picture : TileArtScrape::savedPictures(game))
		choices.push_back({ picture.label, picture.path });

	return choices;
}

// The picture a tile of a game or an app shows: the one chosen for it if the game still has it, else the usual one
std::string HomeView::tileArtwork(const HomeLayout::Tile& tile, FileData* game, bool app, bool& custom)
{
	custom = false;
	if (game == nullptr)
		return "";

	if (!tile.art.empty())
		for (const Art& art : artworkOf(game))
			if (art.path == tile.art)
			{
				custom = true;
				return art.path;
			}

	// the kind of picture the tile asks for, among those of the media of the frontend
	if (!tile.picture.empty())
	{
		std::string picture = TileArtScrape::picturePath(game, tile.picture);
		if (!picture.empty())
		{
			custom = true;
			return picture;
		}
	}

	if (app)
		return AppsView::iconOf(game);

	return !game->getImagePath().empty() ? game->getImagePath() : AppsView::iconOf(game);
}

// The game played last (not an app): the one the continue tile goes on with
FileData* HomeView::lastPlayedGame() const
{
	if (sIndex != nullptr && sIndex->lastKnown)
		return sIndex->last;

	FileData* last = nullptr;
	std::string lastTime;

	for (SystemData* system : SystemData::sSystemVector)
	{
		if (system->isCollection() || system->isHomeOnly())
			continue;

		for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME))
		{
			const std::string& played = game->getMetadata().get(MetaDataId::LastPlayed);
			// (a game that was never played has the date ES gives it)
			if (played.compare(0, 4, "1971") >= 0 && played > lastTime)
			{
				lastTime = played;
				last = game;
			}
		}
	}

	if (sIndex != nullptr)
	{
		sIndex->last = last;
		sIndex->lastKnown = true;
	}

	return last;
}

void HomeView::relayoutTiles(bool reuse)
{
	GameIndex index;
	sIndex = &index;
	struct Release
	{
		~Release() { sIndex = nullptr; }
	} release;

	mInfoKey = "?"; // (the views are rebuilt: what is shown about the tile is read again)
	auto theme = ThemeData::getMenuTheme();
	float cell = cellSize();

	// (the old views stay alive until the new ones are made, reused or not: their pictures stay loaded in the
	// texture cache, and the new views get them at once instead of showing a blank tile until they are read again)
	std::vector<TileView> old = std::move(mTileViews);

	mTileViews.clear();
	mTileViews.resize(mTiles.size());

	for (int i = 0; i < (int)mTiles.size(); i++)
	{
		const HomeLayout::Tile& tile = mTiles[i];
		TileView& view = mTileViews[i];
		const HomeLayout::Cell& place = mCells[i];

		// (a view is the same for a tile of the same size: where it is does not matter, it is placed when it is drawn)
		const std::string key = HomeLayout::identity(tile) + "|" + std::to_string(place.w) + "x" + std::to_string(place.h) + "|" + std::to_string((int)(cell * 100));
		bool reused = false;
		for (TileView& before : old)
			if (reuse && !before.key.empty() && before.key == key)
			{
				view = std::move(before);
				before.key.clear();
				reused = true;
				break;
			}

		if (reused)
			continue;

		view.key = key;

		float w = place.w * cell, h = place.h * cell;
		float pad = cell * 0.08f;

		auto text = [&](float size, float tx, float ty, float tw, float th, Alignment horizontal)
		{
			std::unique_ptr<TextComponent> t(new TextComponent(mWindow));
			t->setFont(Font::get((int)std::max(8.0f, size), theme->Text.font->getPath()));
			t->setHorizontalAlignment(horizontal);
			t->setVerticalAlignment(ALIGN_CENTER);
			t->setPosition(tx, ty);
			t->setSize(tw, th);
			return t;
		};

		view.game = nullptr;
		view.cover = false;

		// A game or an app in the way of the one that is running: its picture covers the tile (an app's
		// icon stays whole, unless a picture was chosen for it), with what it is up on the left and the
		// name down on the left (it moves when it does not fit, see renderRunning)
		auto cover = [&](const std::string& head, bool app, bool labels)
		{
			float inset = cell * 0.03f;
			float edge = cell * 0.06f;

			bool custom = false;
			std::string image = tileArtwork(tile, view.game, app, custom);
			view.cover = !image.empty() && (!app || custom);

			view.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
			if (!image.empty())
				view.icon->setImage(image);
			view.icon->setOrigin(0.5f, 0.5f);

			float headSize = std::max(9.0f, std::min(cell * 0.14f, h * 0.12f));
			float titleSize = std::max(10.0f, std::min(cell * 0.19f, h * 0.17f));
			float headH = headSize * 1.6f, titleH = titleSize * 1.6f;

			// at the top, with more weight (the font the theme gives to titles): what it is
			view.small = text(headSize, inset + edge, inset + edge * 0.6f, w - 2 * (inset + edge), headH, ALIGN_LEFT);
			view.small->setFont(Font::get((int)headSize, theme->Title.font->getPath()));
			view.small->setText(head);

			// at the bottom: the name; if it does not fit, it moves
			view.label = text(titleSize, 0, 0, 10, titleH, ALIGN_LEFT);
			view.label->setText(view.name);
			float textWidth = view.label->getFont()->sizeText(view.name).x();
			view.label->setSize(textWidth + 4, titleH);

			if (view.cover)
			{
				// the picture covers the tile (a little more, so the edges are cut), and what is
				// outside is cropped when drawn
				view.icon->setMinSize((w - 2 * inset) * 1.1f, (h - 2 * inset) * 1.1f);
				view.icon->setPosition(w / 2, h / 2);
			}
			else
			{
				float side = labels ? std::max(8.0f, std::min(w - 2 * pad, h - headH - titleH - 4 * edge)) : std::max(8.0f, std::min(w, h) - 2 * inset); // (an icon that is a whole square fills the tile)
				view.icon->setMaxSize(side, side);
				view.icon->setPosition(w / 2, h / 2);

				if (image.empty())
				{
					view.initial = text(side * 0.5f, (w - side) / 2, (h - side) / 2, side, side, ALIGN_CENTER);
					view.initial->setFont(Font::get((int)std::max(8.0f, side * 0.5f), theme->Title.font->getPath()));
					view.initial->setText(view.name.empty() ? "?" : view.name.substr(0, 1));
				}
			}
		};

		// nothing to show (nothing running, nothing played yet): the generic icon and what it says
		auto idleTile = [&]()
		{
			view.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
			view.icon->setImage(":/nowplaying.svg");
			view.icon->setOrigin(0.5f, 0.5f);

			float labelH = std::min(cell * 0.3f, h * 0.28f);
			float side = std::max(8.0f, std::min(w - 2 * pad, h - labelH - 2 * pad));
			view.icon->setMaxSize(side * 0.7f, side * 0.7f);
			view.icon->setPosition(w / 2, pad + side / 2);

			view.label = text(theme->TextSmall.font->getSize(), pad, h - labelH, w - 2 * pad, labelH, ALIGN_CENTER);
			view.label->setFont(theme->TextSmall.font);
			view.label->setText(view.name);
		};

		switch (tile.kind)
		{
		case HomeLayout::Kind::Continue:
		{
			view.game = lastPlayedGame();
			view.name = view.game != nullptr ? view.game->getName() : _("NOTHING PLAYED YET");

			if (view.game == nullptr)
				idleTile();
			else
				cover(_("CONTINUE"), false, false);
			break;
		}

		case HomeLayout::Kind::Shortcut:
		{
			view.game = findGame(tile.system, tile.path);
			view.name = view.game ? view.game->getName() : Utils::FileSystem::getStem(tile.path);

			bool app = view.game != nullptr && AppsView::isApp(view.game);
			std::string head = app || view.game == nullptr || view.game->getSystem() == nullptr ? _("APP") : Utils::String::toUpper(view.game->getSystem()->getFullName());
			// what a shortcut is goes at the foot of the screen (see refreshInfo), not over the tile
			cover(head, app, false);
			break;
		}

		case HomeLayout::Kind::NowPlaying:
		{
			// an app, a game or nothing
			bool active = GameSession::isActive();
			FileData* running = active ? GameSession::runningGame() : nullptr;
			bool app = running != nullptr && AppsView::isApp(running);

			view.game = running;
			view.name = active ? GameSession::runningGameName() : _("NOTHING RUNNING");

			if (!active)
			{
				idleTile();
				break;
			}

			cover(app ? pgettext("a running application", "NOW RUNNING") : pgettext("a running game", "NOW PLAYING"), app, true);

			mMarqueeMs = 0;
			break;
		}

		case HomeLayout::Kind::DigitalClock:
			view.big = text(std::min(h * 0.4f, w * 0.2f), 0, h * 0.1f, w, h * 0.5f, ALIGN_CENTER);
			view.small = text(std::min(h * 0.14f, w * 0.07f), 0, h * 0.6f, w, h * 0.3f, ALIGN_CENTER);
			break;

		case HomeLayout::Kind::Date:
			view.big = text(std::min(h * 0.5f, w * 0.5f), 0, h * 0.08f, w, h * 0.6f, ALIGN_CENTER);
			view.small = text(std::min(h * 0.13f, w * 0.11f), 0, h * 0.66f, w, h * 0.26f, ALIGN_CENTER);
			break;

		default:
			break;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// what the selected shortcut is, at the foot of the screen, and the scroll bar

static std::string yearOf(FileData* game)
{
	std::string date = game->getSourceFileData()->getMetadata().get(MetaDataId::ReleaseDate);
	if (date.size() < 4)
		return "";

	for (int i = 0; i < 4; i++)
		if (date[i] < '0' || date[i] > '9')
			return "";

	return date.substr(0, 4) == "0000" ? "" : date.substr(0, 4);
}

// Fits a text to a width: what does not fit is cut, with an ellipsis
static std::string fitText(const std::shared_ptr<Font>& font, const std::string& text, float width)
{
	if (font->sizeText(text).x() <= width)
		return text;

	std::string cut = text;
	while (!cut.empty() && font->sizeText(cut + "...").x() > width)
		cut = Utils::String::trim(cut.substr(0, Utils::String::prevCursor(cut, cut.size())));

	return cut + "...";
}

void HomeView::relayoutInfo()
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect dock = dockRect();
	float pad = dock.h * 0.12f;

	// the room left of the dock
	float x = (float)viewport().x + mSize.y() * 0.01f;
	float w = std::max(10.0f, (float)dock.x - pad - x - mSize.x() * 0.02f);

	float nameH = std::max(14.0f, mSize.y() * 0.04f);
	float detailH = std::max(10.0f, mSize.y() * 0.026f);
	float top = dock.y + dock.h / 2.0f - (nameH + detailH) / 2.0f;

	mInfoName->setFont(Font::get((int)(nameH * 0.78f), theme->Title.font->getPath()));
	mInfoName->setHorizontalAlignment(ALIGN_LEFT);
	mInfoName->setVerticalAlignment(ALIGN_CENTER);
	mInfoName->setPosition(x, top);
	mInfoName->setSize(w, nameH);

	mInfoDetail->setFont(theme->TextSmall.font);
	mInfoDetail->setHorizontalAlignment(ALIGN_LEFT);
	mInfoDetail->setVerticalAlignment(ALIGN_CENTER);
	mInfoDetail->setPosition(x, top + nameH);
	mInfoDetail->setSize(w, detailH);

	mInfoKey.clear();
	refreshInfo();
}

// The name, the console and the year of the pinned game (or the kind of app) that has the cursor
void HomeView::refreshInfo()
{
	FileData* game = nullptr;
	if (!mDockFocus && mTileSelected >= 0 && mTileSelected < (int)mTiles.size() && mTileSelected < (int)mTileViews.size() &&
		(mTiles[mTileSelected].kind == HomeLayout::Kind::Shortcut || mTiles[mTileSelected].kind == HomeLayout::Kind::Continue))
		game = mTileViews[mTileSelected].game;

	std::string key = game ? game->getSystemName() + "|" + game->getPath() : "";
	if (key == mInfoKey)
		return;

	mInfoKey = key;
	if (game == nullptr)
	{
		mInfoName->setText("");
		mInfoDetail->setText("");
		return;
	}

	std::string detail;
	if (AppsView::isApp(game))
		detail = _("APP");
	else
	{
		if (game->getSystem() != nullptr)
			detail = Utils::String::toUpper(game->getSystem()->getFullName());

		std::string year = yearOf(game);
		if (!year.empty())
			detail += (detail.empty() ? "" : "  -  ") + year;
	}

	mInfoName->setText(fitText(mInfoName->getFont(), game->getName(), mInfoName->getSize().x()));
	mInfoDetail->setText(fitText(mInfoDetail->getFont(), detail, mInfoDetail->getSize().x()));
}

void HomeView::renderInfo(const Transform4x4f& trans)
{
	refreshInfo();
	if (mInfoKey.empty())
		return;

	auto theme = ThemeData::getMenuTheme();
	mInfoName->setColor(theme->Text.color);
	mInfoDetail->setColor(withAlpha(theme->Text.color, 0xB0));
	mInfoName->render(trans);
	mInfoDetail->render(trans);
}

// Under the tiles, over the dock: only when the dashboard is wider than the screen
Renderer::Rect HomeView::scrollbarRect() const
{
	Renderer::Rect view = viewport();
	int height = (int)std::max(4.0f, mSize.y() * 0.008f);
	return Renderer::Rect(view.x, view.y + view.h + (int)(mSize.y() * 0.009f), view.w, height);
}

bool HomeView::scrollbarAt(int x, int y) const
{
	if (contentExtent() <= (float)viewport().w)
		return false;

	// (generous: it is touched with a finger)
	Renderer::Rect bar = scrollbarRect();
	int slack = (int)(mSize.y() * 0.02f);
	return x >= bar.x && x < bar.x + bar.w && y >= bar.y - slack && y < bar.y + bar.h + slack;
}

void HomeView::scrollbarTo(int x)
{
	Renderer::Rect bar = scrollbarRect();
	float visible = (float)viewport().w, extent = contentExtent();
	float thumb = std::max((float)bar.h * 3.0f, bar.w * visible / extent);
	float t = (x - bar.x - thumb / 2.0f) / std::max(1.0f, bar.w - thumb);

	mScroll = std::min(std::max(t, 0.0f), 1.0f) * (extent - visible);
	clampScroll();
}

void HomeView::renderScrollbar(const Transform4x4f& trans)
{
	float visible = (float)viewport().w, extent = contentExtent();
	if (extent <= visible)
		return;

	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect bar = scrollbarRect();
	float thumb = std::max((float)bar.h * 3.0f, bar.w * visible / extent);
	float position = (mScroll / (extent - visible)) * (bar.w - thumb);

	Renderer::setMatrix(trans);
	drawPanel((float)bar.x, (float)bar.y, (float)bar.w, (float)bar.h, withAlpha(theme->Text.color, 0x28), bar.h / 2.0f);
	drawPanel(bar.x + position, (float)bar.y, thumb, (float)bar.h, withAlpha(theme->Text.color, mBarDrag ? 0xE0 : 0xB0), bar.h / 2.0f);
}

void HomeView::refreshClock()
{
	mNow = time(nullptr);
	mLocal = *localtime(&mNow);
	const struct tm& local = mLocal;
	char buffer[64];

	for (int i = 0; i < (int)mTiles.size() && i < (int)mTileViews.size(); i++)
	{
		TileView& view = mTileViews[i];
		auto theme = ThemeData::getMenuTheme();

		if (mTiles[i].kind == HomeLayout::Kind::DigitalClock)
		{
			strftime(buffer, sizeof(buffer), Settings::getInstance()->getBool("ClockMode12") ? "%I:%M %p" : "%H:%M", &local);
			view.big->setText(buffer);
			strftime(buffer, sizeof(buffer), "%A %d %B", &local);
			view.small->setText(Utils::String::toUpper(buffer));
		}
		else if (mTiles[i].kind == HomeLayout::Kind::Date)
		{
			strftime(buffer, sizeof(buffer), "%d", &local);
			view.big->setText(buffer);
			strftime(buffer, sizeof(buffer), "%a %b", &local);
			view.small->setText(Utils::String::toUpper(buffer));
		}
		else
			continue;

		view.big->setColor(theme->Text.color);
		view.small->setColor(theme->Text.color);
	}
}

// What the now playing tile shows follows what is running: it is built again when that changes
void HomeView::refreshRunning()
{
	mRunning = GameSession::runningGame();

	std::string key = GameSession::isActive() ? ("1|" + GameSession::runningGameName() + "|" + (mRunning ? mRunning->getPath() : "")) : "0";
	if (key == mRunningKey)
		return;

	mRunningKey = key;
	relayoutTiles();
	refreshClock();
}

// The name of Home at the top of the dashboard: the one the user gave it, or "HOME"
void HomeView::applyTitle()
{
	const std::string name = Settings::getInstance()->getString("HomeTitle");
	mTitle->setText(name.empty() ? _("HOME") : name);
}

// Coming back to Home costs nothing when nothing changed (the running game is followed by refreshRunning)
void HomeView::onShow()
{
	GuiComponent::onShow();

	// (a direction that was held when Home went away has no release to end it)
	// (what has the cursor, the dock or a tile, stays as it was left)
	mHeld.release();

	// (the editing of the tiles is not kept for when Home comes back)
	endEdit();
	applyStale();

	const size_t stamp = AppsView::sourceStamp();
	if (!mLoaded || stamp != mSourceStamp)
	{
		mLoaded = true;
		mSourceStamp = stamp;
		reload();
		return;
	}

	// a game was played meanwhile: the tile that continues it shows the new one
	for (int i = 0; i < (int)mTiles.size() && i < (int)mTileViews.size(); i++)
		if (mTiles[i].kind == HomeLayout::Kind::Continue)
		{
			if (mTileViews[i].game != lastPlayedGame())
				relayoutTiles();

			break;
		}
}

void HomeView::activateDock(int index)
{
	Window* window = mWindow;

	switch (index)
	{
	case DOCK_APPS:
		ViewController::get()->goToTab(TAB_APPS);
		break;

	case DOCK_LIBRARY:
		ViewController::get()->goToTab(TAB_LIBRARY);
		break;

	case DOCK_SCREENSHOTS:
#ifdef __ANDROID__
		// On Android it is the gallery that the system has by default, an app like any other (no tracking, nothing special);
		// only if there is none, the screenshots of the frontend
		if (AndroidBridge::run("android-gallery") == 0)
			break;
#endif
		if (GalleryView::hasScreenshots())
			ViewController::get()->goToTab(TAB_GALLERY);
		else
			window->displayNotificationMessage(_("THERE ARE NO SCREENSHOTS"));
		break;

	case DOCK_STATS:
		ViewController::get()->goToTab(TAB_STATS);
		break;

	case DOCK_START:
		if (!UIModeController::getInstance()->isUIModeKid())
			window->pushGui(new GuiMenu(window));
		break;

	case DOCK_POWER:
#ifdef __ANDROID__
		// The rebooter of Switchroot if it is installed; if not, the power menu of Android (it needs the accessibility
		// service of the power menu, which the user turns on in the system settings of the frontend). Without either,
		// the menu of the frontend.
		if (AndroidBridge::run("android-rebooter") == 0 || AndroidBridge::run("android-power-dialog") == 0)
			break;
#endif
		GuiMenu::openQuitMenu_static(window);
		break;
	}
}

void HomeView::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	relayout();
}

// ---------------------------------------------------------------------------------------------
// navigation

void HomeView::ensureVisible()
{
	if (mTileSelected >= (int)mCells.size())
		return;

	float cell = cellSize();
	float left = mTileSelected < 0 ? mCursorCol * cell : mCells[mTileSelected].col * cell;
	float right = mTileSelected < 0 ? left + cell : left + mCells[mTileSelected].w * cell;

	if (left < mScroll)
		mScroll = left;
	else if (right > mScroll + viewport().w)
		mScroll = right - viewport().w;

	clampScroll();
}

void HomeView::move(int dx, int dy)
{
	// the dock is under the content
	if (mDockFocus)
	{
		if (dx != 0)
			mDock = std::min(std::max(mDock + dx, 0), (int)DOCK_COUNT - 1);
		else if (dy < 0)
			mDockFocus = false;
		return;
	}

	bool dockAllowed = mTileMode == TileMode::None;

	// the box the cursor is in: its cell, or the tile that has it; a step goes out of the box
	HomeLayout::Cell box = { mCursorCol, mCursorRow, 1, 1 };
	if (mTileSelected >= 0 && mTileSelected < (int)mCells.size())
	{
		box = mCells[mTileSelected];

		// the tile was chosen some other way (a touch, a new tile): the cursor goes to its first cell
		if (mCursorCol < box.col || mCursorCol >= box.col + box.w || mCursorRow < box.row || mCursorRow >= box.row + box.h)
		{
			mCursorCol = box.col;
			mCursorRow = box.row;
		}
	}

	int nextCol = dx < 0 ? box.col - 1 : dx > 0 ? box.col + box.w : mCursorCol;
	int nextRow = dy < 0 ? box.row - 1 : dy > 0 ? box.row + box.h : mCursorRow;

	if (nextRow >= HomeLayout::ROWS)
	{
		if (dockAllowed)
			mDockFocus = true;
		return;
	}

	if (nextCol < 0 || nextRow < 0 || nextCol > lastCursorColumn())
		return;

	mCursorCol = nextCol;
	mCursorRow = nextRow;
	mTileSelected = tileAtCell(nextCol, nextRow);
	ensureVisible();
}

// ---------------------------------------------------------------------------------------------
// actions

void HomeView::launchGame(FileData* game)
{
	if (game != nullptr)
	{
		Sound::navigation(Sound::Nav::Launch);
		ViewController::get()->launch(game);
	}
	else
		mWindow->displayNotificationMessage(_("THIS SHORTCUT IS NOT AVAILABLE"));
}

void HomeView::activate(int index)
{
	if (index < 0)
	{
		// an empty cell: what can be put in it
		openFreeCellMenu();
		return;
	}

	if (index >= (int)mTiles.size())
		return;

	if (mTiles[index].kind == HomeLayout::Kind::Shortcut || mTiles[index].kind == HomeLayout::Kind::Continue)
	{
		FileData* game = mTileViews[index].game;
		if (game != nullptr && !AppsView::isApp(game) && Settings::getInstance()->getBool("GameInfoOnPress"))
			openGameInfo(game);
		else
			launchGame(game);
	}
	else if (mTiles[index].kind == HomeLayout::Kind::AndroidWidget)
	{
		// (with the buttons: the middle of the widget)
		touchWidget(index, mCells[index].w * cellSize() / 2, mCells[index].h * cellSize() / 2);
	}
	else if (mTiles[index].kind == HomeLayout::Kind::NowPlaying && GameSession::isActive())
	{
		// a game: its view; an app: back to the app
		FileData* running = GameSession::runningGame();
		if (running != nullptr && AppsView::isApp(running))
			GameSession::resume();
		else
			ViewController::get()->goToTab(TAB_GAME);
	}
}

// What a game is: its info, with a button to play it
void HomeView::openGameInfo(FileData* game)
{
	ViewController::get()->showGameInfo(game);
}

// The tiles changed (not saved yet): the cells, the views and the scroll follow
void HomeView::applyTiles()
{
	mCells = HomeLayout::place(mTiles);
	relayoutTiles(true);
	refreshClock();
	clampScroll();

	// (a tile that is being dragged goes where the finger takes it: the scroll is not for the tile to decide)
	if (mDragTile < 0)
		ensureVisible();
}

// The game a tile shows (a shortcut's, or what is running), if any
FileData* HomeView::gameOfTile(int index) const
{
	if (index < 0 || index >= (int)mTiles.size())
		return nullptr;

	const HomeLayout::Tile& tile = mTiles[index];
	if (tile.kind == HomeLayout::Kind::Shortcut)
		return findGame(tile.system, tile.path);

	if (tile.kind == HomeLayout::Kind::Continue && index < (int)mTileViews.size())
		return mTileViews[index].game;

	if (tile.kind == HomeLayout::Kind::NowPlaying && GameSession::isActive())
		return GameSession::runningGame();

	return nullptr;
}

void HomeView::updateEditHint()
{
	if (mTileMode != TileMode::Edit)
		mEditHint->setText("");
	else if (mPadGrab)
		mEditHint->setText(_("MOVING THE TILE"));
	else if (mPadHandle >= 0)
		mEditHint->setText(_("RESIZING THE TILE"));
	else
		mEditHint->setText(_("EDITING THE TILES"));
}

// One step in a direction: the cursor, or the tile that is being moved or resized
void HomeView::stepDirection(int dx, int dy)
{
	using HomeLayout::Direction;

	// choosing the color of the background: the directions go through the strip
	if (mColorMode)
	{
		if (dx != 0)
			cycleTileColor(dx);
		return;
	}

	// it sounds when something moved: the cursor, the dock, or the tile that is being moved or resized
	const auto state = [this]
	{
		std::string key = std::to_string(mCursorCol) + "," + std::to_string(mCursorRow) + "," + std::to_string(mTileSelected) + "," + std::to_string(mDock) + "," + std::to_string(mDockFocus);
		if (mTileSelected >= 0 && mTileSelected < (int)mTiles.size())
			key += "," + std::to_string(mTiles[mTileSelected].col) + "," + std::to_string(mTiles[mTileSelected].row) + "," + std::to_string(mTiles[mTileSelected].w) + "," + std::to_string(mTiles[mTileSelected].h);
		return key;
	};
	const std::string before = state();

	if (mPadGrab)
		moveSelectedTile(dx < 0 ? Direction::Left : dx > 0 ? Direction::Right : dy < 0 ? Direction::Up : Direction::Down);
	else if (mPadHandle >= 0)
		pullHandle(mPadHandle, mPadHandle < 2 ? dx : dy);
	else
	{
		move(dx, dy);

		// (the tile that the cursor reaches is the one that is edited)
		if (mTileMode == TileMode::Edit && mTileSelected >= 0)
			touchTile(mTileSelected);
	}

	// the cursor goes with the tile that is moved
	if ((mPadGrab || mPadHandle >= 0) && mTileSelected >= 0 && mTileSelected < (int)mCells.size())
	{
		mCursorCol = mCells[mTileSelected].col;
		mCursorRow = mCells[mTileSelected].row;
	}

	if (state() != before)
		Sound::navigation(Sound::Nav::Scroll);
}

// What the buttons do while the tiles are edited (the directions are in input(): they repeat). Everything here is a way
// to do what a finger does: grab a tile (A), choose a side to pull (L1, R1), the options of the tile (the one of a tap on it)
bool HomeView::tileModeInput(InputConfig* config, Input input)
{
	if (config->isMappedTo(BUTTON_OK, input))
	{
		if (mTileSelected < 0)
			openWidgetPicker(); // (an empty cell: the button +)
		else if (mPadGrab || mPadHandle >= 0)
			releasePad();
		else
			editSelected(true, -1);
	}
	else if (config->isMappedTo(BUTTON_BACK, input))
	{
		if (mPadGrab || mPadHandle >= 0)
			releasePad();
		else
			endEdit();
	}
	else if (config->isMappedTo("select", input))
	{
		if (mTileSelected >= 0)
		{
			releasePad();
			endEdit();
			openTileMenu();
		}
	}
	else if (config->isMappedTo("y", input))
	{
		if (paletteAvailable())
			cycleTileColor(1);
	}
	else if (config->isMappedTo("x", input))
	{
		// (the way of the bin for the buttons: the tile that is selected goes)
		if (mTileSelected >= 0 && !mPadGrab && mPadHandle < 0)
			removeSelectedTile();
	}
	else if ((config->isMappedTo("pageup", input) || config->isMappedTo("pagedown", input)) && mTileSelected >= 0 && !mPadGrab)
		cycleHandle(config->isMappedTo("pagedown", input) ? 1 : -1);

	// nothing else gets through meanwhile
	return true;
}

// Letting go of what the buttons hold: the changes were already shown, now they are kept
void HomeView::releasePad()
{
	if (!mPadGrab && mPadHandle < 0)
		return;

	mPadGrab = false;
	mPadHandle = -1;
	saveTiles();
	updateEditHint();
	ViewController::get()->updateHelpPrompts();
}

// The side that the directions pull: the next one (or the previous one) around the tile, from the left one
void HomeView::cycleHandle(int step)
{
	static const int order[4] = { 0, 2, 1, 3 }; // left, top, right, bottom
	int at = -1;
	for (int i = 0; i < 4; i++)
		if (order[i] == mPadHandle)
			at = i;

	mPadHandle = at < 0 ? (step > 0 ? 1 : 0) : order[(at + step + 4) % 4];
	updateEditHint();
	Sound::navigation(Sound::Nav::Scroll);
}

// The selected tile is the one that is edited, with the buttons: grabbed to be moved, or with a side to pull
void HomeView::editSelected(bool grab, int handle)
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const int tile = mTileSelected;
	if (mTileMode == TileMode::None)
		beginEdit(tile);

	touchTile(tile);
	mPadGrab = grab;
	mPadHandle = handle;
	updateEditHint();
	ViewController::get()->updateHelpPrompts();
}

void HomeView::addTile(const HomeLayout::Tile& wanted)
{
	// there are no two tiles for the same thing
	for (const HomeLayout::Tile& other : mTiles)
		if (HomeLayout::identity(other) == HomeLayout::identity(wanted))
		{
			mWindow->displayNotificationMessage(_("THERE IS ALREADY A TILE FOR THIS ON HOME"));
			return;
		}

	HomeLayout::Tile tile = wanted;
	HomeLayout::fix(mTiles);

	// on the empty cell of the cursor, if the tile fits around it (it may take the cells to the left or above too)
	if (mTileSelected < 0)
	{
		bool done = false;
		for (int up = 0; up < tile.h && !done; up++)
			for (int left = 0; left < tile.w && !done; left++)
			{
				std::vector<HomeLayout::Tile> test = mTiles;
				HomeLayout::Tile candidate = tile;
				candidate.col = mCursorCol - left;
				candidate.row = mCursorRow - up;
				test.push_back(candidate);

				std::vector<HomeLayout::Cell> cells = HomeLayout::place(test);
				if (cells.back().col == candidate.col && cells.back().row == candidate.row)
				{
					tile = candidate;
					done = true;
				}
			}
	}

	mTiles.push_back(tile);
	mTileSelected = (int)mTiles.size() - 1;
	mCells = HomeLayout::place(mTiles);
	HomeLayout::fix(mTiles);
	saveTiles();
	relayoutTiles();
	refreshClock();
	ensureVisible();
}

void HomeView::removeSelectedTile()
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	// it can be moved and resized, but there is always one
	if (mTiles[mTileSelected].kind == HomeLayout::Kind::NowPlaying)
	{
		mWindow->displayNotificationMessage(_("THIS TILE CANNOT BE REMOVED"));
		return;
	}

#ifdef __ANDROID__
	if (mTiles[mTileSelected].kind == HomeLayout::Kind::AndroidWidget)
		AndroidBridge::widgetRelease(mTiles[mTileSelected].widgetId);
#endif

	// what is around it stays where it is: there is a gap now
	HomeLayout::fix(mTiles);
	mTiles.erase(mTiles.begin() + mTileSelected);
	const HomeLayout::Cell freed = mCells[mTileSelected];
	mCells = HomeLayout::place(mTiles);
	mCursorCol = freed.col;
	mCursorRow = freed.row;
	mTileSelected = -1; // the cursor stays on the cell that was left
	saveTiles();
	relayoutTiles();
	refreshClock();
	clampScroll();
}

// A side of the tile moves one cell in the direction of the buttons: the same as pulling its handle with a finger (a
// positive delta is to the right or down). The limits are the ones of the handles: see tryRect
void HomeView::pullHandle(int handle, int delta)
{
	if (delta == 0 || mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	HomeLayout::fix(mTiles);
	const HomeLayout::Tile t = mTiles[mTileSelected];
	switch (handle)
	{
	case 0: tryRect(mTileSelected, t.col + delta, t.row, t.w - delta, t.h); break; // left
	case 1: tryRect(mTileSelected, t.col, t.row, t.w + delta, t.h); break;        // right
	case 2: tryRect(mTileSelected, t.col, t.row + delta, t.w, t.h - delta); break; // top
	case 3: tryRect(mTileSelected, t.col, t.row, t.w, t.h + delta); break;        // bottom
	}
}

// One cell in that direction: the same as dropping the tile there (see moveTileTo)
void HomeView::moveSelectedTile(HomeLayout::Direction direction)
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const int dcol = direction == HomeLayout::Direction::Left ? -1 : direction == HomeLayout::Direction::Right ? 1 : 0;
	const int drow = direction == HomeLayout::Direction::Up ? -1 : direction == HomeLayout::Direction::Down ? 1 : 0;

	HomeLayout::fix(mTiles);
	const HomeLayout::Cell here = HomeLayout::place(mTiles)[mTileSelected];
	moveTileTo(mTileSelected, here.col + dcol, here.row + drow, mTiles);
}

// The one way a tile is moved, with the buttons or with a finger: it goes to (col, row) over the tiles that were as `base`
// (what is in the way makes room: see HomeLayout::relocate). False when it does not fit there; nothing changes then.
bool HomeView::moveTileTo(int index, int col, int row, const std::vector<HomeLayout::Tile>& base)
{
	std::vector<HomeLayout::Tile> test = base;
	if (!HomeLayout::relocate(test, index, col, row))
		return false;

	mTiles = test;
	applyTiles();
	return true;
}

// The picture of the tile: a preview of each one the game has (the usual one, those of its media, those scraped
// from SteamGridDB before) and a last option that scrapes another
void HomeView::openArtworkPicker()
{
	FileData* game = gameOfTile(mTileSelected);
	if (game == nullptr || mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const HomeLayout::Tile tile = mTiles[mTileSelected];
	const bool app = AppsView::isApp(game);

	std::vector<GuiTileArtPicker::Entry> entries;
	HomeLayout::Tile usual = tile;
	usual.art.clear();
	usual.picture.clear();
	bool custom = false;
	entries.push_back({ _("DEFAULT"), tileArtwork(usual, game, app, custom), "" });

	int current = 0;
	const std::string chosen = !tile.art.empty() ? tile.art : (tile.picture.empty() ? "" : TileArtScrape::picturePath(game, tile.picture));
	for (const Art& art : artworkOf(game))
	{
		if (!chosen.empty() && art.path == chosen)
			current = (int)entries.size();

		entries.push_back({ art.label, art.path, art.path });
	}

	GuiTileArtPicker::Entry scrape = { "STEAMGRIDDB", "", "" };
	scrape.scrape = true;
	entries.push_back(scrape);

	Window* window = mWindow;
	const std::string name = game->getName();

	// the tile is looked for again when the choice is made: the dashboard may have changed meanwhile
	auto choose = [this, tile, game](const std::string& art)
	{
		for (int i = 0; i < (int)mTiles.size(); i++)
			if (mTiles[i].kind == tile.kind && mTiles[i].system == tile.system && mTiles[i].path == tile.path)
			{
				// a picture of the media of the frontend is kept as its kind; another one, as the file
				mTiles[i].picture = TileArtScrape::pictureKind(game, art);
				mTiles[i].art = mTiles[i].picture.empty() ? art : "";
				saveTiles();
				applyTiles();
				return;
			}
	};

	window->pushGui(new GuiTileArtPicker(window, _("CHANGE THE PICTURE"), name, entries, current,
		[window, entries, choose, game](GuiTileArtPicker::Result result, int picked)
		{
			if (result == GuiTileArtPicker::Result::Picked && picked >= 0 && picked < (int)entries.size())
				choose(entries[picked].value);
			else if (result == GuiTileArtPicker::Result::Scrape)
				TileArtScrape::start(window, game, choose);
		}));
}

void HomeView::pinShortcut(Window* window, FileData* game)
{
	std::vector<HomeLayout::Tile> tiles = loadSavedTiles(nullptr);
	HomeLayout::ensureNowPlaying(tiles);

	for (const HomeLayout::Tile& tile : tiles)
		if (tile.sameShortcut(game->getSystemName(), game->getPath()))
		{
			window->displayNotificationMessage(_("ALREADY PINNED TO HOME"));
			return;
		}

	HomeLayout::Tile tile;
	tile.kind = HomeLayout::Kind::Shortcut;
	tile.system = game->getSystemName();
	tile.path = game->getPath();
	tiles.push_back(tile);

	HomeLayout::save(HomeLayout::tilesDir(), tiles);
	invalidate(true);

	window->displayNotificationMessage(_("PINNED TO HOME"));
}

static bool sTilesStale = false;
static bool sArtStale = false;

void HomeView::invalidate(bool tilesChanged)
{
	if (tilesChanged)
		sTilesStale = true;
	else
		sArtStale = true;
}

void HomeView::applyStale()
{
	// (not while a tile is being moved or resized: it would lose what is in the air)
	if (mTileMode != TileMode::None || (!sTilesStale && !sArtStale))
		return;

	const bool tiles = sTilesStale;
	sTilesStale = sArtStale = false;

	if (tiles)
		reload();
	else
		relayoutTiles();
}

void HomeView::unpinShortcut(FileData* game)
{
	std::vector<HomeLayout::Tile> tiles = loadSavedTiles(nullptr);
	HomeLayout::ensureNowPlaying(tiles);

	const size_t before = tiles.size();
	tiles.erase(std::remove_if(tiles.begin(), tiles.end(), [game](const HomeLayout::Tile& tile)
	{
		return tile.sameShortcut(game->getSystemName(), game->getPath());
	}), tiles.end());

	if (tiles.size() != before)
	{
		HomeLayout::save(HomeLayout::tilesDir(), tiles);
		invalidate(true);
	}
}

// The menu of the Select button
void HomeView::openMenu()
{
	auto s = new GuiSettings(mWindow, _("HOME"), "", nullptr, true);

	// an entry that closes its menu does it last, and does not touch what the menu owned (the entry itself) after
	// the submenus open over this one: B in them comes back here (what they add closes this one too)
	s->addEntry(_("ADD WIDGET"), true, [this, s] { openWidgetPicker(s); });
	s->addEntry(_("ADD APP SHORTCUT"), true, [this, s] { openShortcutPicker(s); });

	s->addEntry(_("RESET TILES"), false, [this, s]
	{
		HomeView* self = this;
		std::vector<HomeLayout::Tile> fresh = HomeLayout::defaults();
		HomeLayout::ensureNowPlaying(fresh);
		HomeLayout::save(HomeLayout::tilesDir(), fresh);
		s->close();
		self->mTileSelected = 0;
		self->mCursorCol = 0;
		self->mCursorRow = 0;
		self->mScroll = 0;
		self->reloadTiles();
		self->relayoutTiles();
		self->refreshClock();
	});


	s->addEntry(_("WALLPAPERS"), true, [this] { openWallpaperMenu(); });

	// what Home is called at the top of the dashboard
	s->addEntry(_("HOME NAME"), true, [this]
	{
		auto set = [this](const std::string& name)
		{
			Settings::getInstance()->setString("HomeTitle", name);
			Settings::getInstance()->saveFile();
			applyTitle();
		};

		const std::string current = Settings::getInstance()->getString("HomeTitle");
		if (Settings::getInstance()->getBool("UseOSK"))
			mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, _("HOME NAME"), current, set, false));
		else
			mWindow->pushGui(new GuiTextEditPopup(mWindow, _("HOME NAME"), current, set, false));
	});

	// the same quick access as the menu of Select of the systems (the song, the screensaver, the manual, the plane mode)
	GuiMenu::addQuickAccessEntries(s, mWindow, [this] { openMenu(); });

	mWindow->pushGui(s);
}

// The settings of the background: which one, or how they cycle
void HomeView::openWallpaperMenu()
{
	auto s = new GuiSettings(mWindow, _("WALLPAPERS"));

	std::vector<std::pair<std::string, std::string>> backgrounds = {
		{ _("DEFAULT"), "default" },
#ifdef __ANDROID__
		{ _("WALLPAPER OF THE SYSTEM"), "system" },
#endif
		{ _("A FIXED WALLPAPER"), "fixed" },
		{ _("CYCLE AT RANDOM"), "random" },
		{ _("CYCLE IN ORDER"), "alphabetical" } };
	auto background = s->addOptionList(_("BACKGROUND"), backgrounds, "WallpaperMode", true);

	// What applies to which background (the one that is chosen in this menu now, even if it was not kept yet): the rows
	// that do not apply say so when they are used, and do not change
	Window* window = mWindow;
	const auto onlyWith = [window, background](bool cycling)
	{
		return [window, background, cycling]
		{
			const std::string chosen = background->getSelected();
			const bool applies = cycling ? (chosen == "random" || chosen == "alphabetical") : chosen == "default";
			if (!applies)
				window->displayNotificationMessage(cycling ? _("THIS OPTION ONLY APPLIES WHEN THE BACKGROUND CYCLES") : _("THIS OPTION ONLY APPLIES TO THE DEFAULT BACKGROUND"));

			return !applies;
		};
	};
	const std::function<bool()> onlyDefault = onlyWith(false), onlyCycling = onlyWith(true);

	// the color of the default background: it is chosen on Home itself, over the background, with the strip where the dock is
	s->addEntry(_("DEFAULT BACKGROUND COLOR"), false, [this, onlyDefault]
	{
		if (!onlyDefault())
			closeMenusThen([this] { beginColorMode(); });
	});

	// the shapes over it
	std::vector<std::pair<std::string, std::string>> patterns;
	for (const WallpaperPatterns::Pattern& pattern : WallpaperPatterns::all())
		patterns.push_back(std::make_pair(_(pattern.label), std::string(pattern.id)));
	s->addOptionList(_("DEFAULT BACKGROUND PATTERN"), patterns, "WallpaperPattern", true)->setBlocked(onlyDefault);

	s->addEntry(_("CHOOSE THE WALLPAPER"), true, [this] { openWallpaperPicker(); });

	std::vector<std::pair<std::string, std::string>> fades;
	for (int ms : WallpaperView::fadeSteps())
		fades.push_back(std::make_pair(WallpaperView::fadeLabel(ms), std::to_string(ms)));
	s->addOptionList(_("FADE BETWEEN WALLPAPERS"), fades, "WallpaperFade", true)->setBlocked(onlyCycling);

	std::vector<std::pair<std::string, std::string>> times;
	for (int seconds : WallpaperView::intervalSteps())
		times.push_back(std::make_pair(WallpaperView::intervalLabel(seconds), std::to_string(seconds)));
	s->addOptionList(_("TIME EACH WALLPAPER STAYS"), times, "WallpaperInterval", true)->setBlocked(onlyCycling);

	s->addSwitch(_("KEN BURNS EFFECT (WHEN CYCLING)"), "WallpaperKenBurns", true)->setBlocked(onlyCycling);

	WallpaperView* wallpaper = mWallpaper.get();
	s->onFinalize([wallpaper] { wallpaper->reload(); });

	mWindow->pushGui(s);
}

// The wallpapers of the folders; any other image can be chosen too. What is kept is the absolute path.
void HomeView::openWallpaperPicker()
{
	auto s = new GuiSettings(mWindow, _("CHOOSE THE WALLPAPER"));
	Window* window = mWindow;
	WallpaperView* wallpaper = mWallpaper.get();

	auto choose = [wallpaper](const std::string& path)
	{
		Settings::getInstance()->setString("WallpaperFixed", path);
		if (WallpaperView::mode() == WallpaperView::Mode::Default || WallpaperView::mode() == WallpaperView::Mode::System)
			Settings::getInstance()->setString("WallpaperMode", "fixed");
		Settings::getInstance()->saveFile();
		wallpaper->reload();
	};

	for (const std::string& file : WallpaperView::files())
	{
		std::string path = file;
		s->addEntry(Utils::FileSystem::getStem(file), false, [s, choose, path]
		{
			auto done = choose;
			std::string chosen = path;
			s->close();
			done(chosen);
		}, "", false, Settings::getInstance()->getString("WallpaperFixed") == file);
	}

	s->addEntry(_("ANOTHER IMAGE..."), true, [window, choose]
	{
		std::string current = Settings::getInstance()->getString("WallpaperFixed");
		std::string start = Utils::FileSystem::exists(current) ? Utils::FileSystem::getParent(current) : Paths::getHomePath();
		window->pushGui(new GuiFileBrowser(window, start, current, GuiFileBrowser::IMAGES, [choose](const std::string& path)
		{
			if (!path.empty())
				choose(path);
		}, _("CHOOSE THE WALLPAPER")));
	});

	mWindow->pushGui(s);
}

void HomeView::openWidgetPicker(GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("ADD WIDGET"));

	auto add = [this, s, parent](const std::string& label, HomeLayout::Kind kind, int w, int h)
	{
		s->addEntry(label, false, [this, s, parent, kind, w, h]
		{
			// (closing the picker destroys this very lambda: what it needs afterwards is copied first)
			HomeView* self = this;
			GuiSettings* under = parent;
			HomeLayout::Tile tile;
			tile.kind = kind;
			tile.w = w;
			tile.h = h;
			s->close();
			if (under != nullptr)
				under->close(); // (the menu under the picker: it is still there)
			self->addTile(tile);
		});
	};

	add(_("DIGITAL CLOCK"), HomeLayout::Kind::DigitalClock, 3, 1);
	add(_("ANALOG CLOCK"), HomeLayout::Kind::AnalogClock, 2, 2);
	add(_("DATE"), HomeLayout::Kind::Date, 1, 1);
	add(_("CONTINUE PLAYING"), HomeLayout::Kind::Continue, 2, 2);

#ifdef __ANDROID__
	s->addEntry(_("WIDGETS OF ANDROID"), true, [this, s, parent] { openAndroidWidgetPicker(s, parent); });
#endif

	mWindow->pushGui(s);
}

void HomeView::openShortcutPicker(GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("ADD APP SHORTCUT"));

	const std::vector<FileData*> apps = AppsView::apps();
	for (FileData* game : apps)
	{
		s->addEntry(game->getName(), false, [this, s, parent, game]
		{
			// (closing the picker destroys this very lambda: what it needs afterwards is copied first)
			HomeView* self = this;
			GuiSettings* under = parent;
			HomeLayout::Tile tile;
			tile.kind = HomeLayout::Kind::Shortcut;
			tile.system = game->getSystemName();
			tile.path = game->getPath();
			s->close();
			if (under != nullptr)
				under->close();
			self->addTile(tile);
		});
	}

	if (apps.empty())
		s->addEntry(_("NO APPS"), false, [s] { s->close(); });

	mWindow->pushGui(s);
}

// ---------------------------------------------------------------------------------------------
// widgets of Android: the widget is made and kept by Android (see WidgetHost.kt); here only its picture is drawn

#ifdef __ANDROID__

// The widgets of the installed apps. The size of the tile is the one Android gives a widget by the minimum it asks for: a
// cell is 70 dp less 30 dp of margin, the way launchers do it
void HomeView::openAndroidWidgetPicker(GuiSettings* picker, GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("WIDGETS OF ANDROID"));

	const std::vector<AndroidBridge::WidgetProvider> providers = AndroidBridge::widgetProviders();
	for (const AndroidBridge::WidgetProvider& provider : providers)
	{
		auto cellsFor = [](int dp) { return std::max(1, std::min(HomeLayout::MAX_SIZE, (dp + 30 + 69) / 70)); };
		const int w = cellsFor(provider.minWidth);
		const int h = std::min(cellsFor(provider.minHeight), std::min(HomeLayout::MAX_SIZE, HomeLayout::ROWS));
		const std::string component = provider.component;

		s->addEntry(provider.label + "  " + std::to_string(w) + "x" + std::to_string(h), false, [this, s, picker, parent, component, w, h]
		{
			// (closing the picker destroys this very lambda: what it needs afterwards is copied first)
			HomeView* self = this;
			GuiSettings* first = picker;
			GuiSettings* under = parent;
			s->close();
			if (first != nullptr)
				first->close();
			if (under != nullptr)
				under->close();
			self->beginAndroidWidget(component, w, h);
		});
	}

	if (providers.empty())
		s->addEntry(_("NO WIDGETS"), false, [s] { s->close(); });

	mWindow->pushGui(s);
}

// Asks the system to add it (it may ask the user, and set it up): updateWidgets takes the answer
void HomeView::beginAndroidWidget(const std::string& provider, int w, int h)
{
	if (mWidgetAdding)
		return;

	mWidgetPending = HomeLayout::Tile();
	mWidgetPending.kind = HomeLayout::Kind::AndroidWidget;
	mWidgetPending.provider = provider;
	mWidgetPending.w = w;
	mWidgetPending.h = h;

	AndroidBridge::widgetAddReset();
	if (AndroidBridge::widgetAddStart(provider))
		mWidgetAdding = true;
	else
		mWindow->displayNotificationMessage(_("THE WIDGET CANNOT BE ADDED"));
}

void HomeView::updateWidgets(int deltaTime)
{
	if (mWidgetAdding)
	{
		const int state = AndroidBridge::widgetAddState();
		if (state >= 2)
		{
			const int id = AndroidBridge::widgetAddResult();
			AndroidBridge::widgetAddReset();
			mWidgetAdding = false;

			if (state == 2 && id >= 0)
			{
				mWidgetPending.widgetId = id;
				addTile(mWidgetPending);
			}
			else
				mWindow->displayNotificationMessage(_("THE WIDGET WAS NOT ADDED"));
		}
	}

	// the pictures are looked at twenty times a second (it is only a number): Android tells that one changed with it, and
	// the ones that move (animations, a list that is scrolled) are made by it ten times a second
	mWidgetPollMs += deltaTime;
	if (mWidgetPollMs < 50)
		return;
	mWidgetPollMs = 0;

	const float cell = cellSize();
	const float inset = cell * 0.03f;
	for (int i = 0; i < (int)mTiles.size() && i < (int)mTileViews.size() && i < (int)mCells.size(); i++)
	{
		if (mTiles[i].kind != HomeLayout::Kind::AndroidWidget)
			continue;

		TileView& view = mTileViews[i];
		const int w = std::max(1, (int)std::lround(mCells[i].w * cell - 2 * inset));
		const int h = std::max(1, (int)std::lround(mCells[i].h * cell - 2 * inset));

		if (view.widgetW != w || view.widgetH != h)
		{
			if (!AndroidBridge::widgetShow(mTiles[i].widgetId, w, h))
				continue; // (it is not there any more: the tile stays empty until the user removes it)

			view.widgetW = w;
			view.widgetH = h;
			view.widgetVersion = 0;
		}

		const int version = AndroidBridge::widgetVersion(mTiles[i].widgetId);
		if (version == 0 || version == view.widgetVersion)
			continue;

		std::vector<unsigned char> rgba;
		if (!AndroidBridge::widgetPixels(mTiles[i].widgetId, w, h, rgba))
			continue;

		// (Android gives the colors multiplied by the alpha, and the renderer wants them apart)
		for (size_t p = 0; p + 3 < rgba.size(); p += 4)
		{
			const unsigned int alpha = rgba[p + 3];
			if (alpha > 0 && alpha < 255)
				for (int c = 0; c < 3; c++)
					rgba[p + c] = (unsigned char)std::min(255u, (rgba[p + c] * 255u + alpha / 2) / alpha);
		}

		// (and the rows of a bitmap of Android go from the top, the ones of the texture from the bottom)
		for (int row = 0; row < h / 2; row++)
			std::swap_ranges(rgba.begin() + (size_t)row * w * 4, rgba.begin() + (size_t)(row + 1) * w * 4, rgba.begin() + (size_t)(h - 1 - row) * w * 4);

		auto texture = TextureResource::get("", false, true);
		texture->initFromPixels(rgba.data(), w, h);

		if (!view.icon)
			view.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		view.icon->setOrigin(0.0f, 0.0f);
		view.icon->setPosition(inset, inset);
		view.icon->setResize((float)w, (float)h);
		view.icon->setImage(texture);
		view.widgetVersion = version;
	}
}

// A tap is a touch down and up on the widget: it is Android that decides what it was for (a button, a list)
void HomeView::touchWidget(int index, float localX, float localY)
{
	if (index < 0 || index >= (int)mTiles.size() || mTiles[index].kind != HomeLayout::Kind::AndroidWidget)
		return;

	const float inset = cellSize() * 0.03f;
	const float x = std::max(0.0f, localX - inset);
	const float y = std::max(0.0f, localY - inset);
	AndroidBridge::widgetTouch(mTiles[index].widgetId, 0, x, y);
	AndroidBridge::widgetTouch(mTiles[index].widgetId, 1, x, y);
}

void HomeView::sendWidgetTouch(int index, int action, int px, int py)
{
	if (index < 0 || index >= (int)mTiles.size() || index >= (int)mCells.size() || mTiles[index].kind != HomeLayout::Kind::AndroidWidget)
		return;

	// (inside the widget: from the corner of its picture, not the one of the tile)
	const Renderer::Rect view = viewport();
	const float cell = cellSize();
	const float inset = cell * 0.03f;
	const float x = std::max(0.0f, px - view.x + mScroll - mCells[index].col * cell - inset);
	const float y = std::max(0.0f, py - view.y - mCells[index].row * cell - inset);
	AndroidBridge::widgetTouch(mTiles[index].widgetId, action, x, y);
}

#else

void HomeView::openAndroidWidgetPicker(GuiSettings*, GuiSettings*) {}
void HomeView::beginAndroidWidget(const std::string&, int, int) {}
void HomeView::updateWidgets(int) {}
void HomeView::touchWidget(int, float, float) {}
void HomeView::sendWidgetTouch(int, int, int, int) {}

#endif

// What can be put in the empty cell under the cursor
void HomeView::openFreeCellMenu()
{
	auto menu = new GuiSideMenu(mWindow, _("EMPTY CELL"));
	menu->addEntry(_("ADD WIDGET"), [this] { openWidgetPicker(); });
	menu->addEntry(_("ADD APP SHORTCUT"), [this] { openShortcutPicker(); });
	menu->open();
}

// What can be done to the selected tile: the menu that comes in from the right when A is held over it
void HomeView::openTileMenu()
{
	if (mTileSelected < 0)
	{
		openFreeCellMenu();
		return;
	}

	if (mTileSelected >= (int)mTiles.size())
		return;

	FileData* game = gameOfTile(mTileSelected);
	const HomeLayout::Kind kind = mTiles[mTileSelected].kind;

	auto menu = new GuiSideMenu(mWindow, game != nullptr ? Utils::String::toUpper(game->getName()) : _("TILE"));

	if (game != nullptr && (kind == HomeLayout::Kind::Shortcut || kind == HomeLayout::Kind::Continue) && !AppsView::isApp(game) && ViewController::get()->tabsEnabled())
		menu->addEntry(_("INFO"), [this, game] { openGameInfo(game); });

	menu->addEntry(_("MOVE"), [this] { editSelected(true, -1); });
	menu->addEntry(_("RESIZE"), [this] { editSelected(false, 1); });

	if (game != nullptr && kind != HomeLayout::Kind::Continue)
		menu->addEntry(_("CHANGE THE PICTURE"), [this] { openArtworkPicker(); });

	if (kind != HomeLayout::Kind::NowPlaying)
		menu->addEntry(_("REMOVE"), [this] { removeSelectedTile(); });

	menu->open();
}

// ---------------------------------------------------------------------------------------------
// input

bool HomeView::input(InputConfig* config, Input input)
{
	// choosing the color of the background: A keeps it, B puts the previous one back, the rest goes through the strip
	if (mColorMode)
	{
		const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
		const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;

		if (input.value == 0)
		{
			if (dx != 0 || dy != 0)
				mHeld.release();
			return false;
		}

		if (dx != 0 || dy != 0)
		{
			mHeld.press(dx, dy);
			stepDirection(dx, dy);
			return true;
		}

		mHeld.release();
		if (config->isMappedTo(BUTTON_OK, input))
			endColorMode(true);
		else if (config->isMappedTo(BUTTON_BACK, input))
			endColorMode(false);
		else if (config->isMappedTo("y", input))
			cycleTileColor(1);
		else if (config->isMappedTo("x", input))
			cycleTileColor(-1);

		return true;
	}

	// A is short (launch, or the info) or long (the menu of the tile, from update())
	if (mTileMode == TileMode::None && mOKButton.isShortPressed(config, input))
	{
		if (mDockFocus)
			activateDock(mDock);
		else
			activate(mTileSelected);
		return true;
	}

	// the directions repeat while they are held, as in the game lists
	const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
	const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;

	if (input.value == 0)
	{
		// (the release of a hat or an axis matches every direction of it, not only the one that was pressed: any
		// release of a direction ends the repeat, or a light tap could leave it running)
		if (dx != 0 || dy != 0)
			mHeld.release();

		return false;
	}

	if (dx != 0 || dy != 0)
	{
		mHeld.press(dx, dy);
		stepDirection(dx, dy);
		return true;
	}

	// anything else that is pressed ends the repeat
	mHeld.release();

	if (mTileMode == TileMode::Edit)
		return tileModeInput(config, input);

	if (config->isMappedTo(BUTTON_OK, input))
		return true;

	// B leaves the dock for the content
	if (mDockFocus && config->isMappedTo(BUTTON_BACK, input))
	{
		mDockFocus = false;
		return true;
	}

	if (config->isMappedTo("select", input))
	{
		openMenu();
		return true;
	}

	return false;
}

std::vector<HelpPrompt> HomeView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;

	if (mColorMode)
	{
		prompts.push_back(HelpPrompt("left/right", _("COLOR")));
		prompts.push_back(HelpPrompt(BUTTON_OK, _("ACCEPT")));
		prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
		return prompts;
	}

	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));

	if (mTileMode == TileMode::Edit)
	{
		prompts.clear();
		if (mPadGrab || mPadHandle >= 0)
		{
			prompts.push_back(HelpPrompt("up/down/left/right", mPadGrab ? _("MOVE") : _("RESIZE")));
			prompts.push_back(HelpPrompt(BUTTON_OK, _("DONE")));
		}
		else
		{
			prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
			prompts.push_back(HelpPrompt(BUTTON_OK, mTileSelected < 0 ? _("ADD") : _("MOVE")));
			if (mTileSelected >= 0)
			{
				prompts.push_back(HelpPrompt("l", _("SIDE")));
				prompts.push_back(HelpPrompt("r", _("SIDE")));
				prompts.push_back(HelpPrompt("select", _("OPTIONS")));
				prompts.push_back(HelpPrompt("x", _("REMOVE")));
			}
			if (paletteAvailable())
				prompts.push_back(HelpPrompt("y", _("COLOR")));
			prompts.push_back(HelpPrompt(BUTTON_BACK, _("DONE")));
		}
		return prompts;
	}

	{
		const bool freeCell = !mDockFocus && mTileSelected < 0;
		prompts.push_back(HelpPrompt(BUTTON_OK, mDockFocus ? _("SELECT") : freeCell ? _("ADD") : (Settings::getInstance()->getBool("GameInfoOnPress") ? _("INFO") : _("LAUNCH"))));
		if (!mDockFocus && !freeCell)
			prompts.push_back(HelpPrompt(BUTTON_OK, _("TILE OPTIONS (HOLD)")));
	}

	prompts.push_back(HelpPrompt("select", _("OPTIONS")));
	return prompts;
}

// The scroll and the tiles go after where they have to be: an exponential approach, the same at any frame rate
// The dock goes down while the tiles are edited, the color is chosen or a menu is over Home, and comes back up after; the colors of a
// widget (or of the background) take its place. It goes by the clock and not by the frames of update(): that one does not run
// while a menu is above, and the dock has to move then too (render() calls it)
bool HomeView::dockHidden() const
{
	return mTileMode == TileMode::Edit || mColorMode || mWindow->peekGui() != ViewController::get();
}

void HomeView::stepSlides()
{
	const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const float step = mSlideTick < 0 ? 0.0f : (float)std::min(100LL, std::max(0LL, now - mSlideTick)) / 140.0f;
	mSlideTick = now;

	const auto move = [step](float& slide, bool on) { slide = std::min(1.0f, std::max(0.0f, slide + (on ? step : -step))); };
	move(mDockSlide, dockHidden());
	move(mPaletteSlide, paletteAvailable());
}

// Closes what is over Home, one at a time and by the frame (not from inside the call of one of the menus, which is still
// running), and then does what is asked
void HomeView::closeMenusThen(const std::function<void()>& then)
{
	mWindow->postToUiThread([this, then]
	{
		GuiComponent* top = mWindow->peekGui();
		if (top == nullptr || top == ViewController::get())
		{
			then();
			return;
		}

		if (GuiSettings* settings = dynamic_cast<GuiSettings*>(top))
			settings->close();
		else
			delete top;

		closeMenusThen(then);
	}, this);
}

void HomeView::animate(int deltaTime)
{
	const float follow = 1.0f - std::exp(-(float)deltaTime / 70.0f);

	if (std::fabs(mScroll - mShownScroll) < 0.5f)
		mShownScroll = mScroll;
	else
		mShownScroll += (mScroll - mShownScroll) * follow;

	// (the tiles are new, or they are not the same ones: they are where they go)
	if (mTileAnim.size() != mCells.size())
	{
		mTileAnim.clear();
		for (const HomeLayout::Cell& place : mCells)
			mTileAnim.push_back({ (float)place.col, (float)place.row, (float)place.w, (float)place.h });

		return;
	}

	const float tileFollow = 1.0f - std::exp(-(float)deltaTime / 55.0f);
	auto approach = [&](float& value, float target)
	{
		value = std::fabs(target - value) < 0.002f ? target : value + (target - value) * tileFollow;
	};

	for (int i = 0; i < (int)mCells.size(); i++)
	{
		approach(mTileAnim[i].col, (float)mCells[i].col);
		approach(mTileAnim[i].row, (float)mCells[i].row);
		approach(mTileAnim[i].w, (float)mCells[i].w);
		approach(mTileAnim[i].h, (float)mCells[i].h);
	}
}

void HomeView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	animate(deltaTime);
	mSelectFlash = std::max(0.0f, mSelectFlash - (float)deltaTime / 350.0f);

	updateWidgets(deltaTime);

	// how lit each icon of the dock is: much when it is pressed, some under the mouse, and it fades when it is let go
	for (int i = 0; i < DOCK_COUNT; i++)
	{
		const float target = i == mDockPressed ? 0.8f : i == mDockHover ? 0.4f : 0.0f;
		mDockLight[i] += (target - mDockLight[i]) * std::min(1.0f, deltaTime / (target > mDockLight[i] ? 60.0f : 220.0f));
	}

	// a direction that is held: it goes on after a moment (and stops if something else took the input)
	mHeld.update(deltaTime, mWindow->peekGui() == ViewController::get(), [this](int dx, int dy) { stepDirection(dx, dy); });

	// what changed while Home was in front but a menu or a scrape was above it
	if ((sTilesStale || sArtStale) && mWindow->peekGui() == ViewController::get() && ViewController::get()->getTab() == TAB_HOME)
		applyStale();

	// holding A over a tile opens its menu
	if (mOKButton.isLongPressed(deltaTime) && mTileMode == TileMode::None && !mDockFocus)
	{
		openTileMenu();
		return;
	}

	// a finger that stays on something: on a tile it lifts it (a move then drags it, and if it is let go without moving the
	// tile is the one being edited); on an empty place, it begins the editing of the tiles
	if (mPointer.pressed && !mPointer.dragging && !mBarDrag && mDragTile < 0 && mHandle < 0 && mDockPressed < 0)
	{
		mPressMs += deltaTime;
		const int tile = tileAt(mPointer.pressX, mPointer.pressY);

		if (tile >= 0)
		{
			if (mLiftTile < 0 && mPressMs >= LIFT_MS)
			{
				// (held: it is the tile that is edited, not a press for the widget)
				if (mWidgetTouch >= 0)
					sendWidgetTouch(mWidgetTouch, 3, mPointer.pressX, mPointer.pressY);
				mWidgetTouch = -1;
				mWidgetGrab = false;
				mLiftTile = tile;
				mLastTouched = tile;
				mSelectFlash = 1.0f;
				Sound::navigation(Sound::Nav::Scroll);
			}

		}
		else if (mPressMs >= EMPTY_HOLD_MS && mTileMode == TileMode::None && inPanelAt(mPointer.pressX, mPointer.pressY))
		{
			mPointer.cancel();
			mWindow->releaseMouseCapture();
			beginEdit(-1);
			return;
		}
	}

	// a tile that is dragged near the edge takes the dashboard with it
	if (mDragTile >= 0)
	{
		const float cell = cellSize();
		const Renderer::Rect view = viewport();
		const float zone = cell * 0.5f, step = cell * 6.0f * deltaTime / 1000.0f;
		const float before = mScroll;

		if (mDragX < view.x + zone)
			mScroll -= step;
		else if (mDragX > view.x + view.w - zone)
			mScroll += step;

		clampScroll();
		if (mScroll != before)
			updateTileDrag();
	}

	mWallpaper->update(deltaTime);
	mMarqueeMs += deltaTime;

	mClockElapsed += deltaTime;
	if (mClockElapsed >= 1000)
	{
		mClockElapsed = 0;
		refreshClock();
		refreshRunning();
	}

}

// ---------------------------------------------------------------------------------------------
// drawing

void HomeView::renderAnalogClock(const Transform4x4f& trans, float cx, float cy, float radius, unsigned int color)
{
	const struct tm& local = mLocal;

	auto rotated = [&](float angle)
	{
		Transform4x4f t = trans;
		t.translate(Vector3f(cx, cy, 0));
		t.rotateZ(angle);
		Renderer::setMatrix(t);
	};

	// the hours
	for (int i = 0; i < 12; i++)
	{
		bool quarter = i % 3 == 0;
		float length = radius * (quarter ? 0.14f : 0.07f);
		float thick = std::max(1.5f, radius * (quarter ? 0.045f : 0.03f));
		rotated(i * PI / 6);
		Renderer::drawRect(-thick / 2, -radius, thick, length, color);
	}

	float minute = local.tm_min + local.tm_sec / 60.0f;
	float hour = (local.tm_hour % 12) + minute / 60.0f;

	auto hand = [&](float angle, float length, float thick, unsigned int handColor)
	{
		rotated(angle);
		Renderer::drawRect(-thick / 2, -length, thick, length + thick * 2, handColor);
	};

	hand(hour * PI / 6, radius * 0.5f, std::max(2.0f, radius * 0.07f), color);
	hand(minute * PI / 30, radius * 0.75f, std::max(1.5f, radius * 0.05f), color);
	hand(local.tm_sec * PI / 30, radius * 0.85f, std::max(1.0f, radius * 0.02f), (color & 0xFFFFFF00) | 0x90);

	Renderer::setMatrix(trans);
	Renderer::drawRect(cx - radius * 0.04f, cy - radius * 0.04f, radius * 0.08f, radius * 0.08f, color);
}

// What the tile of the running game or app shows: the picture covers it, cropped (with a light fade to
// dark above and below when it has words); up on the left what it is, down on the left the name (it moves
// when it does not fit)
void HomeView::renderRunning(const Transform4x4f& tileTrans, TileView& view, float x, float y, float w, float h, unsigned int textColor, bool labels, float radius)
{
	float cell = cellSize();
	float inset = cell * 0.03f;
	float edge = cell * 0.06f;
	bool picture = view.cover && !view.initial && view.icon->hasImage();

	// over a picture, white (the edges are darkened); else the color of the tile's text
	const unsigned int ink = picture ? 0xFFFFFFFF : textColor;

	if (picture)
	{
		float x0 = inset, y0 = inset, iw = w - 2 * inset, ih = h - 2 * inset;

		// the picture and the shading of its edges stay inside the rounded tile
		Renderer::setMatrix(tileTrans);
		std::vector<Renderer::Vertex> shape = Renderer::createRoundRect(x0, y0, iw, ih, radius);
		Renderer::setStencil(shape.data(), shape.size());

		view.icon->render(tileTrans);

		float fade = std::min(w, h) * 0.12f;
		const unsigned int dark = 0x00000060, none = 0x00000000;

		// only the tile that has words over its picture is shaded (above and below, where they are): the
		// cursor already marks the edges of the others
		if (labels)
		{
			Renderer::setMatrix(tileTrans);
			Renderer::drawRect(x0, y0, iw, fade, dark, none, true);
			Renderer::drawRect(x0, y0 + ih - fade, iw, fade, none, dark, true);
		}

		Renderer::disableStencil();
	}
	else if (view.initial)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(view.initial->getPosition().x(), view.initial->getPosition().y(), view.initial->getSize().x(), view.initial->getSize().y(), faint(0x18), radius);
		view.initial->setColor(ink);
		view.initial->render(tileTrans);
	}
	else if (!labels && view.icon->hasImage())
	{
		// the icon of a shortcut fills the tile: a whole square (as the ones of SteamGridDB) follows its corners
		float x0 = inset, y0 = inset, iw = w - 2 * inset, ih = h - 2 * inset;
		Renderer::setMatrix(tileTrans);
		std::vector<Renderer::Vertex> shape = Renderer::createRoundRect(x0, y0, iw, ih, radius);
		Renderer::setStencil(shape.data(), shape.size());
		view.icon->render(tileTrans);
		Renderer::disableStencil();
	}
	else
		view.icon->render(tileTrans);

	// the light and shade of the tile go over what it shows (a picture, an icon), never under it, and under the words
	drawVolume(mWindow, tileTrans, inset, inset, w - 2 * inset, h - 2 * inset, radius);

	if (!labels)
		return;

	// what it is: only as wide as the tile
	view.small->setColor(ink);
	Renderer::pushClipRect(Renderer::Rect((int)(tileTrans.translation().x() + inset + edge), (int)tileTrans.translation().y(), (int)std::max(1.0f, w - 2 * (inset + edge)), (int)h));
	view.small->render(tileTrans);
	Renderer::popClipRect();

	// the name: still if it fits; if not, it waits, moves until its end is seen, waits and starts again
	float availW = w - 2 * (inset + edge);
	float textW = view.label->getSize().x() - 4;
	float titleH = view.label->getSize().y();
	float titleY = h - inset - edge * 0.6f - titleH;
	float offset = 0;

	if (textW > availW)
	{
		const float pause = 1500.0f;
		float distance = textW - availW + edge;
		float speed = std::max(30.0f, cell * 0.5f) / 1000.0f; // px per ms
		float travel = distance / speed;
		float t = std::fmod(mMarqueeMs, pause + travel + pause);
		offset = t <= pause ? 0 : std::min(distance, (t - pause) * speed);
	}

	view.label->setPosition(inset + edge - offset, titleY);
	view.label->setColor(ink);

	Renderer::pushClipRect(Renderer::Rect((int)(tileTrans.translation().x() + inset + edge), (int)(tileTrans.translation().y() + titleY), (int)availW, (int)titleH));
	view.label->render(tileTrans);
	Renderer::popClipRect();
}

// The solid color of each widget, taken from the color sets of imago (deep blue, GameCube purple, pink, aqua green)
static unsigned int widgetColor(HomeLayout::Kind kind);

// The background of a tile that is not a shortcut: the one it was given from the palette, or its own
static bool tileIsClear(const HomeLayout::Tile& tile)
{
	return tile.kind != HomeLayout::Kind::Shortcut && tile.color == "transparent";
}

static unsigned int tileColor(const HomeLayout::Tile& tile)
{
	if (tileIsClear(tile))
		return 0;

	if (tile.kind != HomeLayout::Kind::Shortcut && !tile.color.empty())
		if (const ImagoColor* chosen = imagoColor(tile.color))
			return chosen->dark;

	return widgetColor(tile.kind);
}

static unsigned int widgetColor(HomeLayout::Kind kind)
{
	switch (kind)
	{
	case HomeLayout::Kind::NowPlaying: return 0x0C3C9AFF;
	case HomeLayout::Kind::DigitalClock:
	case HomeLayout::Kind::AnalogClock: return 0x4B36A8FF;
	case HomeLayout::Kind::Date: return 0xB0346FFF;
	case HomeLayout::Kind::Continue: return 0x0A8F82FF;
	case HomeLayout::Kind::AndroidWidget: return 0x2A2F3AFF;
	default: return 0;
	}
}

void HomeView::renderTile(const Transform4x4f& trans, int index, float x, float y, float w, float h, float scaleX, float scaleY)
{
	auto theme = ThemeData::getMenuTheme();
	const HomeLayout::Tile& tile = mTiles[index];
	TileView& view = mTileViews[index];
	bool selected = index == mTileSelected;
	float inset = cellSize() * 0.03f;
	float radius = uiRadius(); // the corners: a little rounded

	Transform4x4f tileTrans = trans;
	tileTrans.translate(Vector3f(x, y, 0));
	if (scaleX != 1.0f || scaleY != 1.0f)
		tileTrans.scale(Vector3f(scaleX, scaleY, 1.0f));
	Renderer::setMatrix(tileTrans);

	bool marked = selected && !mDockFocus;
	// the widgets are solid colors, from the sets of the imago theme; the shortcuts are a faint panel
	const unsigned int widget = tileColor(tile);
	// (a clear widget has no fill: only its volume is seen, over the wallpaper)
	if (!tileIsClear(tile))
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, widget != 0 ? widget : faint(lightScheme() ? 0x1C : 0x14), radius);

	// (the tiles that show a picture have it over what they show: see renderRunning)
	const bool showsRunning = (tile.kind == HomeLayout::Kind::NowPlaying && GameSession::isActive() && view.small) ||
		((tile.kind == HomeLayout::Kind::Shortcut || tile.kind == HomeLayout::Kind::Continue) && view.small && view.label && view.icon);
	if (!showsRunning)
		drawVolume(mWindow, tileTrans, inset, inset, w - 2 * inset, h - 2 * inset, radius);

	// (the text and the glyphs of a widget are white or black, never in between: whichever reads better over its color;
	// over a clear one, whichever reads better over the scheme of the wallpaper)
	unsigned int textColor = theme->Text.color;
	if (widget != 0)
	{
		const float luma = 0.299f * ((widget >> 24) & 0xFF) + 0.587f * ((widget >> 16) & 0xFF) + 0.114f * ((widget >> 8) & 0xFF);
		textColor = luma > 150.0f ? 0x000000FF : 0xFFFFFFFF;
	}
	else if (tileIsClear(tile))
		textColor = lightScheme() ? 0x000000FF : 0xFFFFFFFF;

	switch (tile.kind)
	{
	case HomeLayout::Kind::NowPlaying:
		// (the views are built for what was running at the time: a game that starts or ends between the
		// building and this has the tile drawn as it was built, until it is built again)
		if (GameSession::isActive() && view.small)
		{
			renderRunning(tileTrans, view, x, y, w, h, textColor, true, radius);
			break;
		}
		// nothing running: as a shortcut
		view.icon->render(tileTrans);
		view.label->setColor(textColor);
		view.label->render(tileTrans);
		break;

	case HomeLayout::Kind::Shortcut:
	case HomeLayout::Kind::Continue:
		// as the tile of what is running, but without words: they are at the foot of the screen
		if (view.small && view.label && view.icon)
			renderRunning(tileTrans, view, x, y, w, h, textColor, false, radius);
		else if (view.icon && view.label)
		{
			// (nothing played yet)
			view.icon->render(tileTrans);
			view.label->setColor(textColor);
			view.label->render(tileTrans);
		}
		break;

	case HomeLayout::Kind::AnalogClock:
		renderAnalogClock(tileTrans, w / 2, h / 2, std::min(w, h) * 0.38f, textColor);
		break;

	case HomeLayout::Kind::AndroidWidget:
		// (the picture of the widget, made by Android: see updateWidgets)
		if (view.icon)
			view.icon->render(tileTrans);
		break;

	default:
		if (view.big && view.small)
		{
			view.big->setColor(textColor);
			view.small->setColor(textColor);
			view.big->render(tileTrans);
			view.small->render(tileTrans);
		}
		break;
	}

	// while a tile is being moved or resized, the others step back
	const bool editing = mTileMode != TileMode::None;
	if (editing && !selected)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, 0x00000068, radius);
	}

	// the cursor: an outline, in the color of the text, over the tile; while editing every tile is outlined, faintly
	if (marked || editing)
	{
		bool strong = marked || (editing && selected);
		Renderer::setMatrix(tileTrans);
		drawOutline(inset, inset, w - 2 * inset, h - 2 * inset, strong ? theme->Text.color : faint(0x60), uiLine(), radius);
	}

	// a tile that was just chosen (touched) lights up and fades
	if (selected && editing && mSelectFlash > 0.0f)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, withAlpha(0xFFFFFFFF, (unsigned int)(mSelectFlash * 0x60)), radius);
	}
}

void HomeView::renderDashboard(const Transform4x4f& trans)
{
	Renderer::Rect view = viewport();
	float cell = cellSize();
	const float scroll = mShownScroll;

	// the tiles are shown over the whole width of the screen: they begin at the margin and glide under the edges. The
	// outline of the cursor is drawn outside of the tile, so the top and the bottom have room for it
	const int room = (int)std::ceil(std::max(10.0f, cell * 0.08f));
	Renderer::pushClipRect(Renderer::Rect((int)trans.translation().x(), view.y + (int)trans.translation().y() - room, (int)mSize.x(), view.h + 2 * room));

	// the tile that is lifted or dragged is drawn last, over the others
	const int floating = mDragTile >= 0 ? mDragTile : mLiftTile;

	for (int i = 0; i < (int)mTiles.size() && i < (int)mCells.size() && i < (int)mTileViews.size(); i++)
	{
		const HomeLayout::Cell& place = mCells[i];

		// where it is now, on its way to its place, and how much of its size it has (it is drawn whole, scaled)
		const TileAnim shown = i < (int)mTileAnim.size() ? mTileAnim[i] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
		float x = view.x + shown.col * cell - scroll;
		float y = view.y + shown.row * cell;
		float w = place.w * cell, h = place.h * cell;
		float scaleX = place.w > 0 ? shown.w / place.w : 1.0f, scaleY = place.h > 0 ? shown.h / place.h : 1.0f;

		if (x + w * std::max(1.0f, scaleX) < 0.0f || x > mSize.x())
			continue;

		if (i == floating)
		{
			// the place it would take if it were dropped
			if (mDragTile >= 0)
			{
				Transform4x4f slotTrans = trans;
				slotTrans.translate(Vector3f(x, y, 0));
				Renderer::setMatrix(slotTrans);
				const float inset = cell * 0.03f;
				drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, faint(lightScheme() ? 0x18 : 0x20), uiRadius());
			}
			continue;
		}

		renderTile(trans, i, x, y, w, h, scaleX, scaleY);
	}

	if (floating >= 0 && floating < (int)mTiles.size() && floating < (int)mCells.size() && floating < (int)mTileViews.size())
	{
		const HomeLayout::Cell& place = mCells[floating];
		const TileAnim shown = floating < (int)mTileAnim.size() ? mTileAnim[floating] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
		const float w = place.w * cell, h = place.h * cell;
		const float lift = 1.05f;
		float x = mDragTile >= 0 ? mDragX - mDragOffX : view.x + shown.col * cell - scroll;
		float y = mDragTile >= 0 ? mDragY - mDragOffY : view.y + shown.row * cell;

		// (it grows around its center)
		x -= w * (lift - 1.0f) / 2.0f;
		y -= h * (lift - 1.0f) / 2.0f;

		Renderer::setMatrix(trans);
		drawShadow(x, y, w * lift, h * lift, uiRadius(), cell * 0.25f, 0.35f);
		renderTile(trans, floating, x, y, w, h, lift, lift);
	}

	renderEditing(trans);

	// the cursor on an empty cell: the same outline as on a tile, over a faint cell
	if (mTileSelected < 0 && !mDockFocus)
	{
		auto theme = ThemeData::getMenuTheme();
		float inset = cell * 0.03f;
		float x = view.x + mCursorCol * cell - scroll;
		float y = view.y + mCursorRow * cell;

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);
		drawPanel(inset, inset, cell - 2 * inset, cell - 2 * inset, faint(lightScheme() ? 0x0C : 0x0A), uiRadius());
		drawOutline(inset, inset, cell - 2 * inset, cell - 2 * inset, theme->Text.color, uiLine(), uiRadius());
	}

	Renderer::popClipRect();

	if (mTiles.empty())
	{
		mEmpty->setText(_("NO TILES: PRESS SELECT TO ADD SOME"));
		mEmpty->render(trans);
	}
}

// ---------------------------------------------------------------------------------------------
// editing with a finger or the mouse

// Where the button + is: at the end of the row of the title
Renderer::Rect HomeView::plusRect() const
{
	const int size = (int)chipHeight();
	const Renderer::Rect view = viewport();
	return Renderer::Rect(view.x + view.w - size, (int)mainTopInset(), size, size);
}

// The area of the dashboard (empty cells too)
bool HomeView::inPanelAt(int x, int y) const
{
	const Renderer::Rect view = viewport();
	return x >= view.x && x < view.x + view.w && y >= view.y && y < view.y + view.h;
}

void HomeView::beginEdit(int selected)
{
	if (mTileMode != TileMode::None)
		return;

	HomeLayout::fix(mTiles);
	LOG(LogInfo) << "Home: editing the tiles (selected " << selected << ")";
	mTileMode = TileMode::Edit;
	mDockFocus = false;
	mLastTouched = selected >= 0 ? selected : mTileSelected; // (nothing touched yet: the one the cursor was on)
	mTileSelected = selected;
	mLiftTile = mDragTile = mHandle = -1;
	mPadGrab = false;
	mPadHandle = -1;
	updateEditHint();
	ViewController::get()->updateHelpPrompts();
	Sound::navigation(Sound::Nav::Scroll);
}

// A tile was touched: it is the one the cursor is on (and the one the editing leaves it on)
void HomeView::touchTile(int tile)
{
	if (tile < 0 || tile >= (int)mCells.size())
		return;

	mPadGrab = false;
	mPadHandle = -1;
	mTileSelected = tile;
	mLastTouched = tile;
	mCursorCol = mCells[tile].col;
	mCursorRow = mCells[tile].row;
	mSelectFlash = 1.0f;
}

void HomeView::endEdit()
{
	if (mTileMode != TileMode::Edit)
		return;

	mTileMode = TileMode::None;
	mLiftTile = mDragTile = mHandle = -1;
	mPadGrab = false;
	mPadHandle = -1;

	// the cursor stays on the tile that was touched last, or on the first one if none was
	const int target = mLastTouched >= 0 && mLastTouched < (int)mCells.size() ? mLastTouched : mCells.empty() ? -1 : 0;
	if (target >= 0)
	{
		mTileSelected = target;
		mCursorCol = mCells[target].col;
		mCursorRow = mCells[target].row;
	}
	mLastTouched = -1;
	saveTiles();
	updateEditHint();
	clampScroll();
	ViewController::get()->updateHelpPrompts();
}

// A tap while the tiles are edited
void HomeView::editTap(int x, int y)
{
	// a color of the palette
	const int swatch = swatchAt(x, y);
	if (swatch >= 0)
	{
		setTileColor(swatch);
		return;
	}

	const Renderer::Rect plus = plusRect();
	if (x >= plus.x && x < plus.x + plus.w && y >= plus.y && y < plus.y + plus.h)
	{
		openWidgetPicker();
		return;
	}

	const int tile = tileAt(x, y);
	if (tile >= 0 && tile == mTileSelected)
	{
		// the tile that is being edited: its options (the editing ends, the menu is for one thing at a time)
		endEdit();
		openTileMenu();
		return;
	}

	if (tile >= 0)
	{
		// the handles go to this one, and the others step back
		touchTile(tile);
		Sound::navigation(Sound::Nav::Scroll);
		return;
	}

	// an empty place: the editing ends
	if (inPanelAt(x, y))
	{
		endEdit();
		return;
	}
}

// A tile that was held and then moves: from here it follows the finger
void HomeView::beginTileDrag(int x, int y)
{
	const int tile = mLiftTile;
	mLiftTile = -1;
	if (tile < 0 || tile >= (int)mTiles.size() || tile >= (int)mCells.size())
		return;

	if (mTileMode == TileMode::None)
		beginEdit(tile);
	else
		HomeLayout::fix(mTiles);

	touchTile(tile);
	mDragBase = mTiles;
	mDragOverTrash = false;
	mDragTile = tile;
	mDragX = x;
	mDragY = y;
	mDragCol = mCells[tile].col;
	mDragRow = mCells[tile].row;
	mPointer.dragging = true; // (what follows is not a tap)

	// where the tile is now on the screen: the finger holds it from there
	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const HomeLayout::Cell& place = mCells[tile];
	const TileAnim shown = tile < (int)mTileAnim.size() ? mTileAnim[tile] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
	mDragOffX = x - (view.x + shown.col * cell - mShownScroll);
	mDragOffY = y - (view.y + shown.row * cell);
}

// The place under the tile that is dragged: the others make room for it
void HomeView::updateTileDrag()
{
	if (mDragTile < 0 || mDragTile >= (int)mCells.size())
		return;

	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const HomeLayout::Cell slot = mCells[mDragTile];

	// pulled over the bin: the others stay as they are, the tile goes if it is let go there
	const bool overTrash = (mDragX - mDragOffX) + slot.w * cell / 2 < trashEdge();
	if (overTrash != mDragOverTrash)
	{
		mDragOverTrash = overTrash;
		Sound::navigation(Sound::Nav::Scroll);
	}
	if (overTrash)
		return;

	const float fcol = (mDragX - mDragOffX - view.x + mShownScroll) / cell;
	const float frow = (mDragY - mDragOffY - view.y) / cell;
	const int col = std::min(std::max((int)std::lround(fcol), 0), HomeLayout::MAX_COLUMNS - slot.w);
	const int row = std::min(std::max((int)std::lround(frow), 0), HomeLayout::ROWS - slot.h);

	if (col == mDragCol && row == mDragRow)
		return;

	// every step is worked out from the tiles as they were, so going back to a place gives back what was in it
	if (!moveTileTo(mDragTile, col, row, mDragBase))
		return;

	mDragCol = col;
	mDragRow = row;
	Sound::navigation(Sound::Nav::Scroll);
}

// The zone of the bin: the margin at the left of the dashboard and a little more
float HomeView::trashEdge() const
{
	return std::max(0.0f, (float)viewport().x) + cellSize() * 0.35f;
}

void HomeView::endTileDrag()
{
	const int tile = mDragTile;
	const bool trash = mDragOverTrash;
	mDragTile = -1;
	mDragOverTrash = false;
	mDragBase.clear();

	// let go over the bin: the tile is removed (the one of what is running cannot be, it goes back to its place)
	if (trash && tile >= 0 && tile < (int)mTiles.size())
	{
		if (mTiles[tile].kind != HomeLayout::Kind::NowPlaying)
		{
			mTileSelected = tile;
			removeSelectedTile();
			return;
		}

		mWindow->displayNotificationMessage(_("THIS TILE CANNOT BE REMOVED"));
	}

	// it glides from where the finger left it to its place
	if (tile >= 0 && tile < (int)mTileAnim.size())
	{
		const float cell = cellSize();
		const Renderer::Rect view = viewport();
		mTileAnim[tile].col = (mDragX - mDragOffX - view.x + mShownScroll) / cell;
		mTileAnim[tile].row = (mDragY - mDragOffY - view.y) / cell;
	}

	saveTiles();
	ensureVisible();
}

// The handle of the selected tile that is under (x, y): 0 left, 1 right, 2 top, 3 bottom; -1 if none
int HomeView::handleAt(int x, int y) const
{
	if (mTileMode != TileMode::Edit || mDragTile >= 0 || mTileSelected < 0 || mTileSelected >= (int)mCells.size())
		return -1;

	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const HomeLayout::Cell& c = mCells[mTileSelected];
	const float left = view.x + c.col * cell - mShownScroll, top = view.y + c.row * cell;
	const float right = left + c.w * cell, bottom = top + c.h * cell;
	const float centers[4][2] = { { left, top + (bottom - top) / 2 }, { right, top + (bottom - top) / 2 }, { left + (right - left) / 2, top }, { left + (right - left) / 2, bottom } };

	// (a finger is thick: the target is wider than the handle that is drawn)
	const float reach = std::max(cell * 0.2f, 26.0f);
	int best = -1;
	float bestDistance = reach;
	for (int i = 0; i < 4; i++)
	{
		const float distance = std::hypot(x - centers[i][0], y - centers[i][1]);
		if (distance <= bestDistance)
		{
			bestDistance = distance;
			best = i;
		}
	}

	return best;
}

// The size and the place of a tile, if that is allowed (the same limits as with the buttons: it does not go over another tile)
bool HomeView::tryRect(int index, int col, int row, int w, int h)
{
	if (index < 0 || index >= (int)mTiles.size())
		return false;

	const HomeLayout::Tile before = mTiles[index];
	HomeLayout::Tile& tile = mTiles[index];
	tile.col = col;
	tile.row = row;
	tile.w = w;
	tile.h = h;
	HomeLayout::clampSize(tile);

	bool valid = tile.w == w && tile.h == h && col >= 0 && row >= 0 && col + w <= HomeLayout::MAX_COLUMNS && row + h <= HomeLayout::ROWS;

	if (valid && tile.kind == HomeLayout::Kind::NowPlaying && !HomeLayout::validShape(tile))
		valid = false;

	if (valid)
	{
		const std::vector<HomeLayout::Cell> cells = HomeLayout::place(mTiles);
		for (size_t i = 0; i < mTiles.size() && valid; i++)
		{
			// every tile is where it was; the one that changes is where and as big as it was asked
			valid = cells[i].col == mTiles[i].col && cells[i].row == mTiles[i].row;
			if (valid && (int)i == index)
				valid = cells[i].w == mTiles[i].w && cells[i].h == mTiles[i].h;
		}
	}

	if (!valid)
	{
		tile = before;
		return false;
	}

	applyTiles();
	return true;
}

// A handle is pulled: its side goes to the line of the grid that is nearest to the finger, as far as it is allowed
void HomeView::updateHandleDrag(int x, int y)
{
	if (mHandle < 0 || mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const int gx = (int)std::lround((x - view.x + mShownScroll) / cell);
	const int gy = (int)std::lround((y - view.y) / cell);
	const int index = mTileSelected;
	const HomeLayout::Tile now = mTiles[index];

	// the wanted value is tried first, then the ones between it and the one the tile has
	auto walk = [&](int wanted, int current, const std::function<bool(int)>& attempt)
	{
		for (int value = wanted; value != current; value += value < current ? 1 : -1)
			if (attempt(value))
				return;
	};

	switch (mHandle)
	{
	case 0: // left: the right side stays
		walk(gx, now.col, [&](int col) { return tryRect(index, col, now.row, now.col + now.w - col, now.h); });
		break;
	case 1: // right
		walk(gx - now.col, now.w, [&](int w) { return tryRect(index, now.col, now.row, w, now.h); });
		break;
	case 2: // top
		walk(gy, now.row, [&](int row) { return tryRect(index, now.col, row, now.w, now.row + now.h - row); });
		break;
	case 3: // bottom
		walk(gy - now.row, now.h, [&](int h) { return tryRect(index, now.col, now.row, now.w, h); });
		break;
	}
}

// ---------------------------------------------------------------------------------------------
// the colors of a widget

// The strip of a widget has its own color, then none (clear: only the volume over the wallpaper) and then the palette; the one of
// the wallpaper has the color of the menu and then the palette (and the check)
static const int WALLPAPER_EXTRA = 1;
static const int TILE_EXTRA = 2;
static const char* const CLEAR_COLOR = "transparent";

// Only a widget has a color to choose (not the shortcut of a game or an app), while the tiles are edited
bool HomeView::paletteAvailable() const
{
	return mColorMode || mTileMode == TileMode::Edit && mTileSelected >= 0 && mTileSelected < (int)mTiles.size() && mTiles[mTileSelected].kind != HomeLayout::Kind::Shortcut;
}

float HomeView::dockTravel() const
{
	return mSize.y() - (float)dockRect().y + 4.0f;
}

// Where the squircle of a color is: a row where the dock is (smaller if the screen is narrow)
// The squircles of the strip: the own color, the ones of the palette and, for the background, the check that keeps the choice
int HomeView::swatchTotal() const
{
	int count = 0;
	imagoColors(count);
	return count + (mColorMode ? WALLPAPER_EXTRA + 1 : TILE_EXTRA);
}

Renderer::Rect HomeView::swatchRect(int index) const
{
	const int count = swatchTotal();

	const Renderer::Rect dock = dockRect();
	const float size = std::min((float)dock.h * 0.92f, mSize.x() * 0.94f / (count * 1.18f));
	const float gap = size * 0.18f;
	const float total = count * size + (count - 1) * gap;
	const float x = (mSize.x() - total) / 2.0f + index * (size + gap);
	return Renderer::Rect((int)x, (int)(dock.y + (dock.h - size) / 2.0f), (int)size, (int)size);
}

int HomeView::swatchAt(int x, int y) const
{
	if (!paletteAvailable() || mPaletteSlide < 1.0f)
		return -1;

	for (int i = 0; i < swatchTotal(); i++)
	{
		const Renderer::Rect r = swatchRect(i);
		const int pad = (int)(r.w * 0.09f); // (the gap is part of the target)
		if (x >= r.x - pad && x < r.x + r.w + pad && y >= r.y - pad && y < r.y + r.h + pad)
			return i;
	}

	return -1;
}

// The place of the color of the selected tile in the palette: 0 is its own
int HomeView::tileColorIndex() const
{
	if (!paletteAvailable() || mTiles[mTileSelected].color.empty())
		return 0;

	if (mTiles[mTileSelected].color == CLEAR_COLOR)
		return 1;

	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	for (int i = 0; i < count; i++)
		if (mTiles[mTileSelected].color == colors[i].id)
			return i + TILE_EXTRA;

	return 0;
}

// The place in the strip of the color of the background (0 is the one of the menu)
static int wallpaperColorIndex()
{
	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	const std::string id = Settings::getInstance()->getString("WallpaperColor");
	for (int i = 0; i < count; i++)
		if (id == colors[i].id)
			return i + WALLPAPER_EXTRA;

	return 0;
}

int HomeView::currentColorIndex() const
{
	return mColorMode ? wallpaperColorIndex() : tileColorIndex();
}

void HomeView::setTileColor(int index)
{
	if (!paletteAvailable())
		return;

	int count = 0;
	const ImagoColor* colors = imagoColors(count);

	if (mColorMode)
	{
		// the check is the last one
		if (index == count + WALLPAPER_EXTRA)
		{
			endColorMode(true);
			return;
		}

		if (index < 0 || index > count + WALLPAPER_EXTRA)
			return;

		const std::string id = index < WALLPAPER_EXTRA ? "menu" : colors[index - WALLPAPER_EXTRA].id;
		Settings::getInstance()->setString("WallpaperColor", id);
		mWallpaper->setColorId(id);
		Sound::navigation(Sound::Nav::Scroll);
		return;
	}

	if (index < 0 || index >= count + TILE_EXTRA)
		return;

	mTiles[mTileSelected].color = index == 0 ? "" : index == 1 ? CLEAR_COLOR : colors[index - TILE_EXTRA].id;
	mSelectFlash = 1.0f;
	saveTiles();
	Sound::navigation(Sound::Nav::Scroll);
}

// The next (or the previous) color, from the pad
void HomeView::cycleTileColor(int step)
{
	int count = 0;
	imagoColors(count);
	count += mColorMode ? WALLPAPER_EXTRA : TILE_EXTRA;
	setTileColor((currentColorIndex() + step + count) % count);
}

void HomeView::renderPalette(const Transform4x4f& trans)
{
	if (mPaletteSlide <= 0.0f)
		return;

	const float s = mPaletteSlide;
	Transform4x4f up = trans;
	up.translate(Vector3f(0.0f, (1.0f - s * s * (3.0f - 2.0f * s)) * dockTravel(), 0.0f));
	Renderer::setMatrix(up);

	auto theme = ThemeData::getMenuTheme();
	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	const int chosen = mColorMode ? wallpaperColorIndex() : mTileSelected >= 0 && mTileSelected < (int)mTiles.size() ? tileColorIndex() : -1;
	const HomeLayout::Kind kind = mTileSelected >= 0 && mTileSelected < (int)mTiles.size() ? mTiles[mTileSelected].kind : HomeLayout::Kind::DigitalClock;

	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const float keep = 1.0f - 0.38f * (0.5f + 0.5f * (float)std::sin(seconds * 2.0 * M_PI / 1.1));

	for (int i = 0; i < swatchTotal(); i++)
	{
		Renderer::Rect r = swatchRect(i);
		const bool on = i == chosen;
		const float grow = on ? r.w * 0.06f : 0.0f;
		const float x = r.x - grow, y = r.y - grow, w = r.w + 2 * grow, h = r.h + 2 * grow;
		const float radius = w * 0.34f; // (a squircle: very round corners)
		const int extra = mColorMode ? WALLPAPER_EXTRA : TILE_EXTRA;
		const bool check = mColorMode && i == count + WALLPAPER_EXTRA;
		const bool clear = !mColorMode && i == 1; // (none: a glass that shows the wallpaper)
		unsigned int color = i < extra ? (mColorMode ? (menuPanelColor() | 0xFF) : clear ? 0xFFFFFF38 : (widgetColor(kind) != 0 ? widgetColor(kind) : 0x2A2F3AFF)) : check ? menuSelectionColor() : colors[i - extra].dark;

		// (the background goes from the light stop of its color to the dark one: the squircle shows the middle)
		if (mColorMode && !check && i >= extra)
		{
			const ImagoColor& c = colors[i - extra];
			unsigned int mixed = 0;
			for (int shift = 24; shift >= 8; shift -= 8)
				mixed |= ((((c.light >> shift) & 0xFF) + ((c.dark >> shift) & 0xFF)) / 2) << shift;
			color = mixed | 0xFF;
		}

		Renderer::setMatrix(up);
		drawShadow(x, y, w, h, radius, w * 0.22f, 0.35f);
		drawPanel(x, y, w, h, clear ? 0xEEEEEEFF : color, radius);

		// the clear one: the checkerboard that means "nothing" (inside the corners, so that it does not poke out of them)
		if (clear)
		{
			const int cells = 4;
			const float inner = w * 0.72f, cell = inner / cells;
			const float ox = x + (w - inner) / 2, oy = y + (h - inner) / 2;
			const unsigned int grey = Renderer::convertColor(0xB8B8B8FF);
			Renderer::bindTexture(0);
			for (int row = 0; row < cells; row++)
				for (int col = 0; col < cells; col++)
					if ((row + col) % 2 == 1)
					{
						const float cx = ox + col * cell, cy = oy + row * cell;
						Renderer::Vertex quad[4] = {
							Renderer::Vertex(Vector2f(cx, cy), Vector2f(0, 0), grey), Renderer::Vertex(Vector2f(cx, cy + cell), Vector2f(0, 0), grey),
							Renderer::Vertex(Vector2f(cx + cell, cy), Vector2f(0, 0), grey), Renderer::Vertex(Vector2f(cx + cell, cy + cell), Vector2f(0, 0), grey) };
						Renderer::drawTriangleStrips(quad, 4);
					}
		}

		drawVolume(mWindow, up, x, y, w, h, radius);

		// the one that is chosen has the outline of every cursor, which pulses
		if (on)
		{
			const unsigned int shade = (unsigned int)(255.0f * keep);
			drawOutline(x - 3, y - 3, w + 6, h + 6, (shade << 24) | (shade << 16) | (shade << 8) | 0xFF, uiLine(), radius + 3);
		}

		// the check: two strokes
		if (check)
		{
			const auto stroke = [&](float x1, float y1, float x2, float y2)
			{
				const float t = std::max(3.0f, w * 0.07f);
				float dx = x2 - x1, dy = y2 - y1;
				const float len = std::sqrt(dx * dx + dy * dy);
				const float nx = -dy / len * t / 2, ny = dx / len * t / 2;
				const unsigned int c = Renderer::convertColor(0xFFFFFFFF);
				Renderer::Vertex quad[4] = {
					Renderer::Vertex(Vector2f(x1 + nx, y1 + ny), Vector2f(0, 0), c), Renderer::Vertex(Vector2f(x1 - nx, y1 - ny), Vector2f(0, 0), c),
					Renderer::Vertex(Vector2f(x2 + nx, y2 + ny), Vector2f(0, 0), c), Renderer::Vertex(Vector2f(x2 - nx, y2 - ny), Vector2f(0, 0), c) };
				Renderer::bindTexture(0);
				Renderer::drawTriangleStrips(quad, 4);
			};
			stroke(x + w * 0.27f, y + h * 0.53f, x + w * 0.44f, y + h * 0.70f);
			stroke(x + w * 0.44f, y + h * 0.70f, x + w * 0.74f, y + h * 0.32f);
		}

		// the own color is marked with a dot: it is what the widget has when it is not given one
		if (i == 0)
			drawPanel(x + w * 0.4f, y + h * 0.4f, w * 0.2f, h * 0.2f, 0xFFFFFFC0, w * 0.1f);
	}
	(void) theme;
}

void HomeView::beginColorMode()
{
	if (mTileMode == TileMode::Edit)
		endEdit();

	mColorBackup = Settings::getInstance()->getString("WallpaperColor");
	mColorMode = true;
	mColorPressed = false;
	mDockFocus = false;
	ViewController::get()->updateHelpPrompts();
}

void HomeView::endColorMode(bool accept)
{
	if (!mColorMode)
		return;

	mColorMode = false;
	if (accept)
		Settings::getInstance()->saveFile();
	else
	{
		Settings::getInstance()->setString("WallpaperColor", mColorBackup);
		mWallpaper->setColorId(mColorBackup);
	}

	ViewController::get()->updateHelpPrompts();
}

// A touch while the color is chosen: a color or the check, and anywhere else puts the color back
void HomeView::colorTap(int x, int y)
{
	if (mPaletteSlide < 1.0f)
		return;

	const int swatch = swatchAt(x, y);
	if (swatch >= 0)
		setTileColor(swatch);
	else
		endColorMode(false);
}

// What is drawn over the tiles while they are edited: the handles of the selected one, and the button +
void HomeView::renderEditing(const Transform4x4f& trans)
{
	if (mTileMode != TileMode::Edit)
		return;

	auto theme = ThemeData::getMenuTheme();
	const float cell = cellSize();
	const Renderer::Rect view = viewport();

	if (mTileSelected >= 0 && mTileSelected < (int)mCells.size() && mDragTile < 0 && !mPadGrab)
	{
		const HomeLayout::Cell& place = mCells[mTileSelected];
		const TileAnim shown = mTileSelected < (int)mTileAnim.size() ? mTileAnim[mTileSelected] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
		const float inset = cell * 0.03f;
		const float left = view.x + shown.col * cell - mShownScroll + inset, top = view.y + shown.row * cell + inset;
		const float right = view.x + (shown.col + shown.w) * cell - mShownScroll - inset, bottom = view.y + (shown.row + shown.h) * cell - inset;
		const float centers[4][2] = { { left, (top + bottom) / 2 }, { right, (top + bottom) / 2 }, { (left + right) / 2, top }, { (left + right) / 2, bottom } };
		const float radius = std::max(11.0f, cell * 0.095f);
		const unsigned int accent = menuSelectionColor();

		Renderer::setMatrix(trans);
		for (int i = 0; i < 4; i++)
		{
			// under the mouse a handle grows a little; pulled, it grows more, changes color and has a halo
			const bool pulled = i == mHandle || i == mPadHandle;
			const float r = pulled ? radius * 1.45f : i == mHandleHover ? radius * 1.2f : radius;

			if (pulled)
				drawPanel(centers[i][0] - r * 1.7f, centers[i][1] - r * 1.7f, 3.4f * r, 3.4f * r, withAlpha(accent, 0x50), r * 1.7f);

			drawPanel(centers[i][0] - r - 3, centers[i][1] - r - 3, 2 * (r + 3), 2 * (r + 3), 0x000000B0, r + 3);
			drawPanel(centers[i][0] - r, centers[i][1] - r, 2 * r, 2 * r, pulled ? accent : theme->Text.color, r);
		}
	}

	// the button +: the list of widgets that can be added
	const Renderer::Rect plus = plusRect();
	const float margin = plus.w * 0.12f;
	const float arm = plus.w * 0.3f, thick = std::max(2.0f, plus.w * 0.08f);
	const float cx = plus.x + plus.w / 2.0f, cy = plus.y + plus.h / 2.0f;
	Renderer::setMatrix(trans);
	drawPanel(plus.x + margin, plus.y + margin, plus.w - 2 * margin, plus.h - 2 * margin, withAlpha(theme->Text.color, 0x30), (plus.w - 2 * margin) / 2.0f);
	Renderer::drawRect(cx - arm, cy - thick / 2.0f, 2 * arm, thick, theme->Text.color);
	Renderer::drawRect(cx - thick / 2.0f, cy - arm, thick, 2 * arm, theme->Text.color);

	mEditHint->setColor(withAlpha(theme->Text.color, 0xB0));
	mEditHint->render(trans);
}

void HomeView::render(const Transform4x4f& parentTrans)
{
	stepSlides();

	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	// the wallpaper chosen for Home (by default, a composition of the colors of the menu)
	mWallpaper->render(trans);
	Renderer::setMatrix(trans);
	drawEdgeFades(mSize.x(), mSize.y());

	renderDashboard(trans);
	renderScrollbar(trans);
	renderTrash(trans);
	if (mDockSlide < 1.0f)
	{
		const float s = 1.0f - mDockSlide;
		Transform4x4f down = trans;
		down.translate(Vector3f(0.0f, (1.0f - s * s * (3.0f - 2.0f * s)) * dockTravel(), 0.0f));
		renderDock(down);
	}
	renderPalette(trans);
	renderInfo(trans);
}

// While the tiles are edited: the left of the screen fades to black (whatever the theme) with a bin, where a tile is dragged to remove it
void HomeView::renderTrash(const Transform4x4f& trans)
{
	if (mTileMode != TileMode::Edit || mColorMode)
		return;

	const float cell = cellSize();
	const float edge = trashEdge();
	const float reach = edge + cell * 0.9f;
	const float strongest = mDragOverTrash ? 0.92f : mDragTile >= 0 ? 0.8f : 0.62f;

	// a soft ramp that eases out (like the ones at the top and the bottom of the screen): columns of vertices, black, that go from
	// the most opaque at the edge of the screen to nothing
	const int steps = 12;
	std::vector<Renderer::Vertex> strip;
	strip.reserve(2 * (steps + 1));
	for (int i = 0; i <= steps; i++)
	{
		const float t = (float)i / steps;
		const unsigned int c = Renderer::convertColor((unsigned int)(strongest * (1.0f - t) * (1.0f - t) * 255.0f));
		strip.push_back(Renderer::Vertex(Vector2f(t * reach, 0.0f), Vector2f(0, 0), c));
		strip.push_back(Renderer::Vertex(Vector2f(t * reach, mSize.y()), Vector2f(0, 0), c));
	}

	Renderer::setMatrix(trans);
	Renderer::bindTexture(0);
	Renderer::drawTriangleStrips(strip.data(), (unsigned int)strip.size());

	if (!mTrashIcon)
	{
		mTrashIcon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		mTrashIcon->setOrigin(0.5f, 0.5f);
		mTrashIcon->setImage(":/dock/trash.svg");
	}

	const float side = cell * (mDragOverTrash ? 0.5f : 0.4f);
	mTrashIcon->setResize(side, side);
	mTrashIcon->setPosition(std::max(side * 0.7f, edge * 0.5f), mSize.y() / 2);
	mTrashIcon->setColorShift(mDragOverTrash ? 0xFF5A4FFF : 0xFFFFFFE0);
	mTrashIcon->render(trans);
}

// The color of each circle of the dock, from the same sets as the widgets (deep blue, aqua green, pink, GameCube purple; the settings in orange and the power in red)
static unsigned int dockIconColor(int dock)
{
	static const unsigned int colors[] = { 0x0C3C9AFF, 0x0A8F82FF, 0xB0346FFF, 0x4B36A8FF, 0xE07A10FF, 0xC62828FF };
	return colors[dock % 6];
}

void HomeView::renderDock(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect dock = dockRect();
	float cell = (float)dock.w / DOCK_COUNT;

	// the icons float over the wallpaper, each in a circle of its own with a soft shadow (all of it pictures with smooth edges)
	const float diameter = dock.h * 0.92f;

	// how dark a shadow is under a light scheme, and the pulse of the ring (the same as the other cursors)
	const float shadowFactor = lightScheme() ? 0.4f : 1.0f;
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const float keep = 1.0f - 0.38f * (0.5f + 0.5f * (float)std::sin(seconds * 2.0 * M_PI / 1.1));
	const unsigned int shade = (unsigned int)(255.0f * keep);

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		// a press on an icon shows the cursor of the keyboard and the pad, as if it was chosen with them
		bool selected = (mDockFocus && i == mDock) || i == mDockPressed;
		const float light = mDockLight[i];

		// the one under the cursor rises a little
		const bool raised = selected;
		float cx = dock.x + (i + 0.5f) * cell;
		float cy = dock.y + dock.h / 2.0f - (raised ? dock.h * 0.04f : 0.0f);
		(void) diameter;

		const int variant = raised ? 1 : 0;
		const unsigned int fade = (unsigned int)(255.0f * std::min(1.0f, (selected ? 1.5f : 1.0f) * shadowFactor * 0.12f));

		mDockShadow[variant]->setPosition(cx, cy);
		mDockShadow[variant]->setColorShift(0xFFFFFF00 | fade);
		mDockShadow[variant]->render(trans);

		// the circle is lighter under the mouse, and more when it is pressed
		unsigned int tint = dockIconColor(i);
		for (int shift = 24; shift >= 8; shift -= 8)
		{
			const float channel = (float)((tint >> shift) & 0xFF);
			tint = (tint & ~(0xFFu << shift)) | ((unsigned int)(channel + (255.0f - channel) * 0.4f * light) << shift);
		}

		mDockDisc[variant]->setPosition(cx, cy);
		mDockDisc[variant]->setColorShift(tint);
		mDockDisc[variant]->render(trans);

		// light and shade over the circle
		{
			const float d = (float)std::round(variant == 1 ? diameter * 1.1f : diameter);
			drawVolume(mWindow, trans, cx - d / 2, cy - d / 2, d, d, d / 2);
		}

		// the outline every cursor has
		if (selected)
		{
			mDockRing->setPosition(cx, cy);
			mDockRing->setColorShift((shade << 24) | (shade << 16) | (shade << 8) | 0xFF);
			mDockRing->render(trans);
		}

		mDockIcon[i]->setPosition(cx, cy);
		mDockIcon[i]->setColorShift(0xFFFFFFFF);
		mDockIcon[i]->render(trans);
	}
}

// ---------------------------------------------------------------------------------------------
// touch and mouse

// Puts the cursor on the empty cell at a point of the screen, if there is one in reach of the cursor
bool HomeView::freeCellAt(int x, int y)
{
	Renderer::Rect view = viewport();
	if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return false;

	float cell = cellSize();
	int col = (int)((x - view.x + mScroll) / cell);
	int row = (int)((y - view.y) / cell);

	if (row >= HomeLayout::ROWS || col > lastCursorColumn() || tileAtCell(col, row) >= 0)
		return false;

	mCursorCol = col;
	mCursorRow = row;
	mTileSelected = -1;
	return true;
}

int HomeView::tileAt(int x, int y) const
{
	Renderer::Rect view = viewport();
	if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return -1;

	float cell = cellSize();
	float cx = (x - view.x + mScroll) / cell;
	float cy = (y - view.y) / cell;

	for (int i = 0; i < (int)mCells.size(); i++)
		if (cx >= mCells[i].col && cx < mCells[i].col + mCells[i].w && cy >= mCells[i].row && cy < mCells[i].row + mCells[i].h)
			return i;

	return -1;
}

bool HomeView::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	// choosing the color of the background: a touch is a tap when it is let go
	if (mColorMode)
	{
		// (the end of a touch that began over the menus that closed to get here is not a tap)
		if (pressed)
			mColorPressed = true;
		else if (mColorPressed)
		{
			mColorPressed = false;
			colorTap(x, y);
		}

		return true;
	}

	if (pressed)
	{
		mPointer.press(x, y, mScroll);
		mPressMs = 0;
		mLiftTile = mDragTile = mHandle = -1;
		mWidgetTouch = -1;
		mWidgetGrab = false;
		mBarDrag = scrollbarAt(x, y);
		mDockPressed = mBarDrag ? -1 : dockAt(x, y);
		if (mBarDrag)
		{
			mPointer.dragging = true;
			scrollbarTo(x);
		}

		// a handle of the tile that is selected: it is pulled, it is not a tap or a scroll
		if (!mBarDrag)
		{
			mHandle = handleAt(x, y);
			if (mHandle >= 0)
			{
				HomeLayout::fix(mTiles);
				mPointer.dragging = true;
			}
		}

		// a press on a widget of Android is for it from the first moment (a button is seen pressed, a list takes the finger);
		// it stops being for it if the finger goes sideways (it is the dashboard that scrolls) or stays (the tile is lifted)
		if (!mBarDrag && mDockPressed < 0 && mHandle < 0 && mTileMode == TileMode::None)
		{
			const int tile = tileAt(x, y);
			if (tile >= 0 && mTiles[tile].kind == HomeLayout::Kind::AndroidWidget)
			{
				mWidgetTouch = tile;
				sendWidgetTouch(tile, 0, x, y);
			}
		}

		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPointer.pressed)
		return false;

	// the end of a touch that a widget of Android was having
	const int widgetTile = mWidgetTouch;
	const bool widgetGrabbed = mWidgetGrab;
	mWidgetTouch = -1;
	mWidgetGrab = false;
	if (widgetTile >= 0)
		sendWidgetTouch(widgetTile, 1, x, y);

	mWindow->releaseMouseCapture();
	mBarDrag = false;
	mDockPressed = -1;

	const bool wasHandle = mHandle >= 0;
	const bool wasDrag = mDragTile >= 0;
	const int wasLifted = mLiftTile;
	mHandle = -1;
	mLiftTile = -1;

	const bool tap = mPointer.release();

	// a gesture that the widget took (a list that was moved) is not a tap on anything
	if (widgetGrabbed)
		return true;

	if (wasHandle)
	{
		saveTiles();
		return true;
	}

	if (wasDrag)
	{
		endTileDrag();
		return true;
	}

	// held and let go: this is the tile that is edited now
	if (wasLifted >= 0 && wasLifted < (int)mTiles.size())
	{
		mDockFocus = false;
		if (mTileMode == TileMode::None)
			beginEdit(wasLifted);
		touchTile(wasLifted);

		return true;
	}

	if (tap && mTileMode == TileMode::Edit)
		editTap(x, y);
	else if (tap)
	{
		int dock = dockAt(x, y);
		if (dock >= 0)
		{
			mDock = dock;
			mDockFocus = true; // (there is one cursor: it goes where the touch was)
			mDockHover = -1;
			activateDock(dock);
		}
		else
		{
			int tile = tileAt(x, y);
			if (tile >= 0)
			{
				mDockFocus = false;
				mTileSelected = tile;
				mLastTouched = tile;
				if (mTiles[tile].kind == HomeLayout::Kind::AndroidWidget)
				{
					// (it had the touch already: see the press)
					if (widgetTile != tile)
					{
						const Renderer::Rect view = viewport();
						touchWidget(tile, x - view.x + mScroll - mCells[tile].col * cellSize(), y - view.y - mCells[tile].row * cellSize());
					}
				}
				else
					activate(tile);
			}
			else if (freeCellAt(x, y))
			{
				// (an empty place is held to edit the tiles: a tap only puts the cursor there)
				mDockFocus = false;
			}
		}
	}

	return true;
}

void HomeView::onMouseLeave()
{
	GuiComponent::onMouseLeave();
	mDockHover = -1;
}

void HomeView::onMouseMove(int x, int y)
{
	if (mColorMode)
		return;

	mDockHover = dockAt(x, y);
	mHandleHover = mPointer.pressed ? -1 : handleAt(x, y);

	if (!mPointer.pressed)
		return;

	if (mHandle >= 0)
	{
		updateHandleDrag(x, y);
		return;
	}

	if (mDragTile >= 0)
	{
		mDragX = x;
		mDragY = y;
		updateTileDrag();
		return;
	}

	// a tile that is held (lifted) and then moves is dragged; as long as it stays, the dashboard does not scroll
	if (mLiftTile >= 0)
	{
		if (std::hypot((float)(x - mPointer.pressX), (float)(y - mPointer.pressY)) > Renderer::getTouchSlop())
			beginTileDrag(x, y);

		return;
	}

	// a finger on a widget of Android: up and down is for the widget (it scrolls what it has), sideways is for the dashboard
	if (mWidgetTouch >= 0)
	{
		if (!mWidgetGrab)
		{
			const float dx = (float)(x - mPointer.pressX), dy = (float)(y - mPointer.pressY);
			if (std::hypot(dx, dy) > Renderer::getTouchSlop())
			{
				if (std::fabs(dy) > std::fabs(dx))
				{
					mWidgetGrab = true;
					mPointer.dragging = true; // (not a tap, and not a press that lifts the tile)
				}
				else
				{
					sendWidgetTouch(mWidgetTouch, 3, x, y);
					mWidgetTouch = -1;
				}
			}
		}

		if (mWidgetGrab)
		{
			sendWidgetTouch(mWidgetTouch, 2, x, y);
			return;
		}
	}

	// a press that slides off its icon is not a tap on it any more
	if (mDockPressed >= 0 && mDockPressed != mDockHover)
		mDockPressed = -1;

	if (mBarDrag)
	{
		scrollbarTo(x);
		return;
	}

	// the dashboard scrolls sideways; a press that travels is a scroll, not a tap
	if (mPointer.drag(x, y, true, mSize.y(), mScroll))
	{
		clampScroll();
		mShownScroll = mScroll; // (it goes with the finger)
	}
}

bool HomeView::onMouseWheel(int delta)
{
	if (mColorMode)
		return true;

	mScroll -= delta * cellSize() * 0.5f;
	clampScroll();
	return true;
}
