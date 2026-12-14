#include "views/HomeView.h"

#include "guis/GuiSettings.h"
#include "views/ViewController.h"
#include "views/MainTabs.h"
#include "views/SystemView.h"
#include "GameSession.h"
#include "guis/GuiMenu.h"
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
	mTileSelected(0), mEdit(false), mRunning(nullptr), mHadGame(false), mDockFocus(false), mCardFocus(false), mDock(0), mLastDrawer(1), mScroll(0), mClockElapsed(0), mNow(time(nullptr)),
	mPressed(false), mDragging(false), mPressX(0), mPressY(0), mPressScroll(0)
{
	// before setSize(): the layout it triggers needs them
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("NO APPS"));
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);

	mEditHint = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEditHint->setText(_("EDITING TILES"));

	for (int i = 0; i < DOCK_COUNT; i++)
		mDockIcon[i] = std::unique_ptr<TextComponent>(new TextComponent(window));

	mCardLabel = std::unique_ptr<TextComponent>(new TextComponent(window));
	mCardName = std::unique_ptr<TextComponent>(new TextComponent(window));
	mCardHint = std::unique_ptr<TextComponent>(new TextComponent(window));
	mCardImage = std::unique_ptr<ImageComponent>(new ImageComponent(window));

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
	return Renderer::Rect((int)((mSize.x() - w) / 2), (int)(mSize.y() * 0.92f - h), (int)w, (int)h);
}

bool HomeView::hasCard() const
{
	return GameSession::isActive();
}

float HomeView::cardWidth() const
{
	return hasCard() ? cellSize() * 1.7f : 0.0f;
}

Renderer::Rect HomeView::cardRect() const
{
	Renderer::Rect view = viewport();
	return Renderer::Rect(view.x, view.y, (int)(cardWidth() - cellSize() * 0.06f), view.h);
}

// Where the tiles of the dashboard are: the card is fixed at the left, they scroll beside it
Renderer::Rect HomeView::tilesArea() const
{
	Renderer::Rect view = viewport();
	int card = (int)cardWidth();
	return Renderer::Rect(view.x + card, view.y, std::max(1, view.w - card), view.h);
}

int HomeView::dockAt(int x, int y) const
{
	Renderer::Rect dock = dockRect();
	if (x < dock.x || x >= dock.x + dock.w || y < dock.y || y >= dock.y + dock.h)
		return -1;

	return std::min(DOCK_COUNT - 1, (x - dock.x) * DOCK_COUNT / dock.w);
}

bool HomeView::cardAt(int x, int y) const
{
	if (!hasCard() || !inDashboard())
		return false;

	Renderer::Rect card = cardRect();
	return x >= card.x && x < card.x + card.w && y >= card.y && y < card.y + card.h;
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
		return HomeLayout::columnCount(mCells) * cellSize();

	int cols = columns();
	int rows = ((int)mItems.size() + cols - 1) / cols;
	return rows * drawerCell().y();
}

void HomeView::clampScroll()
{
	float visible = inDashboard() ? (float)tilesArea().w : (float)viewport().h;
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

void HomeView::reloadTiles()
{
	std::string saved = Settings::getInstance()->getString("HomeTiles");

	// nothing saved: the default layout; a layout emptied on purpose is saved as "-"
	mTiles = saved.empty() ? HomeLayout::defaults() : HomeLayout::parse(saved);
	mCells = HomeLayout::place(mTiles);
	mTileSelected = std::min(std::max(mTileSelected, 0), std::max(0, (int)mTiles.size() - 1));
}

void HomeView::saveTiles()
{
	std::string text = HomeLayout::serialize(mTiles);
	Settings::getInstance()->setString("HomeTiles", text.empty() ? "-" : text);
	Settings::getInstance()->saveFile();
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

	mSection = index;
	mScroll = 0;
	mSelected = 0;
	mDockFocus = false;
	mCardFocus = false;

	if (!mSections[index].dashboard)
		mLastDrawer = index;

	mItems.clear();
	if (!mSections[mSection].dashboard)
		for (Item& item : mAllItems)
			if (mSections[mSection].category == Category::All || mSections[mSection].category == item.category)
				mItems.push_back(&item);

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

	mEmpty->setFont(theme->Text.font);
	mEmpty->setColor(theme->Text.color);
	mEmpty->setPosition(0, mSize.y() * 0.45f);
	mEmpty->setSize(mSize.x(), mSize.y() * 0.1f);

	relayoutDrawer();
	relayoutTiles();
	relayoutCard();
	relayoutDock();
	refreshClock();

	clampScroll();
	ensureVisible();
}

void HomeView::relayoutDock()
{
	// the glyphs of the icon font of the app, in the color of the menu text
	static const char* glyphs[DOCK_COUNT] = { "\xef\x80\x89", "\xef\x84\x9b", "\xef\x83\x89", "\xef\x80\x91" };
	Renderer::Rect dock = dockRect();
	float cell = (float)dock.w / DOCK_COUNT;

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		mDockIcon[i]->setFont(Font::get((int)(dock.h * 0.5f), ":/fontawesome-webfont.ttf"));
		mDockIcon[i]->setText(glyphs[i]);
		mDockIcon[i]->setHorizontalAlignment(ALIGN_CENTER);
		mDockIcon[i]->setVerticalAlignment(ALIGN_CENTER);
		mDockIcon[i]->setPosition(dock.x + i * cell, (float)dock.y);
		mDockIcon[i]->setSize(cell, (float)dock.h);
	}
}

// The card is laid out from its own corner: a label, the cover, the name and what pressing does
void HomeView::relayoutCard()
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect card = cardRect();
	float pad = card.w * 0.07f;
	float labelH = card.h * 0.1f;
	float hintH = card.h * 0.12f;
	float nameH = card.h * 0.2f;
	float side = std::max(8.0f, std::min(card.w - 2 * pad, card.h - labelH - hintH - nameH - 2 * pad));

	mCardLabel->setFont(theme->TextSmall.font);
	mCardLabel->setText(_("NOW PLAYING"));
	mCardLabel->setHorizontalAlignment(ALIGN_CENTER);
	mCardLabel->setVerticalAlignment(ALIGN_CENTER);
	mCardLabel->setPosition(pad, pad * 0.5f);
	mCardLabel->setSize(card.w - 2 * pad, labelH);

	mCardImage->setOrigin(0.5f, 0.0f);
	mCardImage->setPosition(card.w / 2, pad * 0.5f + labelH);
	mCardImage->setMaxSize(side, side);

	mCardName->setFont(theme->Text.font);
	mCardName->setHorizontalAlignment(ALIGN_CENTER);
	mCardName->setVerticalAlignment(ALIGN_CENTER);
	mCardName->setPosition(pad, pad * 0.5f + labelH + side);
	mCardName->setSize(card.w - 2 * pad, nameH);

	mCardHint->setFont(theme->TextSmall.font);
	mCardHint->setText(_("OPEN"));
	mCardHint->setHorizontalAlignment(ALIGN_CENTER);
	mCardHint->setVerticalAlignment(ALIGN_CENTER);
	mCardHint->setPosition(pad, card.h - hintH - pad * 0.5f);
	mCardHint->setSize(card.w - 2 * pad, hintH);

	refreshRunning();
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

void HomeView::relayoutTiles()
{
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

		switch (tile.kind)
		{
		case HomeLayout::Kind::Shortcut:
		{
			view.game = findGame(tile.system, tile.path);
			view.name = view.game ? view.game->getName() : Utils::FileSystem::getStem(tile.path);

			float labelH = std::min(cell * 0.3f, h * 0.28f);
			float side = std::max(8.0f, std::min(w - 2 * pad, h - labelH - 2 * pad));

			view.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
			std::string image = view.game ? iconOf(view.game) : "";
			if (!image.empty())
				view.icon->setImage(image);
			view.icon->setMaxSize(side, side);
			view.icon->setOrigin(0.5f, 0.5f);
			view.icon->setPosition(w / 2, pad + side / 2);

			view.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
			view.label->setFont(theme->TextSmall.font);
			view.label->setText(view.name);
			view.label->setHorizontalAlignment(ALIGN_CENTER);
			view.label->setVerticalAlignment(ALIGN_CENTER);
			view.label->setPosition(pad, h - labelH);
			view.label->setSize(w - 2 * pad, labelH);

			if (image.empty())
			{
				view.initial = text(side * 0.5f, (w - side) / 2, pad, side, side, ALIGN_CENTER);
				view.initial->setFont(Font::get((int)std::max(8.0f, side * 0.5f), theme->Title.font->getPath()));
				view.initial->setText(view.name.empty() ? "?" : view.name.substr(0, 1));
			}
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

// What the card shows: the game that is open, and its cover
void HomeView::refreshRunning()
{
	mRunning = GameSession::runningGame();
	mCardName->setText(GameSession::runningGameName());

	std::string image = mRunning ? iconOf(mRunning) : "";
	mCardImage->setImage(image);

	Renderer::Rect card = cardRect();
	float pad = card.w * 0.07f;
	float side = std::max(8.0f, std::min(card.w - 2 * pad, card.h * 0.55f));
	mCardImage->setMaxSize(side, side);
}

void HomeView::onShow()
{
	GuiComponent::onShow();
	mDockFocus = false;
	mCardFocus = false;
	reload();
}

// The drawer, from the dock or from anywhere
void HomeView::openApps()
{
	mDockFocus = false;
	mCardFocus = false;
	mEdit = false;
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
		if (mTileSelected < 0 || mTileSelected >= (int)mCells.size())
			return;

		float cell = cellSize();
		float left = mCells[mTileSelected].col * cell;
		float right = left + mCells[mTileSelected].w * cell;

		if (left < mScroll)
			mScroll = left;
		else if (right > mScroll + tilesArea().w)
			mScroll = right - tilesArea().w;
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

	bool dockAllowed = !(inDashboard() && mEdit);

	if (inDashboard())
	{
		if (mCardFocus)
		{
			if (dy > 0 && dockAllowed)
			{
				mCardFocus = false;
				mDockFocus = true;
			}
			else if (dx > 0 && !mCells.empty())
				mCardFocus = false;
			return;
		}

		if (mCells.empty())
		{
			if (dy > 0 && dockAllowed)
				mDockFocus = true;
			return;
		}

		// the card is at the left of the tiles that are in the first column
		if (dx < 0 && hasCard() && !mEdit && mCells[mTileSelected].col == 0)
		{
			mCardFocus = true;
			return;
		}

		HomeLayout::Direction direction = dx < 0 ? HomeLayout::Direction::Left : dx > 0 ? HomeLayout::Direction::Right : dy < 0 ? HomeLayout::Direction::Up : HomeLayout::Direction::Down;
		int target = HomeLayout::navigate(mCells, mTileSelected, direction);
		if (target >= 0)
		{
			mTileSelected = target;
			ensureVisible();
		}
		else if (dy > 0 && dockAllowed)
			mDockFocus = true;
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
		if (index < 0 || index >= (int)mTiles.size())
			return;

		if (mEdit)
			openTileMenu();
		else if (mTiles[index].kind == HomeLayout::Kind::Shortcut)
			launchGame(mTileViews[index].game);

		return;
	}

	if (index >= 0 && index < (int)mItems.size())
		launchGame(mItems[index]->game);
}

void HomeView::setEditMode(bool edit)
{
	mEdit = edit;
	updateHelpPrompts();
}

void HomeView::addTile(const HomeLayout::Tile& tile)
{
	mTiles.push_back(tile);
	mTileSelected = (int)mTiles.size() - 1;
	mCells = HomeLayout::place(mTiles);
	saveTiles();
	relayoutTiles();
	refreshClock();
	ensureVisible();
}

void HomeView::removeSelectedTile()
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	mTiles.erase(mTiles.begin() + mTileSelected);
	mCells = HomeLayout::place(mTiles);
	mTileSelected = std::min(mTileSelected, std::max(0, (int)mTiles.size() - 1));
	saveTiles();
	relayoutTiles();
	refreshClock();
	clampScroll();
}

void HomeView::resizeSelectedTile(int dw, int dh)
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	HomeLayout::Tile& tile = mTiles[mTileSelected];
	tile.w += dw;
	tile.h += dh;

	// the height goes around: after the tallest, the shortest
	if (dh > 0 && tile.h > std::min(HomeLayout::MAX_SIZE, HomeLayout::ROWS))
		tile.h = 1;

	HomeLayout::clampSize(tile);
	mCells = HomeLayout::place(mTiles);
	saveTiles();
	relayoutTiles();
	refreshClock();
	clampScroll();
	ensureVisible();
}

void HomeView::moveSelectedTile(int delta)
{
	int target = mTileSelected + delta;
	if (mTileSelected < 0 || target < 0 || target >= (int)mTiles.size())
		return;

	std::swap(mTiles[mTileSelected], mTiles[target]);
	mTileSelected = target;
	mCells = HomeLayout::place(mTiles);
	saveTiles();
	relayoutTiles();
	refreshClock();
	ensureVisible();
}

void HomeView::pinShortcut(Window* window, FileData* game)
{
	std::string saved = Settings::getInstance()->getString("HomeTiles");
	std::vector<HomeLayout::Tile> tiles = saved.empty() ? HomeLayout::defaults() : HomeLayout::parse(saved);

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

	std::string text = HomeLayout::serialize(tiles);
	Settings::getInstance()->setString("HomeTiles", text);
	Settings::getInstance()->saveFile();

	window->displayNotificationMessage(_("PINNED TO HOME"));
}

// The menu of the Select button
void HomeView::openMenu()
{
	auto s = new GuiSettings(mWindow, _("HOME"));

	if (inDashboard())
	{
		s->addEntry(mEdit ? _("DONE EDITING TILES") : _("EDIT TILES"), false, [this, s]
		{
			HomeView* self = this;
			self->setEditMode(!self->mEdit);
			s->close();
		});

		// an entry that closes its menu does it last, and does not touch what the menu owned (the entry itself) after
		s->addEntry(_("ADD WIDGET"), true, [this, s]
		{
			HomeView* self = this;
			s->close();
			self->openWidgetPicker();
		});

		s->addEntry(_("ADD APP SHORTCUT"), true, [this, s]
		{
			HomeView* self = this;
			s->close();
			self->openShortcutPicker();
		});

		s->addEntry(_("RESET TILES"), false, [this, s]
		{
			HomeView* self = this;
			Settings::getInstance()->setString("HomeTiles", "");
			Settings::getInstance()->saveFile();
			s->close();
			self->mTileSelected = 0;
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

		s->addEntry(mList ? _("SHOW AS GRID") : _("SHOW AS LIST"), false, [this, s]
		{
			HomeView* self = this;
			s->close();
			self->mList = !self->mList;
			Settings::getInstance()->setBool("HomeAppsList", self->mList);
			Settings::getInstance()->saveFile();
			self->mScroll = 0;
			self->relayout();
		});
	}

	mWindow->pushGui(s);
}

void HomeView::openWidgetPicker()
{
	auto s = new GuiSettings(mWindow, _("ADD WIDGET"));

	auto add = [this, s](const std::string& label, HomeLayout::Kind kind, int w, int h)
	{
		s->addEntry(label, false, [this, s, kind, w, h]
		{
			HomeView* self = this;
			HomeLayout::Tile tile;
			tile.kind = kind;
			tile.w = w;
			tile.h = h;
			s->close();
			self->addTile(tile);
		});
	};

	add(_("DIGITAL CLOCK"), HomeLayout::Kind::DigitalClock, 3, 1);
	add(_("ANALOG CLOCK"), HomeLayout::Kind::AnalogClock, 2, 2);
	add(_("DATE"), HomeLayout::Kind::Date, 1, 1);

	mWindow->pushGui(s);
}

void HomeView::openShortcutPicker()
{
	auto s = new GuiSettings(mWindow, _("ADD APP SHORTCUT"));

	for (Item& item : mAllItems)
	{
		FileData* game = item.game;
		s->addEntry(item.name, false, [this, s, game]
		{
			HomeView* self = this;
			HomeLayout::Tile tile;
			tile.kind = HomeLayout::Kind::Shortcut;
			tile.system = game->getSystemName();
			tile.path = game->getPath();
			s->close();
			self->addTile(tile);
		});
	}

	if (mAllItems.empty())
		s->addEntry(_("NO APPS"), false, [s] { s->close(); });

	mWindow->pushGui(s);
}

// What can be done to the selected tile in edit mode
void HomeView::openTileMenu()
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	auto s = new GuiSettings(mWindow, _("TILE"));

	auto add = [this, s](const std::string& label, const std::function<void()>& action)
	{
		s->addEntry(label, false, [s, action]
		{
			// the entry (and so `action`) dies with the menu: what runs afterwards is a copy
			std::function<void()> run = action;
			s->close();
			run();
		});
	};

	add(_("WIDER"), [this] { resizeSelectedTile(1, 0); });
	add(_("NARROWER"), [this] { resizeSelectedTile(-1, 0); });
	add(_("TALLER"), [this] { resizeSelectedTile(0, 1); });
	add(_("SHORTER"), [this] { resizeSelectedTile(0, -1); });
	add(_("MOVE EARLIER"), [this] { moveSelectedTile(-1); });
	add(_("MOVE LATER"), [this] { moveSelectedTile(1); });
	add(_("REMOVE"), [this] { removeSelectedTile(); });

	mWindow->pushGui(s);
}

// ---------------------------------------------------------------------------------------------
// input

bool HomeView::input(InputConfig* config, Input input)
{
	if (input.value == 0)
		return false;

	if (config->isMappedLike("up", input)) { move(0, -1); return true; }
	if (config->isMappedLike("down", input)) { move(0, 1); return true; }
	if (config->isMappedLike("left", input)) { move(-1, 0); return true; }
	if (config->isMappedLike("right", input)) { move(1, 0); return true; }

	if (config->isMappedTo(BUTTON_OK, input))
	{
		if (mDockFocus)
			activateDock(mDock);
		else if (mCardFocus && !mEdit)
			ViewController::get()->goToTab(TAB_GAME);
		else
			activate(inDashboard() ? mTileSelected : mSelected);
		return true;
	}

	if (mDockFocus || (mCardFocus && !mEdit))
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

	if (inDashboard() && mEdit)
	{
		// the shoulders and the face buttons edit the tile instead of changing the section
		if (config->isMappedTo("pageup", input)) { resizeSelectedTile(-1, 0); return true; }
		if (config->isMappedTo("pagedown", input)) { resizeSelectedTile(1, 0); return true; }
		if (config->isMappedTo("y", input)) { resizeSelectedTile(0, 1); return true; }
		if (config->isMappedTo("x", input)) { removeSelectedTile(); return true; }

		if (config->isMappedTo(BUTTON_BACK, input))
		{
			setEditMode(false);
			return true;
		}

		return false;
	}

	// the chips are the categories of the drawer
	if (!inDashboard())
	{
		if (config->isMappedTo("pageup", input)) { selectSection(std::max(1, mSection - 1)); return true; }
		if (config->isMappedTo("pagedown", input)) { selectSection(mSection + 1); return true; }
	}

	if (!inDashboard())
	{
		if (config->isMappedTo("y", input))
		{
			mList = !mList;
			Settings::getInstance()->setBool("HomeAppsList", mList);
			Settings::getInstance()->saveFile();
			mScroll = 0;
			relayout();
			return true;
		}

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

	if (inDashboard() && mEdit)
	{
		prompts.push_back(HelpPrompt(BUTTON_OK, _("TILE MENU")));
		prompts.push_back(HelpPrompt("lr", _("WIDTH")));
		prompts.push_back(HelpPrompt("y", _("HEIGHT")));
		prompts.push_back(HelpPrompt("x", _("REMOVE")));
		prompts.push_back(HelpPrompt(BUTTON_BACK, _("DONE")));
	}
	else
	{
		prompts.push_back(HelpPrompt(BUTTON_OK, mDockFocus ? _("SELECT") : (mCardFocus ? _("OPEN GAME") : _("LAUNCH"))));
		if (!inDashboard())
		{
			prompts.push_back(HelpPrompt("lr", _("SECTION")));
			prompts.push_back(HelpPrompt("y", mList ? _("GRID") : _("LIST")));
			prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
		}
	}

	prompts.push_back(HelpPrompt("select", _("OPTIONS")));
	return prompts;
}

void HomeView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	mClockElapsed += deltaTime;
	if (mClockElapsed >= 1000)
	{
		mClockElapsed = 0;
		refreshClock();
		refreshRunning();
	}

	// a game that starts or ends changes the room the dashboard has
	if (hasCard() != mHadGame)
	{
		mHadGame = hasCard();
		if (!mHadGame)
			mCardFocus = false;
		relayout();
	}
}

// ---------------------------------------------------------------------------------------------
// drawing

void HomeView::renderChips(const Transform4x4f& trans)
{
	Renderer::setMatrix(trans);

	float y = mainTopInset();
	for (int i = 0; i < (int)mSections.size(); i++)
	{
		Section& section = mSections[i];
		bool selected = i == mSection;

		if (section.dashboard || inDashboard())
			continue;

		// rendering a text leaves the matrix of the text behind
		Renderer::setMatrix(trans);
		Renderer::drawRect(section.x, y, section.w, chipHeight(), selected ? menuSelectionColor() : 0xFFFFFF14);
		section.text->setColor(selected ? menuSelectionTextColor() : ThemeData::getMenuTheme()->Text.color);
		section.text->render(trans);
	}

	if (mEdit && inDashboard())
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

	Renderer::pushClipRect(Renderer::Rect(view.x, view.y, view.w, view.h));

	for (int i = 0; i < (int)mItems.size(); i++)
	{
		float x = view.x + (float)((i % cols)) * cell.x();
		float y = view.y + (float)(i / cols) * cell.y() - mScroll;

		if (y + cell.y() < view.y || y > view.y + view.h)
			continue;

		Item& item = *mItems[i];

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);

		bool selected = i == mSelected && !mDockFocus;
		float inset = cell.y() * 0.04f;

		Renderer::drawRect(inset, inset, cell.x() - 2 * inset, cell.y() - 2 * inset, selected ? menuSelectionColor() : 0xFFFFFF10);

		item.label->setColor(selected ? menuSelectionTextColor() : theme->Text.color);

		if (item.initial)
		{
			// a plain square with the initial, where an icon would be
			Renderer::drawRect(item.initial->getPosition().x(), item.initial->getPosition().y(), item.initial->getSize().x(), item.initial->getSize().y(), 0xFFFFFF18);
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

void HomeView::renderTile(const Transform4x4f& trans, int index, float x, float y, float w, float h)
{
	auto theme = ThemeData::getMenuTheme();
	const HomeLayout::Tile& tile = mTiles[index];
	TileView& view = mTileViews[index];
	bool selected = index == mTileSelected;
	float inset = cellSize() * 0.03f;

	Transform4x4f tileTrans = trans;
	tileTrans.translate(Vector3f(x, y, 0));
	Renderer::setMatrix(tileTrans);

	bool marked = selected && !mDockFocus && !mCardFocus;
	Renderer::drawRect(inset, inset, w - 2 * inset, h - 2 * inset, marked ? menuSelectionColor() : 0xFFFFFF14);

	unsigned int textColor = marked ? menuSelectionTextColor() : theme->Text.color;

	switch (tile.kind)
	{
	case HomeLayout::Kind::Shortcut:
		if (view.initial)
		{
			Renderer::drawRect(view.initial->getPosition().x(), view.initial->getPosition().y(), view.initial->getSize().x(), view.initial->getSize().y(), 0xFFFFFF18);
			view.initial->setColor(textColor);
			view.initial->render(tileTrans);
		}
		else
			view.icon->render(tileTrans);

		view.label->setColor(textColor);
		view.label->render(tileTrans);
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

	// while editing, every tile is outlined and the selected one stands out
	if (mEdit)
	{
		unsigned int outline = selected ? menuSelectionTextColor() : 0xFFFFFF60;
		float line = std::max(2.0f, cellSize() * (selected ? 0.025f : 0.012f));
		Renderer::setMatrix(tileTrans);
		Renderer::drawRect(inset, inset, w - 2 * inset, line, outline);
		Renderer::drawRect(inset, h - inset - line, w - 2 * inset, line, outline);
		Renderer::drawRect(inset, inset, line, h - 2 * inset, outline);
		Renderer::drawRect(w - inset - line, inset, line, h - 2 * inset, outline);
	}
}

void HomeView::renderDashboard(const Transform4x4f& trans)
{
	Renderer::Rect view = tilesArea();
	float cell = cellSize();

	Renderer::pushClipRect(Renderer::Rect(view.x, view.y, view.w, view.h));

	for (int i = 0; i < (int)mTiles.size() && i < (int)mCells.size() && i < (int)mTileViews.size(); i++)
	{
		const HomeLayout::Cell& place = mCells[i];
		float x = view.x + place.col * cell - mScroll;
		float y = view.y + place.row * cell;
		float w = place.w * cell, h = place.h * cell;

		if (x + w < view.x || x > view.x + view.w)
			continue;

		renderTile(trans, i, x, y, w, h);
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

	// the same background as the systems' view, so the screens look like parts of one thing
	auto systems = ViewController::get()->getSystemListView();
	if (systems != nullptr)
		systems->renderBackground(parentTrans);

	renderChips(trans);

	if (inDashboard())
	{
		renderDashboard(trans);
		renderCard(trans);
	}
	else
	{
		mEmpty->setText(_("NO APPS"));
		renderDrawer(trans);
	}

	renderDock(trans);
}

// The game that is open, always at the left of the dashboard
void HomeView::renderCard(const Transform4x4f& trans)
{
	if (!hasCard())
		return;

	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect card = cardRect();
	bool selected = mCardFocus && !mDockFocus;

	Transform4x4f cardTrans = trans;
	cardTrans.translate(Vector3f((float)card.x, (float)card.y, 0));
	Renderer::setMatrix(cardTrans);
	Renderer::drawRect(0, 0, (float)card.w, (float)card.h, selected ? menuSelectionColor() : 0xFFFFFF14);

	unsigned int color = selected ? menuSelectionTextColor() : theme->Text.color;

	mCardLabel->setColor(color);
	mCardName->setColor(color);
	mCardHint->setColor(color);

	if (mCardImage->hasImage())
		mCardImage->render(cardTrans);

	mCardLabel->render(cardTrans);
	mCardName->render(cardTrans);

	// what pressing does, as a small pill
	Renderer::setMatrix(cardTrans);
	Vector2f hint = mCardHint->getSize();
	float pillW = std::min(hint.x(), theme->TextSmall.font->sizeText(_("OPEN")).x() + hint.y());
	Renderer::drawRect(mCardHint->getPosition().x() + (hint.x() - pillW) / 2, mCardHint->getPosition().y(), pillW, hint.y(), selected ? 0x00000030 : 0xFFFFFF18);
	mCardHint->render(cardTrans);
}

void HomeView::renderDock(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect dock = dockRect();
	float cell = (float)dock.w / DOCK_COUNT;
	float pad = dock.h * 0.12f;

	Renderer::setMatrix(trans);
	Renderer::drawRect((float)dock.x - pad, (float)dock.y - pad, (float)dock.w + 2 * pad, (float)dock.h + 2 * pad, 0x00000050);

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		bool selected = mDockFocus && i == mDock;
		bool current = i == DOCK_APPS && !inDashboard();

		Renderer::setMatrix(trans);
		if (selected || current)
			Renderer::drawRect(dock.x + i * cell + pad * 0.5f, (float)dock.y, cell - pad, (float)dock.h, selected ? menuSelectionColor() : 0xFFFFFF28);

		mDockIcon[i]->setColor(selected ? menuSelectionTextColor() : theme->Text.color);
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

int HomeView::tileAt(int x, int y) const
{
	Renderer::Rect view = tilesArea();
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
		mDragging = false;
		mPressX = x;
		mPressY = y;
		mPressScroll = mScroll;
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPressed)
		return false;

	mWindow->releaseMouseCapture();
	mPressed = false;

	if (!mDragging)
	{
		int section = sectionAt(x, y);
		int dock = dockAt(x, y);
		if (dock >= 0)
		{
			mDock = dock;
			activateDock(dock);
		}
		else if (cardAt(x, y) && !mEdit)
			ViewController::get()->goToTab(TAB_GAME);
		else if (section >= 0)
		{
			if (!mEdit)
				selectSection(section);
		}
		else if (inDashboard())
		{
			int tile = tileAt(x, y);
			if (tile >= 0)
			{
				mDockFocus = false;
				mCardFocus = false;
				mTileSelected = tile;
				activate(tile);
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

	// the dashboard scrolls sideways, the drawer up and down; a press that travels is a scroll, not a tap
	float travelled = inDashboard() ? (float)(x - mPressX) : (float)(y - mPressY);

	if (!mDragging && std::fabs(travelled) > std::max(8.0f, mSize.y() * 0.015f))
		mDragging = true;

	if (mDragging)
	{
		mScroll = mPressScroll - travelled;
		clampScroll();
	}
}

bool HomeView::onMouseWheel(int delta)
{
	mScroll -= delta * (inDashboard() ? cellSize() : drawerCell().y()) * 0.5f;
	clampScroll();
	return true;
}
