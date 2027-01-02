#include "Sound.h"
#include "views/AppsView.h"

#ifdef __ANDROID__
#include "AndroidApps.h"
#endif
#include "ApiSystem.h"
#include "FileData.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "Settings.h"
#include "SystemData.h"
#include "ThemeData.h"
#include "Window.h"
#include "components/OptionListComponent.h"
#include "components/PictureRow.h"
#include "guis/GuiGameOptions.h"
#include "guis/GuiMenu.h"
#include "guis/GuiSettings.h"
#include "guis/GuiTextEditPopup.h"
#include "scrapers/TileArtScrape.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/HomeView.h"
#include "views/MainTabs.h"
#include "UiMetrics.h"
#include "views/ViewController.h"
#include "Library.h"

#include <algorithm>
#include <cmath>
#include <set>

// the directions that are held: the time before they repeat and the time between repeats

bool AppsView::isAppSystem(SystemData* system)
{
	return std::find(appSystems().cbegin(), appSystems().cend(), system->getName()) != appSystems().cend();
}

const std::vector<std::string>& AppsView::appSystems()
{
	static const std::vector<std::string> systems = { "apps", "webapps", "linuxapps" };
	return systems;
}

bool AppsView::isApp(FileData* file)
{
	for (const std::string& name : appSystems())
		if (file->getSystemName() == name)
			return true;

	return false;
}

std::string AppsView::iconOf(FileData* game)
{
	// the icon that was given to the app (scraped from SteamGridDB or taken from a file) goes first
	std::string image = TileArtScrape::picturePath(game, "icon");
	if (!image.empty())
		return image;

#ifdef __ANDROID__
	// (a game that is an app is seen here as one: its icon, not its cover)
	image = AndroidApps::iconOf(game);
	if (!image.empty())
		return image;
#endif

	image = game->getThumbnailPath();
	if (image.empty())
		image = game->getImagePath();
	if (image.empty())
		image = game->getMarqueePath();
	return image;
}

static void sortByName(std::vector<FileData*>& list);

std::vector<FileData*> AppsView::apps()
{
#ifdef __ANDROID__
	// what is installed on the phone, already sorted; the apps that are games are in that library
	std::vector<FileData*> installed = AndroidApps::installed();
	const std::set<std::string> marked = AndroidApps::markedComponents();
	if (!marked.empty())
		installed.erase(std::remove_if(installed.begin(), installed.end(), [&marked](FileData* app) { return marked.count(AndroidApps::componentOf(app)) != 0; }), installed.end());

	return installed;
#endif

	std::vector<FileData*> list;

	for (const std::string& name : appSystems())
	{
		SystemData* system = SystemData::getSystem(name);
		if (system == nullptr)
			continue;

		for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME))
			list.push_back(game);
	}

	sortByName(list);
	return list;
}

static void sortByName(std::vector<FileData*>& list)
{
	// (the names in lowercase are made once, not in every comparison)
	std::vector<std::pair<std::string, FileData*>> keyed;
	keyed.reserve(list.size());
	for (FileData* game : list)
		keyed.emplace_back(Utils::String::toLower(game->getName()), game);

	std::sort(keyed.begin(), keyed.end(), [](const std::pair<std::string, FileData*>& a, const std::pair<std::string, FileData*>& b)
	{
		return a.first < b.first;
	});

	for (size_t i = 0; i < keyed.size(); i++)
		list[i] = keyed[i].second;
}

static std::string categoryLabel(int category)
{
	switch (category)
	{
	case 1: return _("APPS");
	case 2: return _("WEB APPS");
	case 3: return _("LINUX APPS");
	default: return _("ALL");
	}
}

AppsView::AppsView(Window* window)
	: ScrollPage(window, _("APPS")), mSection(0), mSelected(0), mLoaded(false), mSourceStamp(0)
{
	mPageHeader->setAction(":/icons/search-line.svg", [this] { openSearch(); });
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("NO APPS"));
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);

	reload();
}

// ---------------------------------------------------------------------------------------------
// geometry

// The whole band between the header (under its line) and the help
Renderer::Rect AppsView::viewport() const
{
	const int top = (int)(UiMetrics::pageTop() + uiLine());
	const int margin = (int)UiMetrics::pageMargin();
	return Renderer::Rect(margin, top, std::max(1, (int)mSize.x() - 2 * margin), std::max(1, (int)UiMetrics::pageBottom() - top));
}

// How many apps are in a row: what the options say, or as many as fit
int AppsView::columns() const
{
	const int wanted = atoi(Settings::getInstance()->getString("AppsColumns").c_str());
	if (wanted >= 2)
		return wanted;

	return std::max(1, (int)(viewport().w / std::max(140.0f, mSize.y() * 0.24f)));
}

Vector2f AppsView::cell() const
{
	// a little taller or shorter if that makes whole rows
	const float w = (float)viewport().w / (float)columns(), h = w * 0.95f, room = (float)viewport().h;
	const float whole = room / std::max(1.0f, std::round(room / h));
	return Vector2f(w, std::abs(whole - h) < h * 0.05f ? whole : h);
}

float AppsView::contentHeight() const
{
	if (mList != nullptr)
		return 0.0f;

	const int cols = columns();
	return ((int)mItems.size() + cols - 1) / cols * cell().y();
}

// ---------------------------------------------------------------------------------------------
// loading

// What the drawer lists: the apps and, on Android if its options say so, the ones that are games
static std::vector<FileData*> drawerApps()
{
	std::vector<FileData*> list = AppsView::apps();

#ifdef __ANDROID__
	SystemData* games = Settings::getInstance()->getBool("AppsShowGames") ? SystemData::getSystem(AndroidApps::markedSystemName()) : nullptr;
	if (games != nullptr)
	{
		for (FileData* game : games->getRootFolder()->getFilesRecursive(GAME))
			list.push_back(game);

		sortByName(list);
	}
#endif

	return list;
}

size_t AppsView::sourceStamp()
{
	size_t stamp = SystemData::sSystemVector.size();
#ifdef __ANDROID__
	stamp = stamp * 31 + (size_t)(AndroidApps::version() + 2);
	if (SystemData* games = SystemData::getSystem(AndroidApps::markedSystemName()))
		stamp = stamp * 31 + games->getRootFolder()->getChildren().size() + 1;
#endif
	for (const std::string& name : appSystems())
	{
		SystemData* system = SystemData::getSystem(name);
		if (system != nullptr && system->getRootFolder() != nullptr)
			stamp = stamp * 31 + system->getRootFolder()->getChildren().size() + 1;
	}

	return stamp;
}

static bool sStale = false;

void AppsView::invalidate()
{
	sStale = true;
}

void AppsView::reload(const std::string& keepPath)
{
	const std::string selectedPath = !keepPath.empty() ? keepPath : (mSelected >= 0 && mSelected < (int)mItems.size()) ? mItems[mSelected]->path : "";
	const bool showHidden = Settings::getInstance()->getBool("AppsShowHidden");

	// the previous items stay alive until the new ones are made, so the icons that stay are not read (and seen blank) again;
	// not after a picture changed, which may be in the same file
	std::vector<Item> previous;
	if (!sStale)
		previous.swap(mAllItems);

	sStale = false;
	mItems.clear();
	mAllItems.clear();

	for (FileData* game : drawerApps())
	{
		// hidden from the drawer (the tiles of Home keep them), unless its options show them
		if (game->getHidden() && !showHidden)
			continue;

#ifdef __ANDROID__
		// the settings of the system are in the main menu
		if (Utils::String::startsWith(AndroidApps::componentOf(game), "com.android.settings/"))
			continue;
#endif

		Item item;
		item.game = game;
		item.hidden = game->getHidden();
		item.name = game->getName();
		item.path = game->getPath();
#ifdef __ANDROID__
		item.marked = AndroidApps::isMarkedGame(game);
#endif

		// by the system, and the .webapp files of any of them are web apps
		if (game->getSystemName() == "linuxapps")
			item.category = Category::Linux;
		else if (game->getSystemName() == "webapps" || Utils::FileSystem::getLowerExtension(game->getPath()) == ".webapp")
			item.category = Category::Web;
		else
			item.category = Category::Apps;

		mAllItems.push_back(std::move(item));
	}

	sortItems();
	buildSections();
	relayout();

	for (int i = 0; i < (int)mItems.size(); i++)
		if (mItems[i]->path == selectedPath)
			mSelected = i;

	ensureVisible();
	mScroll = mTarget;
}

// The order of the drawer (the setting AppsSort). The apps come by name, and a stable sort keeps that order among equals.
void AppsView::sortItems()
{
	const std::string mode = Settings::getInstance()->getString("AppsSort");

	if (mode == "name-desc")
	{
		std::reverse(mAllItems.begin(), mAllItems.end());
	}
	else if (mode == "category")
	{
		std::stable_sort(mAllItems.begin(), mAllItems.end(), [](const Item& a, const Item& b) { return (int)a.category < (int)b.category; });
	}
	else if (mode == "last")
	{
		// (the dates are written so that they sort as text; an app that was never started goes last)
		std::stable_sort(mAllItems.begin(), mAllItems.end(), [](const Item& a, const Item& b)
		{
			return a.game->getMetadata().get(MetaDataId::LastPlayed) > b.game->getMetadata().get(MetaDataId::LastPlayed);
		});
	}
	else if (mode == "most")
	{
		std::stable_sort(mAllItems.begin(), mAllItems.end(), [](const Item& a, const Item& b)
		{
			return a.game->getMetadata().getInt(MetaDataId::PlayCount) > b.game->getMetadata().getInt(MetaDataId::PlayCount);
		});
	}
}

// As the text filter of the lists of games: the name has the text, in any case; with commas, any of the words
bool AppsView::matchesSearch(const Item& item) const
{
	if (mSearch.empty())
		return true;

	if (mSearch.find(',') == std::string::npos)
		return Utils::String::containsIgnoreCase(item.name, mSearch);

	for (const std::string& word : Utils::String::split(mSearch, ',', true))
		if (!word.empty() && Utils::String::containsIgnoreCase(item.name, word))
			return true;

	return false;
}

void AppsView::openSearch()
{
	mHeld.release();

	auto apply = [this](const std::string& text)
	{
		mSearch = text;
		mSelected = 0;
		fillItems();
		relayout();
		scrollTo(0, true);
	};

	// the same box as the search of the lists of games
	GuiTextEditPopup::open(mWindow, _("SEARCH APPS"), mSearch, apply);
}

// The row on the top: the categories that have apps ("all" only if there is more than one)
void AppsView::buildSections()
{
	const std::string current = (mSection >= 0 && mSection < (int)mSections.size()) ? mSections[mSection].label : "";

	bool present[4] = { false, false, false, false };
	int categories = 0;
	for (const Item& item : mAllItems)
		if (!present[(int)item.category])
		{
			present[(int)item.category] = true;
			categories++;
		}

	mSections.clear();

	auto add = [this](Category category)
	{
		Section section;
		section.category = category;
		section.label = categoryLabel((int)category);
		section.text = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		section.x = 0;
		section.w = 0;
		mSections.push_back(std::move(section));
	};

	if (categories != 1)
		add(Category::All);

	for (int c = 1; c <= 3; c++)
		if (present[c])
			add((Category)c);

	if (mSections.empty())
		add(Category::All);

	mSection = 0;
	for (int i = 0; i < (int)mSections.size(); i++)
		if (mSections[i].label == current)
			mSection = i;

	fillItems();
	mSelected = std::min(mSelected, std::max(0, (int)mItems.size() - 1));
}

// The apps of the category shown
void AppsView::fillItems()
{
	mItems.clear();
	for (Item& item : mAllItems)
		if ((mSections[mSection].category == Category::All || mSections[mSection].category == item.category) && matchesSearch(item))
			mItems.push_back(&item);

	mEmpty->setText(!mSearch.empty() ? _("NO APPS FOUND") : Library::pending() ? _("Loading...") : _("NO APPS"));
}

void AppsView::selectSection(int index)
{
	if (index < 0 || index >= (int)mSections.size() || index == mSection)
		return;

	Sound::navigation(Sound::Nav::SystemBrowse);
	mSection = index;
	mSelected = 0;
	fillItems();
	relayout();
	scrollTo(0, true);
}

// Builds the texts, icons and positions for the current size
void AppsView::relayout()
{
	auto theme = ThemeData::getMenuTheme();
	const auto font = UiMetrics::uiFont(UiMetrics::TEXT);

	// the title and the row of chips, after it
	float pad = UiMetrics::titleHeight() * 0.45f;
	float x = mPageHeader->right();
	float y = UiMetrics::titleTop();
	for (Section& section : mSections)
	{
		section.text->setFont(font);
		section.text->setText(section.label);
		section.text->setHorizontalAlignment(ALIGN_CENTER);
		section.text->setVerticalAlignment(ALIGN_CENTER);

		section.x = x;
		section.w = font->sizeText(section.label).x() + 2 * pad;
		section.text->setPosition(section.x, y);
		section.text->setSize(section.w, UiMetrics::titleHeight());
		x += section.w + pad * 0.3f;
	}

	mEmpty->setFont(font);
	mEmpty->setColor(theme->Text.color);
	mEmpty->setPosition(0, mSize.y() * 0.45f);
	mEmpty->setSize(mSize.x(), mSize.y() * 0.1f);

	mMovingLabel = nullptr; // (the labels are about to be made again)
	if (Settings::getInstance()->getBool("HomeAppsList"))
		buildList();
	else
	{
		mList.reset();
		relayoutItems();
	}
	scrollTo(mTarget);
	ensureVisible();
}

// The icons that say what else an app is
static std::vector<std::string> badgesOf(bool marked, bool hidden)
{
	std::vector<std::string> icons;
	if (marked)
		icons.push_back(":/icons/retrobox-gamepad.svg");
	if (hidden)
		icons.push_back(":/icons/eye-off-fill.svg");

	return icons;
}

// The inside of a cell of the grid: by no less than what the cursor goes out, so that it is seen whole in every row
static float cardInset(float cellH, float outline)
{
	return std::max(cellH * 0.04f, std::ceil(outline));
}

// The list is one of the menus, with the rows of whatever has a picture
void AppsView::buildList()
{
	mList.reset(new ComponentList(mWindow));
	addChild(mList.get());
	mList->setPosition(UiMetrics::pageMargin(), UiMetrics::pageTop());
	mList->setSize(mSize.x() - 2.0f * UiMetrics::pageMargin(), UiMetrics::pageBottom() - UiMetrics::pageTop());

	for (const Item* item : mItems)
	{
		const std::string icon = iconOf(item->game);

		ComponentListRow row;
		row.addElement(std::make_shared<PictureRow>(mWindow, icon.empty() ? ":/icons/apps-2-fill.svg" : icon, item->name, categoryLabel((int)item->category), "", item->hidden, badgesOf(item->marked, item->hidden)), true);
		row.makeAcceptInputHandler([this] { open(); });
		row.held = [this] { openMenu(); };
		mList->addRow(row, false, false);
	}

	mList->setRowMetrics(UiMetrics::rowPadding(), UiMetrics::rowHeight(), UiMetrics::pageMargin());
	mList->onFocusGained();
	mList->setCursorChangedCallback([this](const CursorState&) { mSelected = mList->getCursorId(); });
}

void AppsView::relayoutItems()
{
	auto theme = ThemeData::getMenuTheme();
	Vector2f size = cell();

	// the names are a little larger than the titles, or as large as what a grid of many columns has for them
	const float labelH = size.y() * 0.24f;
	const auto labelFont = UiMetrics::uiFont(std::min(UiMetrics::TITLE * 1.1f, UiMetrics::asFraction(labelH * 0.66f)), FONT_PATH_CONDENSED);

	for (Item& item : mAllItems)
	{
		item.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		item.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		item.initial.reset();

		std::string image = iconOf(item.game);
		const float pad = size.y() * 0.08f;
		const float side = std::min(size.x(), size.y() - labelH) - 2.5f * pad;

		item.icon->setPosition(size.x() / 2, pad + side / 2);

		item.label->setHorizontalAlignment(ALIGN_CENTER);
		item.label->setVerticalAlignment(ALIGN_CENTER);
		item.label->setPosition(pad, size.y() - labelH - pad * 0.5f);
		item.label->setSize(size.x() - 2 * pad, labelH);

		if (!image.empty())
			item.icon->setImage(image);
		item.icon->setMaxSize(side, side);
		item.icon->setOrigin(0.5f, 0.5f);

		item.label->setFont(labelFont);
		item.label->setText(item.name);

		// the hidden ones, when they are shown, are dimmed
		if (item.hidden)
		{
			item.icon->setOpacity(110);
			item.label->setOpacity(110);
		}

		if (image.empty())
		{
			item.initial = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
			item.initial->setFont(UiMetrics::textFont((int)(side * 0.5f)));
			item.initial->setText(item.name.empty() ? "?" : item.name.substr(0, Utils::String::nextCursor(item.name, 0)));
			item.initial->setHorizontalAlignment(ALIGN_CENTER);
			item.initial->setVerticalAlignment(ALIGN_CENTER);
			item.initial->setPosition((size.x() - side) / 2, pad);
			item.initial->setSize(side, side);
		}

		// in the top left corner
		item.badges.clear();
		const float badge = std::round(size.y() * 0.12f);
		float x = cardInset(size.y(), outlineReach()) + pad * 0.5f;
		const float y = x;
		for (const std::string& path : badgesOf(item.marked, item.hidden))
		{
			std::unique_ptr<ImageComponent> mark(new ImageComponent(mWindow));
			mark->setImage(path);
			mark->setMaxSize(badge, badge);
			mark->setPosition(x, y);
			x += badge + pad * 0.75f;
			item.badges.push_back(std::move(mark));
		}
	}
}

void AppsView::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	relayout();
}

// Coming back costs nothing when nothing changed: the cursor stays on the app it was on
void AppsView::onShow()
{
	ScrollPage::onShow();

	const size_t stamp = sourceStamp();
	if (!mLoaded || stamp != mSourceStamp)
	{
		mLoaded = true;
		mSourceStamp = stamp;
		reload();
	}
}

// ---------------------------------------------------------------------------------------------
// navigation

void AppsView::ensureVisible()
{
	if (mItems.empty())
		return;

	if (mList != nullptr)
	{
		mList->setCursorIndex(mSelected);
		return;
	}

	const float cellH = cell().y();
	const float top = (mSelected / columns()) * cellH;
	scrollToShow(top, top + cellH);
}

void AppsView::move(int dx, int dy)
{
	if (mItems.empty())
		return;

	if (mList != nullptr)
	{
		mList->moveCursor(dy);
		return;
	}

	const int cols = columns();
	const int count = (int)mItems.size();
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
				target = mSelected;
		}
	}

	if (target != mSelected)
	{
		mSelected = target;
		ensureVisible();
		Sound::navigation(Sound::Nav::Scroll);
	}
}

void AppsView::open()
{
	if (mSelected < 0 || mSelected >= (int)mItems.size())
		return;

	// (what ends the app leads back to Home: see ViewController::launch)
	Sound::navigation(Sound::Nav::Launch);
	ViewController::get()->launch(mItems[mSelected]->game);
}

// ---------------------------------------------------------------------------------------------
// its options

void AppsView::openOptions()
{
	mHeld.release();

	auto s = new GuiSettings(mWindow, _("APPS"), "", nullptr, true);

	// only what is of everything here: how it looks and what runs the apps (what edits one app is in the menu that
	// holding A opens over it, as in the lists of games)
	if (!mItems.empty() && mSelected >= 0 && mSelected < (int)mItems.size())
	{
		SystemData* runner = mItems[mSelected]->game->getSourceFileData()->getSystem();

		if (runner->hasConfiguration())
		{
			s->addGroup(_("OPTIONS"));
			s->addEntry(_("RUNNER OPTIONS"), true, [this, runner] { GuiMenu::popSystemConfigurationGui(mWindow, runner); }, ":/icons/equalizer-fill.svg");
		}
	}

	s->addGroup(_("LOOK"));

	// the apps that were hidden from the drawer (each one is hidden or shown in its own menu, holding A)
	s->addSwitch(_("SHOW HIDDEN APPS"), "AppsShowHidden", true, [this] { reload(); }, ":/icons/eye-fill.svg");
#ifdef __ANDROID__
	s->addSwitch(_("SHOW GAMES TOO"), "AppsShowGames", true, [this] { reload(); }, ":/icons/retrobox-gamepad.svg");
#endif

	// the order of the drawer (on Android the starts of an app are not counted yet, so those two orders are not offered there)
	{
		std::vector<std::pair<std::string, std::string>> sorts;
		sorts.push_back(std::make_pair(_("NAME"), std::string("name")));
		sorts.push_back(std::make_pair(_("NAME, REVERSED"), std::string("name-desc")));
		if (mSections.size() > 2)
			sorts.push_back(std::make_pair(_("CATEGORY"), std::string("category")));
#ifndef __ANDROID__
		sorts.push_back(std::make_pair(_("LAST STARTED"), std::string("last")));
		sorts.push_back(std::make_pair(_("MOST STARTED"), std::string("most")));
#endif
		s->addOptionList(_("SORT BY"), sorts, "AppsSort", true, nullptr, ":/icons/sort-asc.svg");
	}

	const bool list = mList != nullptr;
	s->addEntry(list ? _("SHOW AS GRID") : _("SHOW AS LIST"), false, [s, list]
	{
		Settings::getInstance()->setBool("HomeAppsList", !list);
		Settings::getInstance()->saveFile();
		s->close(); // (what it ends with loads the apps again)
	}, list ? ":/icons/grid-fill.svg" : ":/icons/list-unordered.svg");

	// how many apps are in a row of the grid
	std::vector<std::pair<std::string, std::string>> columnValues;
	columnValues.push_back(std::make_pair(_("AUTO"), std::string("0")));
	for (int n = 2; n <= 10; n++)
		columnValues.push_back(std::make_pair(std::to_string(n), std::to_string(n)));

	s->addOptionList(_("COLUMNS OF THE GRID"), columnValues, "AppsColumns", true, nullptr, ":/icons/layout-column-fill.svg");

	s->onFinalize([this]
	{
		reload(); // (the order may have changed)
	});

	GuiMenu::addHomeEntry(s->getMenu(), mWindow);
	mWindow->pushGui(s);
}

// What edits the app that has the cursor (its data, its pictures, its own options of the runner, the shortcut on Home):
// the menu of the lists of games
void AppsView::openMenu()
{
	if (mItems.empty() || mSelected < 0 || mSelected >= (int)mItems.size())
		return;

	mHeld.release();
	mAppMenuOpen = true;
	mMenuPath = mItems[mSelected]->game->getPath();
	mWindow->pushGui(new GuiGameOptions(mWindow, mItems[mSelected]->game, true));
}

// ---------------------------------------------------------------------------------------------
// input

bool AppsView::input(InputConfig* config, Input input)
{
	if (input.value != 0 && config->isMappedTo("y", input))
	{
		openSearch();
		return true;
	}

	if (input.value != 0 && (config->isMappedTo("pageup", input) || config->isMappedTo("pagedown", input)))
	{
		const int step = config->isMappedTo("pagedown", input) ? 1 : -1;
		selectSection((mSection + step + (int)mSections.size()) % (int)mSections.size());
		return true;
	}

	return ScrollPage::input(config, input);
}

// With a search on, it goes back to all the apps first
void AppsView::back()
{
	if (mSearch.empty())
	{
		leave();
		return;
	}

	mSearch.clear();
	mSelected = 0;
	fillItems();
	relayout();
	scrollTo(0, true);
}

std::vector<HelpPrompt> AppsView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("LAUNCH")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("HOME")));

	if (mSections.size() > 1)
		prompts.push_back(HelpPrompt("lr", _("CATEGORY")));

	prompts.push_back(HelpPrompt("y", mSearch.empty() ? _("SEARCH") : _("SEARCH") + ": " + mSearch));
	return prompts;
}

void AppsView::updatePage(int deltaTime)
{
	ScrollPage::updatePage(deltaTime);

	// back from the menu of an app: its name or its pictures may have changed
	if (mAppMenuOpen && inFront())
	{
		mAppMenuOpen = false;
		const std::string path = mMenuPath;
		mMenuPath.clear();
		reload(path);
	}

	// a picture changed while the menu was closed or the scrape went on: the apps are made again (the menu of an app
	// that is open does it when it ends)
	if (sStale && !mAppMenuOpen && inFront())
		reload();

	// the name of the selected app goes around if there is no room for it
	TextComponent* label = mList == nullptr && mSelected >= 0 && mSelected < (int)mItems.size() ? mItems[mSelected]->label.get() : nullptr;
	if (label != mMovingLabel)
	{
		if (mMovingLabel != nullptr)
			mMovingLabel->setAutoScroll(false);
		mMovingLabel = label;
		if (label != nullptr)
		{
			label->onShow();
			label->scrollIfLong();
		}
	}
	if (label != nullptr)
		label->update(deltaTime);
}

// ---------------------------------------------------------------------------------------------
// drawing

void AppsView::renderChips(const Transform4x4f& trans)
{
	if (mSections.size() < 2) // (nothing to choose)
		return;

	auto theme = ThemeData::getMenuTheme();
	const float y = UiMetrics::titleTop();

	for (int i = 0; i < (int)mSections.size(); i++)
	{
		Section& section = mSections[i];
		const bool selected = i == mSection;

		// rendering a text leaves the matrix of the text behind
		Renderer::setMatrix(trans);
		drawPanel(section.x, y, section.w, UiMetrics::titleHeight(), selected ? menuSelectionColor() : faintText(0x14), UiMetrics::titleHeight() * 0.3f);
		section.text->setColor(selected ? menuSelectionTextColor() : theme->Text.color);
		section.text->render(trans);
	}
}

void AppsView::renderItems(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();

	if (mItems.empty())
	{
		mEmpty->render(trans);
		return;
	}

	if (mList != nullptr) // (it is drawn with the page)
		return;

	Renderer::Rect view = viewport();
	Vector2f size = cell();
	const int cols = columns();

	Renderer::pushClipRect(Renderer::Rect(view.x + (int)trans.translation().x(), view.y + (int)trans.translation().y(), view.w, view.h));

	for (int i = 0; i < (int)mItems.size(); i++)
	{
		float x = view.x + (float)(i % cols) * size.x();
		float y = view.y + (float)(i / cols) * size.y() - mScroll;

		if (y + size.y() < view.y || y > view.y + view.h)
			continue;

		Item& item = *mItems[i];

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);

		const bool selected = i == mSelected;
		const float inset = cardInset(size.y(), outlineReach());

		drawCard(inset, inset, size.x() - 2 * inset, size.y() - 2 * inset, pagePanelColor(selected ? 1.7f : 1.0f));

		// (on a dark scheme the names are lighter than the rest of the text: they are small, and over a panel they were read worse)
		item.label->setColor(lightScheme() ? theme->Text.color : lighter(theme->Text.color, 0.35f));

		if (item.initial)
		{
			// a plain square with the initial, where an icon would be
			Renderer::setMatrix(cellTrans);
			drawPanel(item.initial->getPosition().x(), item.initial->getPosition().y(), item.initial->getSize().x(), item.initial->getSize().y(), faintText(0x18), uiRadius());
			item.initial->setColor(theme->Text.color);
			item.initial->render(cellTrans);
		}
		else
			item.icon->render(cellTrans);

		item.label->render(cellTrans);

		// (each on its own square: it may be over the picture)
		for (auto& mark : item.badges)
		{
			const float pad = size.y() * 0.015f;
			Renderer::setMatrix(cellTrans);
			drawPanel(mark->getPosition().x() - pad, mark->getPosition().y() - pad, mark->getSize().x() + 2 * pad, mark->getSize().y() + 2 * pad,
				lightScheme() ? 0xFFFFFFD0 : 0x000000B0, uiRadius());
			mark->setColorShift(theme->Text.color);
			mark->render(cellTrans);
		}

		// the cursor goes around the app, without covering it
		if (selected)
		{
			Renderer::setMatrix(cellTrans);
			drawOutline(inset, inset, size.x() - 2 * inset, size.y() - 2 * inset, cursorColor(), uiLine(), uiRadius());
		}
	}

	Renderer::popClipRect();
}

void AppsView::renderPage(const Transform4x4f& trans)
{
	renderChips(trans);
	renderItems(trans);
}

// ---------------------------------------------------------------------------------------------
// touch and mouse

int AppsView::sectionAt(int x, int y) const
{
	float top = UiMetrics::titleTop();
	if (y < top || y >= top + UiMetrics::titleHeight())
		return -1;

	for (int i = 0; i < (int)mSections.size(); i++)
		if (x >= mSections[i].x && x < mSections[i].x + mSections[i].w)
			return i;

	return -1;
}

int AppsView::itemAt(int x, int y) const
{
	Renderer::Rect view = viewport();
	if (mList != nullptr || x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return -1;

	Vector2f size = cell();
	const int cols = columns();
	const int col = (int)((x - view.x) / size.x());
	const int row = (int)((y - view.y + mScroll) / size.y());
	const int index = row * cols + col;

	return (col < cols && index >= 0 && index < (int)mItems.size()) ? index : -1;
}

void AppsView::tap(int x, int y)
{
	const int section = sectionAt(x, y);
	if (section >= 0)
		selectSection(section);
	else
		ScrollPage::tap(x, y);
}
