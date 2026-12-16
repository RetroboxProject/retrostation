#include "views/HomeView.h"

#include "guis/GuiSettings.h"
#include "components/OptionListComponent.h"
#include "views/ViewController.h"
#include "views/MainTabs.h"
#include "views/SystemView.h"
#include "views/GalleryView.h"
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
#include "SystemData.h"
#include "Settings.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"

#include <algorithm>
#include <cmath>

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
static const int HOLD_REPEAT_DELAY = 380;
static const int HOLD_REPEAT_RATE = 85;

const std::vector<std::string>& HomeView::appSystems()
{
	static const std::vector<std::string> systems = { "apps", "webapps", "linuxapps" };
	return systems;
}

static std::string categoryLabel(bool dashboard, int category)
{
	if (dashboard)
		return _("TILES");

	switch (category)
	{
	case 1: return _("APPS");
	case 2: return _("WEB APPS");
	case 3: return _("LINUX APPS");
	default: return _("ALL");
	}
}

HomeView::HomeView(Window* window)
	: GuiComponent(window), mSection(0), mSelected(0), mList(Settings::getInstance()->getBool("HomeAppsList")),
	mTileSelected(0), mOKButton("OK"), mRunning(nullptr), mDockFocus(false), mDock(0), mLastDrawer(1), mScroll(0), mClockElapsed(0), mNow(time(nullptr)),
	mPressed(false), mDragging(false), mPressX(0), mPressY(0), mPressScroll(0)
{
	// before setSize(): the layout it triggers needs them
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("NO APPS"));
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);

	mEditHint = std::unique_ptr<TextComponent>(new TextComponent(window));

	mTitle = std::unique_ptr<TextComponent>(new TextComponent(window));
	mTitle->setText(_("HOME"));
	mInfoName = std::unique_ptr<TextComponent>(new TextComponent(window));
	mInfoDetail = std::unique_ptr<TextComponent>(new TextComponent(window));

	for (int i = 0; i < DOCK_COUNT; i++)
		mDockIcon[i] = std::unique_ptr<ImageComponent>(new ImageComponent(window));

	mWallpaper = std::unique_ptr<WallpaperView>(new WallpaperView(window));

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	reload();
}

// ---------------------------------------------------------------------------------------------
// geometry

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
	return std::max(40.0f, mSize.y() * 0.075f);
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
	Renderer::Rect dock = dockRect();
	if (x < dock.x || x >= dock.x + dock.w || y < dock.y || y >= dock.y + dock.h)
		return -1;

	return std::min(DOCK_COUNT - 1, (x - dock.x) * DOCK_COUNT / dock.w);
}

float HomeView::cellSize() const
{
	return (float)viewport().h / (float)HomeLayout::ROWS;
}

int HomeView::columns() const
{
	if (mList)
		return 1;

	float wanted = std::max(140.0f, mSize.y() * 0.24f);
	return std::max(1, (int)(viewport().w / wanted));
}

Vector2f HomeView::drawerCell() const
{
	if (mList)
		return Vector2f((float)viewport().w, std::max(48.0f, mSize.y() * 0.09f));

	float w = (float)viewport().w / (float)columns();
	return Vector2f(w, w * 0.95f);
}

// The size of what scrolls: the height of the drawer, the width of the dashboard
float HomeView::contentExtent() const
{
	if (inDashboard())
		return std::max(HomeLayout::columnCount(mCells), mTileSelected < 0 ? mCursorCol + 1 : 0) * cellSize();

	int cols = columns();
	int rows = ((int)mItems.size() + cols - 1) / cols;
	return rows * drawerCell().y();
}

void HomeView::clampScroll()
{
	float visible = inDashboard() ? (float)viewport().w : (float)viewport().h;
	mScroll = std::min(std::max(mScroll, 0.0f), std::max(0.0f, contentExtent() - visible));
}

// ---------------------------------------------------------------------------------------------
// loading

FileData* HomeView::findGame(const std::string& systemName, const std::string& path)
{
	SystemData* system = SystemData::getSystem(systemName);
	if (system == nullptr)
		return nullptr;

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
	std::string selectedPath = (mSelected >= 0 && mSelected < (int)mItems.size()) ? mItems[mSelected]->game->getPath() : "";

	mItems.clear();
	mAllItems.clear();

	for (const std::string& name : appSystems())
	{
		SystemData* system = SystemData::getSystem(name);
		if (system == nullptr)
			continue;

		for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME, true))
		{
			Item item;
			item.game = game;
			item.name = game->getName();

			// by the system, and the .webapp files of any of them are web apps
			if (name == "linuxapps")
				item.category = Category::Linux;
			else if (name == "webapps" || Utils::String::toLower(Utils::FileSystem::getExtension(game->getPath())) == ".webapp")
				item.category = Category::Web;
			else
				item.category = Category::Apps;

			mAllItems.push_back(std::move(item));
		}
	}

	std::sort(mAllItems.begin(), mAllItems.end(), [](const Item& a, const Item& b)
	{
		return Utils::String::toLower(a.name) < Utils::String::toLower(b.name);
	});

	reloadTiles();
	buildSections();
	relayout();

	for (int i = 0; i < (int)mItems.size(); i++)
		if (mItems[i]->game->getPath() == selectedPath)
			mSelected = i;
}

// The row on the top: the dashboard, then the categories that have apps ("all" only if there is more than one)
void HomeView::buildSections()
{
	std::string current = (mSection >= 0 && mSection < (int)mSections.size()) ? mSections[mSection].label : "";

	bool present[4] = { false, false, false, false };
	int categories = 0;
	for (const Item& item : mAllItems)
		if (!present[(int)item.category])
		{
			present[(int)item.category] = true;
			categories++;
		}

	mSections.clear();

	auto add = [this](bool dashboard, Category category)
	{
		Section section;
		section.dashboard = dashboard;
		section.category = category;
		section.label = categoryLabel(dashboard, (int)category);
		section.text = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		section.x = 0;
		section.w = 0;
		mSections.push_back(std::move(section));
	};

	add(true, Category::All);

	if (categories != 1)
		add(false, Category::All);

	for (int c = 1; c <= 3; c++)
		if (present[c])
			add(false, (Category)c);

	mSection = 0;
	for (int i = 0; i < (int)mSections.size(); i++)
		if (mSections[i].label == current)
			mSection = i;

	// the items of the category shown
	mItems.clear();
	if (!mSections[mSection].dashboard)
		for (Item& item : mAllItems)
			if (mSections[mSection].category == Category::All || mSections[mSection].category == item.category)
				mItems.push_back(&item);

	mSelected = std::min(mSelected, std::max(0, (int)mItems.size() - 1));
}

void HomeView::selectSection(int index)
{
	if (index < 0 || index >= (int)mSections.size() || index == mSection)
		return;

	const bool wasDashboard = mSections[mSection].dashboard;
	const bool toDashboard = mSections[index].dashboard;

	mSection = index;
	mDockFocus = false;

	if (!toDashboard)
		mLastDrawer = index;

	// the dashboard and the drawer have their own scroll; the one that goes out stays as it is while it does
	// (what it showed does not go empty or back to the top before it is gone)
	if (wasDashboard != toDashboard)
	{
		float own = mShownScroll;
		mScroll = toDashboard ? mHiddenScroll : 0;
		mShownScroll = mScroll;
		mHiddenScroll = own;
	}
	else
		mScroll = mShownScroll = 0;

	if (!toDashboard)
	{
		mSelected = 0;
		mItems.clear();
		for (Item& item : mAllItems)
			if (mSections[mSection].category == Category::All || mSections[mSection].category == item.category)
				mItems.push_back(&item);
	}

	relayout();
	updateHelpPrompts();
}

// Builds the texts, icons and positions for the current size
void HomeView::relayout()
{
	auto theme = ThemeData::getMenuTheme();

	// the row of sections
	float x = (float)viewport().x;
	float pad = chipHeight() * 0.45f;
	float y = mainTopInset();
	for (Section& section : mSections)
	{
		// the dashboard has no chip: the dock takes the way to the drawer
		if (section.dashboard)
		{
			section.x = x;
			section.w = 0;
			continue;
		}

		section.text->setFont(theme->Text.font);
		section.text->setText(section.label);
		section.text->setHorizontalAlignment(ALIGN_CENTER);
		section.text->setVerticalAlignment(ALIGN_CENTER);

		section.x = x;
		section.w = theme->Text.font->sizeText(section.label).x() + 2 * pad;
		section.text->setPosition(section.x, y);
		section.text->setSize(section.w, chipHeight());
		x += section.w + pad * 0.3f;
	}

	mEditHint->setFont(theme->TextSmall.font);
	mEditHint->setHorizontalAlignment(ALIGN_RIGHT);
	mEditHint->setVerticalAlignment(ALIGN_CENTER);
	mEditHint->setPosition((float)viewport().x, y);
	mEditHint->setSize((float)viewport().w, chipHeight());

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

	relayoutDrawer();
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
	float side = dock.h * 0.46f;

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		std::string path = theme->getMenuIcon(themeNames[i]);
		mDockIcon[i]->setImage(path.empty() ? defaults[i] : path);
		mDockIcon[i]->setMaxSize(side, side);
		mDockIcon[i]->setOrigin(0.5f, 0.5f);
		mDockIcon[i]->setPosition(dock.x + (i + 0.5f) * cell, dock.y + dock.h / 2.0f);
	}
}

// An app, not a game: it is in one of the systems of the apps
static bool isAppFile(FileData* file)
{
	for (const std::string& name : HomeView::appSystems())
		if (file->getSystemName() == name)
			return true;

	return false;
}

static std::string iconOf(FileData* game)
{
	std::string image = game->getThumbnailPath();
	if (image.empty())
		image = game->getImagePath();
	if (image.empty())
		image = game->getMarqueePath();
	return image;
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
		return iconOf(game);

	return !game->getImagePath().empty() ? game->getImagePath() : iconOf(game);
}

void HomeView::relayoutDrawer()
{
	auto theme = ThemeData::getMenuTheme();
	Vector2f cell = drawerCell();

	for (Item& item : mAllItems)
	{
		item.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		item.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		item.initial.reset();

		std::string image = iconOf(item.game);
		float pad = cell.y() * 0.08f;
		float side;

		if (mList)
		{
			side = cell.y() - 2 * pad;
			item.icon->setPosition(pad + side / 2, cell.y() / 2);

			item.label->setHorizontalAlignment(ALIGN_LEFT);
			item.label->setVerticalAlignment(ALIGN_CENTER);
			item.label->setPosition(pad * 3 + side, 0);
			item.label->setSize(cell.x() - side - pad * 4, cell.y());
		}
		else
		{
			float labelH = cell.y() * 0.2f;
			side = std::min(cell.x(), cell.y() - labelH) - 2 * pad;
			item.icon->setPosition(cell.x() / 2, pad + side / 2);

			item.label->setHorizontalAlignment(ALIGN_CENTER);
			item.label->setVerticalAlignment(ALIGN_CENTER);
			item.label->setPosition(pad, cell.y() - labelH);
			item.label->setSize(cell.x() - 2 * pad, labelH);
		}

		if (!image.empty())
			item.icon->setImage(image);
		item.icon->setMaxSize(side, side);
		item.icon->setOrigin(0.5f, 0.5f);

		item.label->setFont(theme->TextSmall.font);
		item.label->setText(item.name);

		if (image.empty())
		{
			item.initial = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
			item.initial->setFont(Font::get((int)(side * 0.5f), theme->Title.font->getPath()));
			item.initial->setText(item.name.empty() ? "?" : item.name.substr(0, 1));
			item.initial->setHorizontalAlignment(ALIGN_CENTER);
			item.initial->setVerticalAlignment(ALIGN_CENTER);
			item.initial->setPosition(mList ? pad : (cell.x() - side) / 2, pad);
			item.initial->setSize(side, side);
		}
	}
}

// The game played last (not an app): the one the continue tile goes on with
FileData* HomeView::lastPlayedGame() const
{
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

	return last;
}

void HomeView::relayoutTiles()
{
	mInfoKey = "?"; // (the views are rebuilt: what is shown about the tile is read again)
	auto theme = ThemeData::getMenuTheme();
	float cell = cellSize();

	mTileViews.clear();
	mTileViews.resize(mTiles.size());

	for (int i = 0; i < (int)mTiles.size(); i++)
	{
		const HomeLayout::Tile& tile = mTiles[i];
		TileView& view = mTileViews[i];
		const HomeLayout::Cell& place = mCells[i];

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
				float side = labels ? std::max(8.0f, std::min(w - 2 * pad, h - headH - titleH - 4 * edge)) : std::max(8.0f, std::min(w, h) - 2 * pad - 2 * inset);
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

			bool app = view.game != nullptr && isAppFile(view.game);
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
			bool app = running != nullptr && isAppFile(running);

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
	if (inDashboard() && !mDockFocus && mTileSelected >= 0 && mTileSelected < (int)mTiles.size() && mTileSelected < (int)mTileViews.size() &&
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
	if (isAppFile(game))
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
	if (!inDashboard() || contentExtent() <= (float)viewport().w)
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
	if (!inDashboard() && !mPaneAnimating)
		return;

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

	struct tm local = *localtime(&mNow);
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

// A cheap summary of where the apps come from, to tell whether they have to be loaded again
size_t HomeView::sourceStamp() const
{
	size_t stamp = SystemData::sSystemVector.size();
	for (const std::string& name : appSystems())
	{
		SystemData* system = SystemData::getSystem(name);
		if (system != nullptr && system->getRootFolder() != nullptr)
			stamp = stamp * 31 + system->getRootFolder()->getChildren().size() + 1;
	}

	return stamp;
}

// Coming back to Home costs nothing when nothing changed (the running game is followed by refreshRunning)
void HomeView::onShow()
{
	GuiComponent::onShow();

	// (a direction that was held when Home went away has no release to end it)
	// (what has the cursor, the dock or a tile, stays as it was left)
	mHeldDx = mHeldDy = 0;

	const size_t stamp = sourceStamp();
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

// The drawer, from the dock or from anywhere
void HomeView::openApps()
{
	mDockFocus = false;
	selectSection(std::min(std::max(mLastDrawer, 1), std::max(1, (int)mSections.size() - 1)));
}

void HomeView::activateDock(int index)
{
	Window* window = mWindow;

	switch (index)
	{
	case DOCK_APPS:
		openApps();
		break;

	case DOCK_LIBRARY:
		ViewController::get()->goToTab(TAB_LIBRARY);
		break;

	case DOCK_SCREENSHOTS:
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
	if (inDashboard())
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
	}
	else
	{
		if (mItems.empty())
			return;

		float cellH = drawerCell().y();
		float top = (mSelected / columns()) * cellH;

		if (top < mScroll)
			mScroll = top;
		else if (top + cellH > mScroll + viewport().h)
			mScroll = top + cellH - viewport().h;
	}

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

	bool dockAllowed = !(inDashboard() && mTileMode != TileMode::None);

	if (inDashboard())
	{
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
		return;
	}

	if (mItems.empty())
	{
		if (dy > 0)
			mDockFocus = true;
		return;
	}

	int cols = columns();
	int count = (int)mItems.size();
	int target = mSelected;

	if (dx != 0)
		target = std::min(std::max(mSelected + dx, 0), count - 1);
	else if (dy != 0)
	{
		target = mSelected + dy * cols;
		if (target < 0 || target >= count)
		{
			// the last row can be shorter: going down from above it lands on the last item
			if (dy > 0 && mSelected / cols < (count - 1) / cols)
				target = count - 1;
			else
			{
				target = mSelected;
				if (dy > 0)
					mDockFocus = true;
			}
		}
	}

	if (target != mSelected)
	{
		mSelected = target;
		ensureVisible();
	}
}

// ---------------------------------------------------------------------------------------------
// actions

void HomeView::launchGame(FileData* game)
{
	if (game != nullptr)
		ViewController::get()->launch(game);
	else
		mWindow->displayNotificationMessage(_("THIS SHORTCUT IS NOT AVAILABLE"));
}

void HomeView::activate(int index)
{
	if (inDashboard())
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
			if (game != nullptr && !isAppFile(game) && Settings::getInstance()->getBool("GameInfoOnPress"))
				openGameInfo(game);
			else
				launchGame(game);
		}
		else if (mTiles[index].kind == HomeLayout::Kind::NowPlaying && GameSession::isActive())
		{
			// a game: its view; an app: back to the app
			FileData* running = GameSession::runningGame();
			if (running != nullptr && isAppFile(running))
				GameSession::resume();
			else
				ViewController::get()->goToTab(TAB_GAME);
		}

		return;
	}

	if (index >= 0 && index < (int)mItems.size())
		launchGame(mItems[index]->game);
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
	relayoutTiles();
	refreshClock();
	clampScroll();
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

// Moving, resizing or choosing the picture of the selected tile: the changes show at once and are kept
// with A; B puts everything back
void HomeView::startTileMode(TileMode mode)
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	HomeLayout::fix(mTiles);
	mTilesBackup = mTiles;
	mTileSelectedBackup = mTileSelected;
	mTileMode = mode;
	mResizeFromStart = false;
	updateEditHint();
	ViewController::get()->updateHelpPrompts();
}

void HomeView::endTileMode(bool keep)
{
	if (mTileMode == TileMode::None)
		return;

	mTileMode = TileMode::None;

	if (keep)
		saveTiles();
	else
	{
		mTiles = mTilesBackup;
		mTileSelected = mTileSelectedBackup;
		applyTiles();
	}

	updateEditHint();
	ViewController::get()->updateHelpPrompts();
}

void HomeView::updateEditHint()
{
	switch (mTileMode)
	{
	case TileMode::Move:    mEditHint->setText(_("MOVING THE TILE")); break;
	case TileMode::Resize:  mEditHint->setText(mResizeFromStart ? _("RESIZING THE TILE: TOP LEFT CORNER") : _("RESIZING THE TILE: BOTTOM RIGHT CORNER")); break;
	default:                break;
	}
}

// One step in a direction: the cursor, or the tile that is being moved or resized
void HomeView::stepDirection(int dx, int dy)
{
	using HomeLayout::Direction;

	if (inDashboard() && mTileMode == TileMode::Move)
		moveSelectedTile(dx < 0 ? Direction::Left : dx > 0 ? Direction::Right : dy < 0 ? Direction::Up : Direction::Down);
	else if (inDashboard() && mTileMode == TileMode::Resize)
		resizeSelectedTile(dx, dy);
	else
		move(dx, dy);
}

// The input while a tile is being moved, resized or given a picture
bool HomeView::tileModeInput(InputConfig* config, Input input)
{
	using HomeLayout::Direction;

	if (config->isMappedTo(BUTTON_OK, input)) { endTileMode(true); return true; }
	if (config->isMappedTo(BUTTON_BACK, input)) { endTileMode(false); return true; }

	// the corner of the tile that the directions pull: L1 the top left one, R1 the bottom right one
	if (mTileMode == TileMode::Resize && (config->isMappedTo("pageup", input) || config->isMappedTo("pagedown", input)))
	{
		mResizeFromStart = config->isMappedTo("pageup", input);
		updateEditHint();
		return true;
	}

	// (the directions are in input(): they repeat)

	// nothing else gets through meanwhile
	return true;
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

// By the bottom right corner (the usual): right is wider, left narrower, down taller, up shorter. By the top left one:
// left is wider, right narrower, up taller, down shorter, and the tile keeps its bottom right corner where it is.
// Nothing moves that is not the tile: no growing over another tile, or out of the grid
void HomeView::resizeSelectedTile(int dw, int dh)
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const HomeLayout::Tile before = mTiles[mTileSelected];
	HomeLayout::Tile& tile = mTiles[mTileSelected];

	// how much each side grows
	const int growW = mResizeFromStart ? -dw : dw;
	const int growH = mResizeFromStart ? -dh : dh;

	tile.w += growW;
	tile.h += growH;
	HomeLayout::clampSize(tile);

	bool valid = tile.w == before.w + growW && tile.h == before.h + growH;

	if (valid && mResizeFromStart)
	{
		tile.col -= growW;
		tile.row -= growH;
		valid = tile.col >= 0 && tile.row >= 0;
	}

	// the now playing tile keeps a shape between 1:2 and 2:1
	if (valid && tile.kind == HomeLayout::Kind::NowPlaying && !HomeLayout::validShape(tile))
		valid = false;

	if (valid)
	{
		std::vector<HomeLayout::Cell> cells = HomeLayout::place(mTiles);
		for (size_t i = 0; i < mTiles.size() && valid; i++)
			if (cells[i].col != mTiles[i].col || cells[i].row != mTiles[i].row)
				valid = false;
	}

	if (!valid)
	{
		tile = before;
		return;
	}

	applyTiles();
}

// One cell in that direction, if there is room (or a tile that can take the place it leaves)
void HomeView::moveSelectedTile(HomeLayout::Direction direction)
{
	int dcol = direction == HomeLayout::Direction::Left ? -1 : direction == HomeLayout::Direction::Right ? 1 : 0;
	int drow = direction == HomeLayout::Direction::Up ? -1 : direction == HomeLayout::Direction::Down ? 1 : 0;

	if (HomeLayout::move(mTiles, mTileSelected, dcol, drow))
		applyTiles();
}

// The picture of the tile: a preview of each one the game has (the usual one, those of its media, those scraped
// from SteamGridDB before) and a last option that scrapes another
void HomeView::openArtworkPicker()
{
	FileData* game = gameOfTile(mTileSelected);
	if (game == nullptr || mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const HomeLayout::Tile tile = mTiles[mTileSelected];
	const bool app = isAppFile(game);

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

	window->displayNotificationMessage(_("PINNED TO HOME"));
}

// The menu of the Select button
void HomeView::openMenu()
{
	auto s = new GuiSettings(mWindow, _("HOME"), "", nullptr, true);

	if (inDashboard())
	{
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
	}
	else
	{
		if (!mItems.empty())
			s->addEntry(_("PIN TO HOME"), false, [this, s]
			{
				HomeView* self = this;
				Window* window = mWindow;
				s->close();
				if (self->mSelected >= 0 && self->mSelected < (int)self->mItems.size())
					pinShortcut(window, self->mItems[self->mSelected]->game);
			});

		// the options of the highlighted app and of what runs it, as those of a game and its system
		if (!mItems.empty() && mSelected >= 0 && mSelected < (int)mItems.size() && ApiSystem::getInstance()->isScriptingSupported(ApiSystem::GAMESETTINGS))
		{
			FileData* app = mItems[mSelected]->game->getSourceFileData();
			SystemData* runner = app->getSystem();
			if (runner->hasFeatures() || runner->hasEmulatorSelection())
			{
				s->addGroup(_("OPTIONS"));
				s->addEntry(_("APP OPTIONS"), true, [this, app] { GuiMenu::popGameConfigurationGui(mWindow, app); });
				s->addEntry(_("RUNNER OPTIONS"), true, [this, runner] { GuiMenu::popSystemConfigurationGui(mWindow, runner); });
			}
		}

		// the categories of the drawer
		if (mSections.size() > 2)
		{
			auto category = std::make_shared<OptionListComponent<int>>(mWindow, _("CATEGORY"), false);
			for (int i = 1; i < (int)mSections.size(); i++)
				category->add(mSections[i].label, i, i == mSection);

			s->addWithLabel(_("CATEGORY"), category);
			s->addSaveFunc([this, category]
			{
				if (category->getSelected() != mSection)
					selectSection(category->getSelected());
			});
		}

		s->addEntry(mList ? _("SHOW AS GRID") : _("SHOW AS LIST"), false, [this, s]
		{
			HomeView* self = this;
			s->close();
			self->mList = !self->mList;
			Settings::getInstance()->setBool("HomeAppsList", self->mList);
			Settings::getInstance()->saveFile();
			self->mScroll = self->mShownScroll = 0;
			self->relayout();
		});
	}

	// the wallpaper is the same in the dashboard and in the apps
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

	s->addOptionList(_("BACKGROUND"), {
		{ _("DEFAULT"), "default" },
		{ _("A FIXED WALLPAPER"), "fixed" },
		{ _("CYCLE AT RANDOM"), "random" },
		{ _("CYCLE IN ORDER"), "alphabetical" } }, "WallpaperMode", true);

	// the color of the default background: the one of the menu, or one of the colors of imago
	std::vector<std::pair<std::string, std::string>> colors;
	colors.push_back(std::make_pair(_("MENU COLOR"), std::string("menu")));
	int colorCount = 0;
	const ImagoColor* palette = imagoColors(colorCount);
	for (int i = 0; i < colorCount; i++)
		colors.push_back(std::make_pair(_(palette[i].label), std::string(palette[i].id)));
	s->addOptionList(_("DEFAULT BACKGROUND COLOR"), colors, "WallpaperColor", true);

	// the shapes over it
	std::vector<std::pair<std::string, std::string>> patterns;
	for (const WallpaperPatterns::Pattern& pattern : WallpaperPatterns::all())
		patterns.push_back(std::make_pair(_(pattern.label), std::string(pattern.id)));
	s->addOptionList(_("DEFAULT BACKGROUND PATTERN"), patterns, "WallpaperPattern", true);

	s->addEntry(_("CHOOSE THE WALLPAPER"), true, [this] { openWallpaperPicker(); });

	std::vector<std::pair<std::string, std::string>> fades;
	for (int ms : WallpaperView::fadeSteps())
		fades.push_back(std::make_pair(WallpaperView::fadeLabel(ms), std::to_string(ms)));
	s->addOptionList(_("FADE BETWEEN WALLPAPERS"), fades, "WallpaperFade", true);

	std::vector<std::pair<std::string, std::string>> times;
	for (int seconds : WallpaperView::intervalSteps())
		times.push_back(std::make_pair(WallpaperView::intervalLabel(seconds), std::to_string(seconds)));
	s->addOptionList(_("TIME EACH WALLPAPER STAYS"), times, "WallpaperInterval", true);

	s->addSwitch(_("KEN BURNS EFFECT (WHEN CYCLING)"), "WallpaperKenBurns", true);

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
		if (WallpaperView::mode() == WallpaperView::Mode::Default)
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
			HomeView* self = this;
			HomeLayout::Tile tile;
			tile.kind = kind;
			tile.w = w;
			tile.h = h;
			s->close();
			if (parent != nullptr)
				parent->close(); // (the menu under the picker: it is still there)
			self->addTile(tile);
		});
	};

	add(_("DIGITAL CLOCK"), HomeLayout::Kind::DigitalClock, 3, 1);
	add(_("ANALOG CLOCK"), HomeLayout::Kind::AnalogClock, 2, 2);
	add(_("DATE"), HomeLayout::Kind::Date, 1, 1);
	add(_("CONTINUE PLAYING"), HomeLayout::Kind::Continue, 2, 2);

	mWindow->pushGui(s);
}

void HomeView::openShortcutPicker(GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("ADD APP SHORTCUT"));

	for (Item& item : mAllItems)
	{
		FileData* game = item.game;
		s->addEntry(item.name, false, [this, s, parent, game]
		{
			HomeView* self = this;
			HomeLayout::Tile tile;
			tile.kind = HomeLayout::Kind::Shortcut;
			tile.system = game->getSystemName();
			tile.path = game->getPath();
			s->close();
			if (parent != nullptr)
				parent->close();
			self->addTile(tile);
		});
	}

	if (mAllItems.empty())
		s->addEntry(_("NO APPS"), false, [s] { s->close(); });

	mWindow->pushGui(s);
}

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

	if (game != nullptr && (kind == HomeLayout::Kind::Shortcut || kind == HomeLayout::Kind::Continue) && !isAppFile(game) && ViewController::get()->tabsEnabled())
		menu->addEntry(_("INFO"), [this, game] { openGameInfo(game); });

	menu->addEntry(_("MOVE"), [this] { startTileMode(TileMode::Move); });
	menu->addEntry(_("RESIZE"), [this] { startTileMode(TileMode::Resize); });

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
	// A is short (launch, or the info) or long (the menu of the tile, from update())
	if (mTileMode == TileMode::None && mOKButton.isShortPressed(config, input))
	{
		if (mDockFocus)
			activateDock(mDock);
		else
			activate(inDashboard() ? mTileSelected : mSelected);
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
			mHeldDx = mHeldDy = 0;

		return false;
	}

	if (dx != 0 || dy != 0)
	{
		mHeldDx = dx;
		mHeldDy = dy;
		mHeldMs = -HOLD_REPEAT_DELAY;
		stepDirection(dx, dy);
		return true;
	}

	// anything else that is pressed ends the repeat
	mHeldDx = mHeldDy = 0;

	if (mTileMode != TileMode::None)
		return tileModeInput(config, input);

	if (config->isMappedTo(BUTTON_OK, input))
		return true;

	if (mDockFocus)
	{
		if (config->isMappedTo(BUTTON_BACK, input) && mDockFocus)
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

	if (config->isMappedTo("select", input))
	{
		openMenu();
		return true;
	}

	// the categories and the look of the drawer are in the options (Select), as in the game lists
	if (!inDashboard())
	{
		if (config->isMappedTo(BUTTON_BACK, input))
		{
			selectSection(0);
			return true;
		}
	}

	return false;
}

std::vector<HelpPrompt> HomeView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));

	if (inDashboard() && mTileMode != TileMode::None)
	{
		prompts.clear();
		prompts.push_back(HelpPrompt("up/down/left/right", mTileMode == TileMode::Move ? _("MOVE") : _("RESIZE")));
		if (mTileMode == TileMode::Resize)
		{
			prompts.push_back(HelpPrompt("l", _("TOP LEFT CORNER")));
			prompts.push_back(HelpPrompt("r", _("BOTTOM RIGHT CORNER")));
		}
		prompts.push_back(HelpPrompt(BUTTON_OK, _("CONFIRM")));
		prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
		return prompts;
	}
	else
	{
		const bool freeCell = inDashboard() && !mDockFocus && mTileSelected < 0;
		prompts.push_back(HelpPrompt(BUTTON_OK, mDockFocus ? _("SELECT") : freeCell ? _("ADD") : (Settings::getInstance()->getBool("GameInfoOnPress") && inDashboard() ? _("INFO") : _("LAUNCH"))));
		if (inDashboard() && !mDockFocus && !freeCell)
			prompts.push_back(HelpPrompt(BUTTON_OK, _("TILE OPTIONS (HOLD)")));
		if (!inDashboard())
		{
			prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
		}
	}

	prompts.push_back(HelpPrompt("select", _("OPTIONS")));
	return prompts;
}

// The scroll and the tiles go after where they have to be: an exponential approach, the same at any frame rate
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

	// a direction that is held: it goes on after a moment (and stops if something else took the input)
	if (mHeldDx != 0 || mHeldDy != 0)
	{
		if (mWindow->peekGui() != ViewController::get())
			mHeldDx = mHeldDy = 0;
		else
		{
			mHeldMs += deltaTime;
			while (mHeldMs >= HOLD_REPEAT_RATE && (mHeldDx != 0 || mHeldDy != 0))
			{
				mHeldMs -= HOLD_REPEAT_RATE;
				stepDirection(mHeldDx, mHeldDy);
			}
		}
	}

	// holding A over a tile opens its menu
	if (mOKButton.isLongPressed(deltaTime) && mTileMode == TileMode::None && inDashboard() && !mDockFocus)
	{
		openTileMenu();
		return;
	}

	// the same with a finger that stays on a tile
	if (mPressed && !mDragging && !mBarDrag && inDashboard() && mTileMode == TileMode::None)
	{
		mHoldMs += deltaTime;
		if (mHoldMs >= 500)
		{
			const int tile = tileAt(mPressX, mPressY);
			if (tile >= 0 || freeCellAt(mPressX, mPressY))
			{
				mDockFocus = false;
				if (tile >= 0)
					mTileSelected = tile;
				mPressed = false;
				mHoldMs = 0;
				mWindow->releaseMouseCapture();
				openTileMenu();
				return;
			}
		}
	}

	mWallpaper->update(deltaTime);
	mMarqueeMs += deltaTime;

	// the dashboard and the apps are two panes, one below the other
	if (inDashboard() != mPaneDashboard)
	{
		mPaneDashboard = inDashboard();
		mPaneStyle = sectionTransitionStyle();
		mPaneAnimating = mPaneStyle != "instant";
		mPaneProgress = 0;
	}

	if (mPaneAnimating)
	{
		mPaneProgress += deltaTime;
		float total = mPaneStyle == "slide" ? SECTION_SLIDE_TIME : SECTION_FADE_OUT + SECTION_FADE_WAIT + SECTION_FADE_IN;
		if (mPaneProgress >= total)
			mPaneAnimating = false;
	}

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

void HomeView::renderChips(const Transform4x4f& trans, bool dashboard)
{
	Renderer::setMatrix(trans);

	float y = mainTopInset();
	for (int i = 0; i < (int)mSections.size(); i++)
	{
		Section& section = mSections[i];
		bool selected = i == mSection;

		if (section.dashboard || dashboard)
			continue;

		// rendering a text leaves the matrix of the text behind
		Renderer::setMatrix(trans);
		drawPanel(section.x, y, section.w, chipHeight(), selected ? menuSelectionColor() : faint(0x14), chipHeight() * 0.3f);
		section.text->setColor(selected ? menuSelectionTextColor() : ThemeData::getMenuTheme()->Text.color);
		section.text->render(trans);
	}

	if (dashboard)
	{
		mTitle->setColor(ThemeData::getMenuTheme()->Text.color);
		mTitle->render(trans);
	}

	if (mTileMode != TileMode::None && dashboard)
	{
		mEditHint->setColor(ThemeData::getMenuTheme()->Text.color);
		mEditHint->render(trans);
	}
}

void HomeView::renderDrawer(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();

	if (mItems.empty())
	{
		mEmpty->render(trans);
		return;
	}

	Renderer::Rect view = viewport();
	Vector2f cell = drawerCell();
	int cols = columns();
	const float scroll = inDashboard() ? mHiddenScroll : mShownScroll; // (it is the one going out)

	Renderer::pushClipRect(Renderer::Rect(view.x + (int)trans.translation().x(), view.y + (int)trans.translation().y(), view.w, view.h));

	for (int i = 0; i < (int)mItems.size(); i++)
	{
		float x = view.x + (float)((i % cols)) * cell.x();
		float y = view.y + (float)(i / cols) * cell.y() - scroll;

		if (y + cell.y() < view.y || y > view.y + view.h)
			continue;

		Item& item = *mItems[i];

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);

		bool selected = i == mSelected && !mDockFocus;
		float inset = cell.y() * 0.04f;

		Renderer::drawRect(inset, inset, cell.x() - 2 * inset, cell.y() - 2 * inset, selected ? menuSelectionColor() : faint(0x10));

		item.label->setColor(selected ? menuSelectionTextColor() : theme->Text.color);

		if (item.initial)
		{
			// a plain square with the initial, where an icon would be
			Renderer::drawRect(item.initial->getPosition().x(), item.initial->getPosition().y(), item.initial->getSize().x(), item.initial->getSize().y(), faint(0x18));
			item.initial->setColor(selected ? menuSelectionTextColor() : theme->Text.color);
			item.initial->render(cellTrans);
		}
		else
			item.icon->render(cellTrans);

		item.label->render(cellTrans);
	}

	Renderer::popClipRect();
}

void HomeView::renderAnalogClock(const Transform4x4f& trans, float cx, float cy, float radius, unsigned int color)
{
	struct tm local = *localtime(&mNow);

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
	else
		view.icon->render(tileTrans);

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
static unsigned int widgetColor(HomeLayout::Kind kind)
{
	switch (kind)
	{
	case HomeLayout::Kind::NowPlaying: return 0x0C3C9AFF;
	case HomeLayout::Kind::DigitalClock:
	case HomeLayout::Kind::AnalogClock: return 0x4B36A8FF;
	case HomeLayout::Kind::Date: return 0xB0346FFF;
	case HomeLayout::Kind::Continue: return 0x0A8F82FF;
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
	const unsigned int widget = widgetColor(tile.kind);
	drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, widget != 0 ? widget : faint(lightScheme() ? 0x1C : 0x14), radius);

	unsigned int textColor = widget != 0 ? 0xFFFFFFFF : theme->Text.color;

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
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, 0x000000A0, radius);
	}

	// the cursor: an outline, in the color of the text, over the tile; while editing every tile is outlined, faintly
	if (marked || editing)
	{
		bool strong = marked || (editing && selected);
		Renderer::setMatrix(tileTrans);
		drawOutline(inset, inset, w - 2 * inset, h - 2 * inset, strong ? theme->Text.color : faint(0x60), uiLine(), radius);
	}
}

void HomeView::renderDashboard(const Transform4x4f& trans)
{
	Renderer::Rect view = viewport();
	float cell = cellSize();
	const float scroll = inDashboard() ? mShownScroll : mHiddenScroll; // (the other is the one going out)

	Renderer::pushClipRect(Renderer::Rect(view.x + (int)trans.translation().x(), view.y + (int)trans.translation().y(), view.w, view.h));

	for (int i = 0; i < (int)mTiles.size() && i < (int)mCells.size() && i < (int)mTileViews.size(); i++)
	{
		const HomeLayout::Cell& place = mCells[i];

		// where it is now, on its way to its place, and how much of its size it has (it is drawn whole, scaled)
		const TileAnim shown = i < (int)mTileAnim.size() ? mTileAnim[i] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
		float x = view.x + shown.col * cell - scroll;
		float y = view.y + shown.row * cell;
		float w = place.w * cell, h = place.h * cell;
		float scaleX = place.w > 0 ? shown.w / place.w : 1.0f, scaleY = place.h > 0 ? shown.h / place.h : 1.0f;

		if (x + w * std::max(1.0f, scaleX) < view.x || x > view.x + view.w)
			continue;

		renderTile(trans, i, x, y, w, h, scaleX, scaleY);
	}

	// the cursor on an empty cell: the same outline as on a tile, over a faint cell
	if (inDashboard() && mTileSelected < 0 && !mDockFocus && mTileMode == TileMode::None)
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

void HomeView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	// the wallpaper chosen for Home (by default, a composition of the colors of the menu)
	mWallpaper->render(trans);
	Renderer::setMatrix(trans);
	drawEdgeFades(mSize.x(), mSize.y());

	auto pane = [&](bool dashboard, const Transform4x4f& t)
	{
		renderChips(t, dashboard);

		if (dashboard)
			renderDashboard(t);
		else
		{
			mEmpty->setText(_("NO APPS"));
			renderDrawer(t);
		}
	};

	if (!mPaneAnimating)
		pane(inDashboard(), trans);
	else
	{
		// the apps are below the dashboard: going to them, the dashboard goes up and they come from
		// below; coming back, the other way round
		float t = std::min(1.0f, mPaneProgress / SECTION_SLIDE_TIME);
		float p = t * t * (3.0f - 2.0f * t);
		bool toApps = !inDashboard();

		if (mPaneStyle == "slide")
		{
			float H = mSize.y();
			float dir = toApps ? 1.0f : -1.0f;

			Transform4x4f out = trans;
			out.translate(Vector3f(0, -dir * p * H, 0));
			Transform4x4f in = trans;
			in.translate(Vector3f(0, dir * (1.0f - p) * H, 0));

			pane(toApps, out); // the one that goes out: the dashboard if going to the apps
			pane(!toApps, in);
		}
		else
		{
			// as the game lists fade: the one that goes out to dark, a wait, the one that comes in
			pane(mPaneProgress < SECTION_FADE_OUT ? toApps : !toApps, trans);
		}
	}

	renderScrollbar(trans);
	renderDock(trans);
	renderInfo(trans);

	if (mPaneAnimating && mPaneStyle != "slide")
	{
		unsigned int dark = 0x00000000 | (unsigned char)(sectionFadeOpacity(mPaneProgress) * 255);
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), dark, dark);
	}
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

	// the icons float over the wallpaper, each in a circle of its own with a soft shadow
	const float diameter = dock.h * 0.92f;

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		bool selected = mDockFocus && i == mDock;
		bool current = i == DOCK_APPS && !inDashboard();

		// the one under the cursor rises a little
		float d = selected ? diameter * 1.1f : diameter;
		float cx = dock.x + (i + 0.5f) * cell;
		float cy = dock.y + dock.h / 2.0f - (selected ? dock.h * 0.04f : 0.0f);
		float bx = cx - d / 2, by = cy - d / 2;

		Renderer::setMatrix(trans);
		drawShadow(bx, by, d, d, d / 2, d * 0.5f, selected ? 0.26f : 0.17f);
		drawPanel(bx, by, d, d, dockIconColor(i), d / 2);

		// the outline every cursor has; a fainter one on the section that is open
		if (selected)
			drawOutline(bx, by, d, d, 0xFFFFFFFF, uiLine(), d / 2);
		else if (current)
			drawOutline(bx, by, d, d, 0xFFFFFF99, uiLine(), d / 2);

		mDockIcon[i]->setPosition(cx, cy);
		mDockIcon[i]->setColorShift(0xFFFFFFFF);
		mDockIcon[i]->render(trans);
	}
}

// ---------------------------------------------------------------------------------------------
// touch and mouse

int HomeView::sectionAt(int x, int y) const
{
	if (inDashboard())
		return -1;

	float top = mainTopInset();
	if (y < top || y >= top + chipHeight())
		return -1;

	for (int i = 0; i < (int)mSections.size(); i++)
		if (x >= mSections[i].x && x < mSections[i].x + mSections[i].w)
			return i;

	return -1;
}

int HomeView::itemAt(int x, int y) const
{
	Renderer::Rect view = viewport();
	if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return -1;

	Vector2f cell = drawerCell();
	int cols = columns();
	int col = (int)((x - view.x) / cell.x());
	int row = (int)((y - view.y + mScroll) / cell.y());
	int index = row * cols + col;

	return (col < cols && index >= 0 && index < (int)mItems.size()) ? index : -1;
}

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

	if (pressed)
	{
		mPressed = true;
		mHoldMs = 0;
		mDragging = false;
		mPressX = x;
		mPressY = y;
		mPressScroll = mScroll;
		mBarDrag = scrollbarAt(x, y);
		if (mBarDrag)
		{
			mDragging = true;
			scrollbarTo(x);
		}
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPressed)
		return false;

	mWindow->releaseMouseCapture();
	mPressed = false;
	mBarDrag = false;

	if (!mDragging && mTileMode != TileMode::None)
		endTileMode(true);
	else if (!mDragging)
	{
		int section = sectionAt(x, y);
		int dock = dockAt(x, y);
		if (dock >= 0)
		{
			mDock = dock;
			activateDock(dock);
		}
		else if (section >= 0)
		{
			selectSection(section);
		}
		else if (inDashboard())
		{
			int tile = tileAt(x, y);
			if (tile >= 0)
			{
				mDockFocus = false;
				mTileSelected = tile;
				activate(tile);
			}
			else if (freeCellAt(x, y))
			{
				mDockFocus = false;
				activate(-1);
			}
		}
		else
		{
			int index = itemAt(x, y);
			if (index >= 0)
			{
				mSelected = index;
				activate(index);
			}
		}
	}

	mDragging = false;
	return true;
}

void HomeView::onMouseMove(int x, int y)
{
	if (!mPressed)
		return;

	if (mBarDrag)
	{
		scrollbarTo(x);
		return;
	}

	// the dashboard scrolls sideways, the drawer up and down; a press that travels is a scroll, not a tap
	float travelled = inDashboard() ? (float)(x - mPressX) : (float)(y - mPressY);

	if (!mDragging && std::fabs(travelled) > std::max(8.0f, mSize.y() * 0.015f))
		mDragging = true;

	if (mDragging)
	{
		mScroll = mPressScroll - travelled;
		clampScroll();
		mShownScroll = mScroll; // (it goes with the finger)
	}
}

bool HomeView::onMouseWheel(int delta)
{
	mScroll -= delta * (inDashboard() ? cellSize() : drawerCell().y()) * 0.5f;
	clampScroll();
	return true;
}
