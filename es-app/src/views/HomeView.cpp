#include "views/HomeViewShared.h"
#include "UiMetrics.h"
#include "utils/Randomizer.h"
#ifdef __ANDROID__
#include "guis/GuiAndroidSetup.h"
#endif

HomeView::HomeView(Window* window)
	: GuiComponent(window),
	mTileSelected(0), mOKButton("OK"), mDockFocus(false), mDock(0), mScroll(0), mClockElapsed(0), mNow(time(nullptr))
{
	mLocal = *localtime(&mNow);

	// before setSize(): the layout it triggers needs them
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("NO TILES: PRESS START TO ADD SOME"));
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);

	mEditHint = std::unique_ptr<TextComponent>(new TextComponent(window));

	mInfoName = std::unique_ptr<TextComponent>(new TextComponent(window));
	mInfoDetail = std::unique_ptr<TextComponent>(new TextComponent(window));

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		mDockIcon[i] = std::unique_ptr<ImageComponent>(new ImageComponent(window));
		mDockIcon[i]->setIsLinear(true);
	}

	for (int i = 0; i < 2; i++)
		mDockDisc[i] = std::unique_ptr<ImageComponent>(new ImageComponent(window));

	mDockRing = std::unique_ptr<ImageComponent>(new ImageComponent(window));

	mWallpaper = std::unique_ptr<WallpaperView>(new WallpaperView(window));

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	reload();
}

// ---------------------------------------------------------------------------------------------
// geometry


// The area under the row of sections and over the help bar
Renderer::Rect HomeView::viewport() const
{
	if (mViewport.w <= 0)
	{
		int top = (int)(UiMetrics::titleTop() * 1.227f + editRowHeight());
		int bottom = (int)(mSize.y() * 0.08f + dockHeight() + mSize.y() * 0.025f);
		int margin = (int)UiMetrics::pageMargin();
		mViewport = Renderer::Rect(margin, top, std::max(1, (int)mSize.x() - 2 * margin), std::max(1, (int)mSize.y() - top - bottom));
	}
	return mViewport;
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
	float w = h * 1.5f * dockCount();
	return Renderer::Rect((int)((mSize.x() - w) / 2), (int)(mSize.y() * 0.92f - h), (int)w, (int)h);
}

// The icon of what is open leads the dock only while there is one: without it the dock has a cell less and
// the others take its place
int HomeView::dockCount() const
{
	return GameSession::isActive() ? (int)DOCK_COUNT : (int)DOCK_COUNT - 1;
}

int HomeView::dockSlot(int index) const
{
	return GameSession::isActive() ? index : index - 1;
}

int HomeView::dockAt(int x, int y) const
{
	// (out of the screen while the tiles are edited, and on its way)
	if (mDockSlide > 0.0f)
		return -1;

	Renderer::Rect dock = dockRect();
	if (x < dock.x || x >= dock.x + dock.w || y < dock.y || y >= dock.y + dock.h)
		return -1;

	// (what is on the screen are the slots: the icon that is missing shifts the ones that follow it)
	const int slot = std::min(dockCount() - 1, (x - dock.x) * dockCount() / dock.w);
	return GameSession::isActive() ? slot : slot + 1;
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
	FileData* sLastPlayed = nullptr;
	bool sLastPlayedKnown = false;
	size_t sLastPlayedStamp = 0;
}

void forgetLastPlayed()
{
	sLastPlayedKnown = false;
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
std::vector<HomeLayout::Tile> loadSavedTiles(std::vector<std::string>* removed)
{
	const std::string dir = HomeLayout::tilesDir();

	if (!Utils::FileSystem::isDirectory(dir))
	{
		const std::string saved = Settings::getInstance()->getString("HomeTiles");

		// nothing saved: the default layout; a layout emptied on purpose was saved as "-"
		std::vector<HomeLayout::Tile> tiles = saved.empty() ? HomeLayout::defaults() : HomeLayout::parse(saved);

		if (HomeLayout::save(dir, tiles) && !saved.empty())
		{
			Settings::getInstance()->setString("HomeTiles", "");
			Settings::getInstance()->saveFile();
		}
	}

	std::unordered_map<std::string, std::unordered_map<std::string, std::string>> filesBySystem;
	auto lookupPath = [&filesBySystem](const std::string& platform, const std::string& filename) -> std::string
	{
		auto it = filesBySystem.find(platform);
		if (it == filesBySystem.end())
		{
			std::unordered_map<std::string, std::string> index;
			SystemData* system = SystemData::getSystem(platform);
			if (system != nullptr)
			{
				for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME))
					index.emplace(Utils::FileSystem::getFileName(game->getPath()), game->getPath());
			}
			it = filesBySystem.emplace(platform, std::move(index)).first;
		}
		auto found = it->second.find(filename);
		return found != it->second.end() ? found->second : "";
	};

	return HomeLayout::load(dir, lookupPath, removed);
}

void HomeView::reloadTiles()
{
	std::vector<std::string> removed;
	mTiles = loadSavedTiles(&removed);
	if (!removed.empty())
		mWindow->displayNotificationMessage(std::to_string(removed.size()) + " " + _("TILES REMOVED BECAUSE THEIR FILES WERE NOT RIGHT"));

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
	forgetLastPlayed();
	if (mRandomPath.empty())
		mRandomKnown = false; // (it never got a game to suggest: it is chosen when the tiles are built)
	reloadTiles();
	relayout();
}

// Builds the texts, icons and positions for the current size
void HomeView::relayout()
{
	mViewport = Renderer::Rect(0, 0, 0, 0);
	auto theme = ThemeData::getMenuTheme();

	float y = UiMetrics::titleTop();

	mEditHint->setFont(UiMetrics::smallFont());
	mEditHint->setHorizontalAlignment(ALIGN_RIGHT);
	mEditHint->setVerticalAlignment(ALIGN_CENTER);
	mEditHint->setPosition((float)viewport().x, y);
	mEditHint->setSize((float)viewport().w - editRowHeight() * 1.3f, editRowHeight()); // (the button + is at the end)

	relayoutInfo();

	mEmpty->setFont(UiMetrics::uiFont(UiMetrics::TEXT));
	mEmpty->setColor(theme->Text.color);
	mEmpty->setPosition(0, mSize.y() * 0.45f);
	mEmpty->setSize(mSize.x(), mSize.y() * 0.1f);

	relayoutTiles();
	relayoutDock();

	clampScroll();
	ensureVisible();
}

void HomeView::relayoutDock()
{
	mDockStyle = Settings::getInstance()->getString("DockStyle");
	// Remix Icon's (and a gamepad of Retrobox's), which a theme can replace with the icons of its menu
	// (menuIcons, the same element that carries the icons of the main menu: the names are the ones of
	// themeNames); they are drawn in white, to be tinted. The first one is the play glyph of what is open
	static const char* themeNames[DOCK_COUNT] = { "iconDockNowPlaying", "iconDockApps", "iconDockLibrary", "iconDockScreenshots", "iconDockStats", "iconDockSettings", "iconDockPower" };
	static const char* defaults[DOCK_COUNT] = { ":/icons/play-large-fill.svg", ":/icons/apps-2-fill.svg", ":/icons/retrobox-gamepad.svg", ":/icons/image-fill.svg", ":/icons/bar-chart-2-fill.svg", ":/icons/retrobox-settings.svg", ":/icons/retrobox-shut-down.svg" };

	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect dock = dockRect();
	float cell = (float)dock.w / dockCount();
	float side = dock.h * 0.56f;

	// the pictures of the circles, rasterized directly in memory (no temporary SVG files on disk)
	const float diameter = dock.h * 0.92f;
	const float line = uiLine();
	const float halo = std::max(1.5f, line * 0.4f);
	const float outer = 2 * halo + line;

	const auto makeSvg = [](const std::string& svg)
	{
		auto texture = TextureResource::get("", false, true);
		texture->initSVGFromMemory(svg.data(), svg.size());
		return texture;
	};

	// everything is drawn in a box whose side is 1000 units, the circle in the middle
	const auto px = [](float value) { return std::to_string((int)std::round(value)); };
	const auto num = [](float value) { return std::to_string((int)std::round(value)); };

	for (int i = 0; i < 2; i++)
	{
		const float d = i == 1 ? diameter * DOCK_LIFT : diameter;

		// the circle, white so that the color of each icon tints it
		mDockDisc[i]->setImage(makeSvg("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + px(d) + "\" height=\"" + px(d) + "\" viewBox=\"0 0 1000 1000\"><circle cx=\"500\" cy=\"500\" r=\"500\" fill=\"#ffffff\"/></svg>"));
		mDockDisc[i]->setResize((float)std::round(d), (float)std::round(d));
		mDockDisc[i]->setOrigin(0.5f, 0.5f);
	}

	// the ring of the cursor: a dark halo on each side of a white stroke, all of it outside of the circle (units: 1000 = the diameter)
	{
		const float d = diameter * DOCK_LIFT;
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

		mDockRing->setImage(makeSvg(svg));
		mDockRing->setResize((float)std::round(size / u), (float)std::round(size / u));
		mDockRing->setOrigin(0.5f, 0.5f);
	}

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		const bool quit = i == DOCK_POWER && !GuiMenu::offersPower(); // (on a desktop it leaves the program)
		std::string path = theme->getMenuIcon(quit ? "iconDockQuit" : themeNames[i]);
		mDockIcon[i]->setImage(!path.empty() ? path : quit ? ":/icons/retrobox-log-out.svg" : defaults[i]);
		mDockIcon[i]->setMaxSize(side, side);
		mDockIcon[i]->setOrigin(0.5f, 0.5f);
		// (the icon that is not there, when nothing is open, is left out of the dock: it is not drawn)
		mDockIcon[i]->setPosition(dock.x + (dockSlot(i) + 0.5f) * cell, dock.y + dock.h / 2.0f);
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
	{
		// (the library may not have been read yet: the picture chosen for the tile does not depend on it)
		const std::string image = Utils::FileSystem::exists(tile.art) ? tile.art : TileArtScrape::picturePath(tile.system, tile.path, tile.picture);
		custom = !image.empty();
		return image;
	}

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
FileData* HomeView::lastPlayedGame()
{
	if (sIndex != nullptr && sIndex->lastKnown)
		return sIndex->last;

	const size_t stamp = AppsView::sourceStamp();
	if (sLastPlayedKnown && sLastPlayedStamp == stamp)
		return sLastPlayed;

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

	sLastPlayed = last;
	sLastPlayedKnown = true;
	sLastPlayedStamp = stamp;

	if (sIndex != nullptr)
	{
		sIndex->last = last;
		sIndex->lastKnown = true;
	}

	return last;
}

// The game the random widget suggests: one among all the games there are (the ones shown), another one each
// time it is asked for. It is kept by system and path, not by pointer: the lists are made again at any moment
void HomeView::pickRandomGame()
{
	mRandomKnown = true;
	mRandomSystem.clear();
	mRandomPath.clear();

	// (the same systems the tile that continues looks at: no collections, no home)
	int total = 0;
	for (SystemData* system : SystemData::sSystemVector)
		if (!system->isCollection() && !system->isHomeOnly())
			total += (int)system->getRootFolder()->getFilesRecursive(GAME, true).size();

	if (total == 0)
		return;

	int target = Randomizer::random(total);
	for (SystemData* system : SystemData::sSystemVector)
	{
		if (system->isCollection() || system->isHomeOnly())
			continue;

		const std::vector<FileData*> games = system->getRootFolder()->getFilesRecursive(GAME, true);
		if (target < (int)games.size())
		{
			mRandomSystem = system->getName();
			mRandomPath = games[target]->getPath();
			return;
		}

		target -= (int)games.size();
	}
}

// Another suggestion (back on Home with nothing open, or the Y button): a different one, and the tiles are
// built again to show it (sound: someone asked for it with a button)
void HomeView::rollRandomGame(bool sound)
{
	if (Library::pending())
		return;

	const std::string before = mRandomPath;
	pickRandomGame();
	for (int tries = 0; tries < 3 && !mRandomPath.empty() && mRandomPath == before; tries++)
		pickRandomGame();

	if (sound)
		Sound::navigation(Sound::Nav::Scroll);

	if (mRandomPath != before)
		relayoutTiles();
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
	float cell = cellSize();

	// the words have the same size in every tile, whatever the size of the tile (the figures of the clocks are as large as fits)
	const float wordSize = std::min(cell * 0.14f, std::max(UiMetrics::small(), cell * 0.1f));
	const float wordH = wordSize * 1.6f;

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
			t->setFont(Font::get((int)std::max(8.0f, size)));
			t->setHorizontalAlignment(horizontal);
			t->setVerticalAlignment(ALIGN_CENTER);
			t->setPosition(tx, ty);
			t->setSize(tw, th);
			return t;
		};

		const auto words = [&](float tx, float ty, float tw, float th, Alignment horizontal)
		{
			auto t = text(wordSize, tx, ty, tw, th, horizontal);
			t->setFont(UiMetrics::inPixels(FONT_PATH_CONDENSED, wordSize));
			return t;
		};

		view.game = nullptr;
		view.cover = false;

		// A game or an app in the way of the one that is running: its picture covers the tile (an app's
		// icon stays whole, unless a picture was chosen for it), with what it is up on the left and the
		// name down on the left (it moves when it does not fit, see renderRunning)
		auto cover = [&](const std::string& head, const std::string& headIcon, bool app)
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
			view.icon->setRoundCorners(uiRadius());

			// at the top: a picture of what it is, and the words where they do not take the whole tile
			if (!head.empty())
			{
				const float headX = inset + edge, headY = inset + edge * 0.5f;
				view.mark = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
				view.mark->setImage(headIcon);
				view.mark->setResize(wordH, wordH);
				view.mark->setPosition(headX, headY);

				const float wordsX = headX + wordH + edge * 0.5f;
				const float wordsW = UiMetrics::inPixels(FONT_PATH_CONDENSED, wordSize)->sizeText(head).x() + 1;
				if (wordsX + wordsW <= w * 0.8f)
				{
					view.small = words(wordsX, headY, wordsW, wordH, ALIGN_LEFT);
					view.small->setText(head);
					view.small->setColor(0xFFFFFFFF);
				}
			}

			// at the bottom: the name; if it does not fit, it moves
			view.label = words(0, 0, 10, wordH, ALIGN_LEFT);
			view.label->setText(view.name);
			float textWidth = view.label->getFont()->sizeText(view.name).x();
			view.label->setSize(textWidth + 4, wordH);

			if (view.cover)
			{
				// the picture covers the tile: the component cuts what is outside by itself, with its corners
				view.icon->setMinSize(w - 2 * inset, h - 2 * inset);
				view.icon->setPosition(w / 2, h / 2);
			}
			else
			{
				float side = tile.kind == HomeLayout::Kind::RandomGame ? std::max(8.0f, std::min(w - 2 * pad, h - 2 * wordH - 4 * edge)) : std::max(8.0f, std::min(w, h) - 2 * inset); // (an icon that is a whole square fills the tile)
				view.icon->setMaxSize(side, side);
				view.icon->setPosition(w / 2, h / 2);

				if (image.empty())
				{
					view.initial = text(side * 0.5f, (w - side) / 2, (h - side) / 2, side, side, ALIGN_CENTER);
					view.initial->setText(view.name.empty() ? "?" : view.name.substr(0, 1));
				}
			}
		};

		// nothing to show (nothing running, nothing played yet): the generic icon and what it says
		auto idleTile = [&]()
		{
			view.idle = true;
			view.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
			view.icon->setImage(":/icons/retrobox-gamepad.svg");
			view.icon->setOrigin(0.5f, 0.5f);

			const float labelH = wordSize * 2.6f; // (two lines)
			float side = std::max(8.0f, std::min(w - 2 * pad, h - labelH - 2 * pad));
			view.icon->setMaxSize(side * 0.7f, side * 0.7f);
			view.icon->setPosition(w / 2, pad + side / 2);

			view.label = words(pad, h - labelH - pad * 0.75f, w - 2 * pad, labelH, ALIGN_CENTER);
			view.label->setLineSpacing(1.1f);
			view.label->setText(view.name);
		};

		switch (tile.kind)
		{
		case HomeLayout::Kind::Continue:
		{
			view.game = lastPlayedGame();
			view.name = view.game != nullptr ? view.game->getName() : Library::pending() ? _("Loading...") : _("NOTHING PLAYED YET");

			if (view.game == nullptr)
				idleTile();
			else
				cover(_("PLAY AGAIN"), ":/icons/history-line.svg", false);
			break;
		}

		case HomeLayout::Kind::Shortcut:
		{
			view.game = findGame(tile.system, tile.path);
			view.name = view.game ? view.game->getName() : Utils::FileSystem::getStem(tile.path);

			// (what a shortcut is goes at the foot of the screen, see refreshInfo, not over the tile)
			cover("", "", view.game != nullptr && AppsView::isApp(view.game));
			break;
		}

		case HomeLayout::Kind::RandomGame:
		{
			// the game Home suggested, resolved like a shortcut (the lists may have been made again since it was picked)
			view.game = mRandomKnown && !Library::pending() ? findGame(mRandomSystem, mRandomPath) : nullptr;
			view.name = view.game != nullptr ? view.game->getName()
					  : Library::pending() ? _("Loading...")
					  : mRandomKnown && !mRandomPath.empty() ? Utils::FileSystem::getStem(mRandomPath)
					  : _("NO GAMES TO SUGGEST");

			if (view.game == nullptr)
				idleTile();
			else
			{
				cover(_("RANDOM GAME"), ":/icons/dice-fill.svg", false);

				mMarqueeMs = 0;
			}
			break;
		}

		case HomeLayout::Kind::DigitalClock:
			view.big = text(std::min(h * 0.4f, w * 0.2f), 0, h * 0.1f, w, h * 0.5f, ALIGN_CENTER);
			view.small = words(0, h * 0.6f, w, h * 0.3f, ALIGN_CENTER);
			break;

		case HomeLayout::Kind::Date:
			view.big = text(std::min(h * 0.5f, w * 0.5f), 0, h * 0.08f, w, h * 0.6f, ALIGN_CENTER);
			view.small = words(0, h * 0.66f, w, h * 0.26f, ALIGN_CENTER);
			break;

		default:
			break;
		}
	}

	// the widgets of Android keep the picture they had: a tile that is made again does not go blank until the next one comes
	for (int i = 0; i < (int)mTiles.size(); i++)
		if (mTiles[i].kind == HomeLayout::Kind::AndroidWidget && mTileViews[i].widgetW == 0)
			restoreWidgetPicture(i);

	refreshClock();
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
	Renderer::Rect dock = dockRect();
	float pad = dock.h * 0.12f;

	// the room left of the dock
	float x = (float)viewport().x + mSize.y() * 0.01f;
	float w = std::max(10.0f, (float)dock.x - pad - x - mSize.x() * 0.02f);

	float nameH = std::max(14.0f, mSize.y() * 0.04f);
	float detailH = std::max(10.0f, mSize.y() * 0.026f);
	float top = dock.y + dock.h / 2.0f - (nameH + detailH) / 2.0f;

	mInfoName->setFont(Font::get((int)(nameH * 0.78f)));
	mInfoName->setHorizontalAlignment(ALIGN_LEFT);
	mInfoName->setVerticalAlignment(ALIGN_CENTER);
	mInfoName->setPosition(x, top);
	mInfoName->setSize(w, nameH);

	mInfoDetail->setFont(UiMetrics::uiFont(UiMetrics::TEXT_SMALL, FONT_PATH_CONDENSED));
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
		(mTiles[mTileSelected].kind == HomeLayout::Kind::Shortcut || mTiles[mTileSelected].kind == HomeLayout::Kind::Continue ||
			mTiles[mTileSelected].kind == HomeLayout::Kind::RandomGame))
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
	if (mInfoKey.empty() || mPaletteSlide > 0.0f) // (the colors take the whole row)
		return;

	const unsigned int color = statusTextColor(lightBackground());
	mInfoName->setColor(color);
	mInfoDetail->setColor(withAlpha(color, 0xB0));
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

	const unsigned int color = statusTextColor(lightBackground());
	Renderer::Rect bar = scrollbarRect();
	float thumb = std::max((float)bar.h * 3.0f, bar.w * visible / extent);
	float position = (mScroll / (extent - visible)) * (bar.w - thumb);

	Renderer::setMatrix(trans);
	drawPanel((float)bar.x, (float)bar.y, (float)bar.w, (float)bar.h, withAlpha(color, 0x28), bar.h / 2.0f);
	drawPanel(bar.x + position, (float)bar.y, thumb, (float)bar.h, withAlpha(color, mBarDrag ? 0xE0 : 0xB0), bar.h / 2.0f);
}

void HomeView::refreshClock()
{
	mNow = time(nullptr);
#ifdef _WIN32
	if (localtime_s(&mLocal, &mNow) != 0)
		return;
#else
	if (localtime_r(&mNow, &mLocal) == nullptr)
		return;
#endif
	const struct tm& local = mLocal;
	const bool clock12 = Settings::getInstance()->getBool("ClockMode12");
	bool anyClockEmpty = false;
	for (int i = 0; i < (int)mTiles.size() && i < (int)mTileViews.size(); i++)
	{
		if (mTiles[i].kind == HomeLayout::Kind::DigitalClock || mTiles[i].kind == HomeLayout::Kind::Date)
		{
			if ((mTileViews[i].big && mTileViews[i].big->getValue().empty()) ||
				(mTileViews[i].small && mTileViews[i].small->getValue().empty()))
			{
				anyClockEmpty = true;
				break;
			}
		}
	}
	const bool minuteChanged = anyClockEmpty || (local.tm_min != mLastClockMinute) || (local.tm_hour != 0 && mLastClockMinute < 0) || (clock12 != mLastClock12);
	const bool dayChanged = anyClockEmpty || (local.tm_yday != mLastClockDay) || (mLastClockDay < 0);
	if (!minuteChanged && !dayChanged)
		return;

	mLastClockMinute = local.tm_min;
	mLastClockDay = local.tm_yday;
	mLastClock12 = clock12;
	const auto theme = ThemeData::getMenuTheme();

	for (int i = 0; i < (int)mTiles.size() && i < (int)mTileViews.size(); i++)
	{
		TileView& view = mTileViews[i];

		if (mTiles[i].kind == HomeLayout::Kind::DigitalClock)
		{
			if (minuteChanged)
				view.big->setText(EsLocale::formatTime(clock12 ? "%I:%M %p" : "%H:%M", local));
			if (dayChanged)
				view.small->setText(Utils::String::toUpper(EsLocale::formatTime(mCells[i].w > 1 ? "%A %d %B" : "%a %d %b", local))); // (the whole words do not fit in one cell)
		}
		else if (mTiles[i].kind == HomeLayout::Kind::Date && dayChanged)
		{
			view.big->setText(EsLocale::formatTime("%d", local));
			view.small->setText(Utils::String::toUpper(EsLocale::formatTime("%a %b", local)));
		}
		else
			continue;

		view.big->setColor(theme->Text.color);
		view.small->setColor(theme->Text.color);
	}
}

void HomeView::onHide()
{
	GuiComponent::onHide();
	mHeld.release();
	mPointer.cancel();
	mBarDrag = false;
	mDockPressed = -1;
	if (mWidgetTouch >= 0)
	{
		sendWidgetTouch(mWidgetTouch, 3, mPointer.pressX, mPointer.pressY);
		mWidgetTouch = -1;
	}
	endEdit();
	if (mWindow->hasMouseCapture(this))
		mWindow->releaseMouseCapture();
}

// Coming back to Home costs nothing when nothing changed
void HomeView::onShow()
{
	GuiComponent::onShow();

	// (a direction that was held when Home went away has no release to end it)
	// (what has the cursor, the dock or a tile, stays as it was left)
	mHeld.release();

	// (the editing of the tiles is not kept for when Home comes back)
	mDockStyle = Settings::getInstance()->getString("DockStyle");
	mInstantTransition = sectionTransitionStyle() == "instant";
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

	// back on Home with nothing open: another game is suggested
	if (!GameSession::isActive())
		rollRandomGame(false);
}

void HomeView::activateDock(int index)
{
	Window* window = mWindow;

	switch (index)
	{
	case DOCK_NOW_PLAYING:
		if (GameSession::isActive()) // (it may have closed while the cursor stayed on it)
			ViewController::get()->goToTab(TAB_GAME);
		break;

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
			ViewController::get()->openMenu();
		break;

	case DOCK_POWER:
#ifdef __ANDROID__
		// The rebooter of Switchroot if it is installed; if not, the power menu of Android (it needs the accessibility
		// service of the power menu, that the user turns on in the settings of Android).
		if (AndroidBridge::run("android-rebooter") != 0 && AndroidBridge::run("android-power-dialog") != 0)
			GuiAndroidSetup::askForPowerMenu(window);
#else
		GuiMenu::openPowerMenu(window);
#endif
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
		// (the icon of what is open is the first one only while there is one)
		const int first = GameSession::isActive() ? 0 : 1;
		if (dx != 0)
			mDock = std::min(std::max(mDock + dx, first), (int)DOCK_COUNT - 1);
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
		{
			mDockFocus = true;
			mDock = std::min(std::max(mDock, GameSession::isActive() ? 0 : 1), (int)DOCK_COUNT - 1);
		}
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

// What the press on the tile of a game does: nothing of this view is used, as the games may have been read for it, which makes
// the views again
void HomeView::openTile(Window* window, const HomeLayout::Tile& tile)
{
	FileData* game = tile.kind == HomeLayout::Kind::Continue ? lastPlayedGame() : findGame(tile.system, tile.path);
	if (game == nullptr && tile.kind != HomeLayout::Kind::Continue)
		game = findGame(tile.system, pathOfFile(tile.system, Utils::FileSystem::getFileName(tile.path)));

	if (game == nullptr)
		window->displayNotificationMessage(tile.kind == HomeLayout::Kind::Continue ? _("NOTHING PLAYED YET")
										: tile.kind == HomeLayout::Kind::RandomGame ? (tile.path.empty() ? _("NO GAMES TO SUGGEST") : _("THIS GAME IS NOT AVAILABLE"))
										: _("THIS SHORTCUT IS NOT AVAILABLE"));
	else if (ViewController::pressShowsInfo() && !AppsView::isApp(game) && !GameSession::isRunningGame(game)) // (one that is open is gone back to)
		ViewController::get()->showGameInfo(game);
	else
	{
		Sound::navigation(Sound::Nav::Launch);
		ViewController::get()->launch(game);
	}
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

	if (mTiles[index].kind == HomeLayout::Kind::Shortcut || mTiles[index].kind == HomeLayout::Kind::Continue || mTiles[index].kind == HomeLayout::Kind::RandomGame)
	{
		// (what is there already, as the apps of Android, does not wait for the games)
		Window* window = mWindow;
		HomeLayout::Tile tile = mTiles[index];
		if (tile.kind == HomeLayout::Kind::RandomGame)
		{
			// (the game it goes to is the one Home suggested, not one of the tile)
			tile.system = mRandomSystem;
			tile.path = mRandomPath;
		}
		if (mTileViews[index].game != nullptr)
			openTile(window, tile);
		else
			Library::whenReady(window, [window, tile] { openTile(window, tile); });
	}
	else if (mTiles[index].kind == HomeLayout::Kind::AndroidWidget)
	{
		// (with the buttons: the middle of the widget)
		touchWidget(index, mCells[index].w * cellSize() / 2, mCells[index].h * cellSize() / 2);
	}
}

// The tiles changed (not saved yet): the cells, the views and the scroll follow
void HomeView::applyTiles()
{
	mCells = HomeLayout::place(mTiles);
	relayoutTiles(true);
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

	if ((tile.kind == HomeLayout::Kind::Continue || tile.kind == HomeLayout::Kind::RandomGame) && index < (int)mTileViews.size())
		return mTileViews[index].game;

	return nullptr;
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
	if (std::fabs(mScroll - mShownScroll) < 0.5f)
		mShownScroll = mScroll;
	else
		mShownScroll += (mScroll - mShownScroll) * (1.0f - std::exp(-(float)deltaTime / 70.0f));

	// (the tiles are new, or they are not the same ones: they are where they go)
	if (mTileAnim.size() != mCells.size())
	{
		mTileAnim.clear();
		for (const HomeLayout::Cell& place : mCells)
			mTileAnim.push_back({ (float)place.col, (float)place.row, (float)place.w, (float)place.h });

		return;
	}

	bool anyMoving = false;
	for (int i = 0; i < (int)mCells.size(); i++)
	{
		if (std::fabs((float)mCells[i].col - mTileAnim[i].col) >= 0.002f ||
			std::fabs((float)mCells[i].row - mTileAnim[i].row) >= 0.002f ||
			std::fabs((float)mCells[i].w - mTileAnim[i].w) >= 0.002f ||
			std::fabs((float)mCells[i].h - mTileAnim[i].h) >= 0.002f)
		{
			anyMoving = true;
			break;
		}
	}
	if (!anyMoving)
		return;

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

	const float grow = mInstantTransition ? 1.0f : deltaTime / 140.0f;
	mPulseTime += deltaTime * 0.001f;
	for (int i = 0; i < DOCK_COUNT; i++)
	{
		mDockLight[i] = buttonLight(mDockLight[i], i == mDockPressed, i == mDockHover, deltaTime);
		mDockRise[i] = std::min(1.0f, std::max(0.0f, mDockRise[i] + (dockSelected(i) ? grow : -grow)));
	}

	// a direction that is held: it goes on after a moment (and stops if something else took the input)
	mHeld.update(deltaTime, mWindow->peekGui() == ViewController::get(), [this](int dx, int dy) { stepDirection(dx, dy); });

	// what changed while Home was in front but a menu or a scrape was above it
	if (mWindow->peekGui() == ViewController::get() && ViewController::get()->getTab() == TAB_HOME)
		applyStale(); // (it does nothing when nothing changed)

	// holding A edits the tile, or asks what to put in the empty cell
	if (mOKButton.isLongPressed(deltaTime) && mTileMode == TileMode::None && !mDockFocus)
	{
		if (mTileSelected < 0)
			openFreeCellMenu();
		else
			editTile(mTileSelected);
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
			freeCellAt(mPointer.pressX, mPointer.pressY); // (the cursor goes there)
			beginEdit();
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
	if (mLight != lightBackground())
	{
		mLight = lightBackground();
		ViewController::get()->updateHelpPrompts();
	}

	mMarqueeMs += deltaTime;

	mClockElapsed += deltaTime;
	if (mClockElapsed >= 1000)
	{
		mClockElapsed = 0;
		refreshClock();
	}

}

