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
#include "guis/GuiGameOptions.h"
#include "guis/GuiMenu.h"
#include "guis/GuiSettings.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "scrapers/TileArtScrape.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/HomeView.h"
#include "views/MainTabs.h"
#include "UiMetrics.h"
#include "views/ViewController.h"

#include <algorithm>
#include <cmath>
#include <set>

// the directions that are held: the time before they repeat and the time between repeats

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

	image = game->getThumbnailPath();
	if (image.empty())
		image = game->getImagePath();
	if (image.empty())
		image = game->getMarqueePath();
	return image;
}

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

	return list;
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
	: GuiComponent(window), mSection(0), mSelected(0), mList(Settings::getInstance()->getBool("HomeAppsList")), mLoaded(false), mSourceStamp(0),
	mScroll(0), mShownScroll(0), mOKButton("OK")
{
	// before setSize(): the layout it triggers needs them
	mTitle = std::unique_ptr<TextComponent>(new TextComponent(window));
	mTitle->setText(_("APPS"));
	mEmpty = std::unique_ptr<TextComponent>(new TextComponent(window));
	mEmpty->setText(_("NO APPS"));
	mEmpty->setHorizontalAlignment(ALIGN_CENTER);

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	reload();
}

// ---------------------------------------------------------------------------------------------
// geometry

// The area under the row of chips and over the help bar
Renderer::Rect AppsView::viewport() const
{
	int top = (int)UiMetrics::pageTop();
	int bottom = (int)(mSize.y() * 0.1f);
	int margin = (int)UiMetrics::pageMargin();
	return Renderer::Rect(margin, top, std::max(1, (int)mSize.x() - 2 * margin), std::max(1, (int)mSize.y() - top - bottom));
}

// How many apps are in a row: what the options say, or as many as fit
int AppsView::columns() const
{
	if (mList)
		return 1;

	const int wanted = atoi(Settings::getInstance()->getString("AppsColumns").c_str());
	if (wanted >= 2)
		return wanted;

	return std::max(1, (int)(viewport().w / std::max(140.0f, mSize.y() * 0.24f)));
}

Vector2f AppsView::cell() const
{
	if (mList)
		return Vector2f((float)viewport().w, std::max(48.0f, mSize.y() * 0.09f));

	float w = (float)viewport().w / (float)columns();
	return Vector2f(w, w * 0.95f);
}

void AppsView::clampScroll()
{
	const int cols = columns();
	const int rows = ((int)mItems.size() + cols - 1) / cols;
	const float extent = rows * cell().y();

	mScroll = std::min(std::max(mScroll, 0.0f), std::max(0.0f, extent - (float)viewport().h));
}

// ---------------------------------------------------------------------------------------------
// loading

size_t AppsView::sourceStamp()
{
	size_t stamp = SystemData::sSystemVector.size();
#ifdef __ANDROID__
	stamp = stamp * 31 + (size_t)(AndroidApps::version() + 2);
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
	const std::string selectedPath = !keepPath.empty() ? keepPath : (mSelected >= 0 && mSelected < (int)mItems.size()) ? mItems[mSelected]->game->getPath() : "";
	const bool showHidden = Settings::getInstance()->getBool("AppsShowHidden");

	sStale = false;
	mItems.clear();
	mAllItems.clear();

	for (FileData* game : apps())
	{
		// hidden from the drawer (the tiles of Home keep them), unless the Select menu shows them
		if (game->getHidden() && !showHidden)
			continue;

#ifdef __ANDROID__
		// the settings of the system are in the menu of Start
		if (Utils::String::startsWith(AndroidApps::componentOf(game), "com.android.settings/"))
			continue;
#endif

		Item item;
		item.game = game;
		item.hidden = game->getHidden();
		item.name = game->getName();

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
		if (mItems[i]->game->getPath() == selectedPath)
			mSelected = i;

	ensureVisible();
	mShownScroll = mScroll;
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
		mScroll = mShownScroll = 0;
		fillItems();
		relayout();
		updateHelpPrompts();
	};

	// the same box as the search of the lists of games
	if (Settings::getInstance()->getBool("UseOSK"))
		mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, _("SEARCH APPS"), mSearch, apply, false));
	else
		mWindow->pushGui(new GuiTextEditPopup(mWindow, _("SEARCH APPS"), mSearch, apply, false));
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

	mEmpty->setText(!mSearch.empty() ? _("NO APPS FOUND") : ViewController::libraryDeferred() ? _("Loading...") : _("NO APPS"));
}

void AppsView::selectSection(int index)
{
	if (index < 0 || index >= (int)mSections.size() || index == mSection)
		return;

	Sound::navigation(Sound::Nav::SystemBrowse);
	mSection = index;
	mSelected = 0;
	mScroll = mShownScroll = 0;
	fillItems();
	relayout();
	updateHelpPrompts();
}

// Builds the texts, icons and positions for the current size
void AppsView::relayout()
{
	auto theme = ThemeData::getMenuTheme();
	const auto font = UiMetrics::uiFont(UiMetrics::TEXT);

	// the title and the row of chips, after it
	placeTitle(mTitle.get());
	float pad = UiMetrics::titleHeight() * 0.45f;
	float x = (float)viewport().x + mTitle->getFont()->sizeText(mTitle->getValue()).x() + 2 * pad;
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

	relayoutItems();
	clampScroll();
	ensureVisible();
}

void AppsView::relayoutItems()
{
	auto theme = ThemeData::getMenuTheme();
	Vector2f size = cell();

	// the names are a little larger than the titles, or as large as what a grid of many columns has for them
	const float labelH = mList ? size.y() : size.y() * 0.24f;
	const auto labelFont = UiMetrics::uiFont(std::min(UiMetrics::TITLE * 1.1f, UiMetrics::asFraction(labelH * 0.66f)), FONT_PATH_CONDENSED);

	for (Item& item : mAllItems)
	{
		item.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		item.label = std::unique_ptr<TextComponent>(new TextComponent(mWindow));
		item.initial.reset();

		std::string image = iconOf(item.game);
		float pad = size.y() * 0.08f;
		float side;

		if (mList)
		{
			side = size.y() - 2 * pad;
			item.icon->setPosition(pad + side / 2, size.y() / 2);

			item.label->setHorizontalAlignment(ALIGN_LEFT);
			item.label->setVerticalAlignment(ALIGN_CENTER);
			item.label->setPosition(pad * 3 + side, 0);
			item.label->setSize(size.x() - side - pad * 4, size.y());
		}
		else
		{
			side = std::min(size.x(), size.y() - labelH) - 2.5f * pad;
			item.icon->setPosition(size.x() / 2, pad + side / 2);

			item.label->setHorizontalAlignment(ALIGN_CENTER);
			item.label->setVerticalAlignment(ALIGN_CENTER);
			item.label->setPosition(pad, size.y() - labelH - pad * 0.5f);
			item.label->setSize(size.x() - 2 * pad, labelH);
		}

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
			item.initial->setFont(Font::get((int)(side * 0.5f)));
			item.initial->setText(item.name.empty() ? "?" : item.name.substr(0, 1));
			item.initial->setHorizontalAlignment(ALIGN_CENTER);
			item.initial->setVerticalAlignment(ALIGN_CENTER);
			item.initial->setPosition(mList ? pad : (size.x() - side) / 2, pad);
			item.initial->setSize(side, side);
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
	GuiComponent::onShow();

	// (a direction that was held when it went away has no release to end it)
	mHeld.release();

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

	float cellH = cell().y();
	float top = (mSelected / columns()) * cellH;

	if (top < mScroll)
		mScroll = top;
	else if (top + cellH > mScroll + viewport().h)
		mScroll = top + cellH - viewport().h;

	clampScroll();
}

void AppsView::move(int dx, int dy)
{
	if (mItems.empty())
		return;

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

void AppsView::activate(int index)
{
	if (index < 0 || index >= (int)mItems.size())
		return;

	// (what ends the app leads back to Home: see ViewController::launch)
	Sound::navigation(Sound::Nav::Launch);
	ViewController::get()->launch(mItems[index]->game);
}

void AppsView::close()
{
	ViewController::get()->goToTab(TAB_HOME);
}

// ---------------------------------------------------------------------------------------------
// the menu of Select

void AppsView::openMenu()
{
	auto s = new GuiSettings(mWindow, _("APPS"), "", nullptr, true);
	s->setCloseButton("select");

	// only what is of everything here: how it looks and what runs the apps (what edits one app is in the menu that
	// holding A opens over it, as in the lists of games)
	if (!mItems.empty() && mSelected >= 0 && mSelected < (int)mItems.size())
	{
		SystemData* runner = mItems[mSelected]->game->getSourceFileData()->getSystem();

		if (ApiSystem::hasLauncherSettings() && ApiSystem::getInstance()->isScriptingSupported(ApiSystem::GAMESETTINGS) && (runner->hasFeatures() || runner->hasEmulatorSelection()))
		{
			s->addGroup(_("OPTIONS"));
			s->addEntry(_("RUNNER OPTIONS"), true, [this, runner] { GuiMenu::popSystemConfigurationGui(mWindow, runner); });
		}
	}

	s->addGroup(_("LOOK"));

	// the apps that were hidden from the drawer (each one is hidden or shown in its own menu, holding A)
	s->addSwitch(_("SHOW HIDDEN APPS"), "AppsShowHidden", true, [this] { reload(); });

	// the categories
	if (mSections.size() > 1)
	{
		auto category = std::make_shared<OptionListComponent<int>>(mWindow, _("CATEGORY"), false);
		for (int i = 0; i < (int)mSections.size(); i++)
			category->add(mSections[i].label, i, i == mSection);

		s->addWithLabel(_("CATEGORY"), category);
		s->addSaveFunc([this, category]
		{
			if (category->getSelected() != mSection)
				selectSection(category->getSelected());
		});
	}

	s->addEntry(_("SEARCH"), false, [this, s]
	{
		s->close();
		openSearch();
	});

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
		s->addOptionList(_("SORT BY"), sorts, "AppsSort", true);
	}

	s->addEntry(mList ? _("SHOW AS GRID") : _("SHOW AS LIST"), false, [this, s]
	{
		AppsView* self = this;
		s->close();
		self->mList = !self->mList;
		Settings::getInstance()->setBool("HomeAppsList", self->mList);
		Settings::getInstance()->saveFile();
		self->mScroll = self->mShownScroll = 0;
		self->relayout();
	});

	// how many apps are in a row of the grid
	std::vector<std::pair<std::string, std::string>> columnValues;
	columnValues.push_back(std::make_pair(_("AUTO"), std::string("0")));
	for (int n = 2; n <= 10; n++)
		columnValues.push_back(std::make_pair(std::to_string(n), std::to_string(n)));

	s->addOptionList(_("COLUMNS OF THE GRID"), columnValues, "AppsColumns", true);

	s->onFinalize([this]
	{
		reload(); // (the order may have changed)
		mShownScroll = mScroll;
	});

	// the same quick access as the menu of Select of the systems (the song, the screensaver, the manual, the plane mode)
	GuiMenu::addQuickAccessEntries(s, mWindow, [this] { openMenu(); });

	mWindow->pushGui(s);
}

// What edits the app that has the cursor (its data, its pictures, its own options of the runner, the shortcut on Home):
// the menu of the lists of games
void AppsView::openAppMenu()
{
	if (mItems.empty() || mSelected < 0 || mSelected >= (int)mItems.size())
		return;

	mHeld.release();
	mAppMenuOpen = true;
	mMenuPath = mItems[mSelected]->game->getPath();
	mWindow->pushGui(new GuiGameOptions(mWindow, mItems[mSelected]->game));
}

// ---------------------------------------------------------------------------------------------
// input

bool AppsView::input(InputConfig* config, Input input)
{
	// A is short (launch) or long (the menu of the app, from update())
	if (mOKButton.isShortPressed(config, input))
	{
		activate(mSelected);
		return true;
	}

	// the directions repeat while they are held, as in the game lists
	const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
	const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;

	if (dx != 0 || dy != 0)
	{
		if (input.value != 0)
		{
			mHeld.press(dx, dy);
			move(dx, dy);
		}
		else
			mHeld.release(); // (the release of a hat or an axis matches all of its directions)

		return true;
	}

	if (input.value == 0)
		return false;

	// anything else that is pressed ends the repeat
	mHeld.release();

	if (config->isMappedTo(BUTTON_OK, input))
		return true; // (it is short or long: see above and update())

	if (config->isMappedTo(BUTTON_BACK, input))
	{
		// with a search on, B goes back to all the apps first
		if (!mSearch.empty())
		{
			mSearch.clear();
			mSelected = 0;
			mScroll = mShownScroll = 0;
			fillItems();
			relayout();
			updateHelpPrompts();
			return true;
		}

		close();
		return true;
	}

	if (config->isMappedTo("y", input))
	{
		openSearch();
		return true;
	}

	if (config->isMappedTo("select", input))
	{
		openMenu();
		return true;
	}

	if (config->isMappedTo("pageup", input) || config->isMappedTo("pagedown", input))
	{
		const int step = config->isMappedTo("pagedown", input) ? 1 : -1;
		selectSection((mSection + step + (int)mSections.size()) % (int)mSections.size());
		return true;
	}

	return GuiComponent::input(config, input);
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
	prompts.push_back(HelpPrompt("select", _("OPTIONS"), [this] { openMenu(); }));
	return prompts;
}

void AppsView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	// back from the menu of an app: its name or its pictures may have changed
	if (mAppMenuOpen && mWindow->peekGui() == ViewController::get())
	{
		mAppMenuOpen = false;
		const std::string path = mMenuPath;
		mMenuPath.clear();
		reload(path);
	}

	// a picture changed while the menu was closed or the scrape went on: the apps are made again (the menu of an app
	// that is open does it when it ends)
	if (sStale && !mAppMenuOpen && mWindow->peekGui() == ViewController::get())
		reload();

	// holding A over an app opens its menu
	if (mOKButton.isLongPressed(deltaTime) && mWindow->peekGui() == ViewController::get())
	{
		openAppMenu();
		return;
	}

	// the same with a finger that stays on an app
	if (mPointer.longPress(deltaTime))
	{
		const int index = itemAt(mPointer.pressX, mPointer.pressY);
		if (index >= 0)
		{
			mSelected = index;
			mPointer.cancel();
			mWindow->releaseMouseCapture();
			openAppMenu();
			return;
		}
	}

	// a direction that is held: it goes on after a moment (and stops if something else took the input)
	mHeld.update(deltaTime, mWindow->peekGui() == ViewController::get(), [this](int dx, int dy) { move(dx, dy); });

	// the scroll goes after where it has to be: an exponential approach, the same at any frame rate
	if (std::fabs(mScroll - mShownScroll) < 0.5f)
		mShownScroll = mScroll;
	else
		mShownScroll += (mScroll - mShownScroll) * (1.0f - std::exp(-(float)deltaTime / 70.0f));
}

// ---------------------------------------------------------------------------------------------
// drawing

void AppsView::renderChips(const Transform4x4f& trans)
{
	mTitle->render(trans);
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

	Renderer::Rect view = viewport();
	Vector2f size = cell();
	const int cols = columns();

	Renderer::pushClipRect(Renderer::Rect(view.x + (int)trans.translation().x(), view.y + (int)trans.translation().y(), view.w, view.h));

	for (int i = 0; i < (int)mItems.size(); i++)
	{
		float x = view.x + (float)(i % cols) * size.x();
		float y = view.y + (float)(i / cols) * size.y() - mShownScroll;

		if (y + size.y() < view.y || y > view.y + view.h)
			continue;

		Item& item = *mItems[i];

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);

		const bool selected = i == mSelected;
		const float inset = size.y() * 0.04f;

		drawPanel(inset, inset, size.x() - 2 * inset, size.y() - 2 * inset, faintText(selected ? 0x22 : 0x12), uiRadius());
		drawVolume(mWindow, cellTrans, inset, inset, size.x() - 2 * inset, size.y() - 2 * inset, uiRadius());

		// (on a dark scheme the names are lighter than the rest of the text: they are small, and over the volume they were read worse)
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

		// the cursor goes around the app, without covering it
		if (selected)
		{
			Renderer::setMatrix(cellTrans);
			drawOutline(inset, inset, size.x() - 2 * inset, size.y() - 2 * inset, theme->Text.color, uiLine(), uiRadius());
		}
	}

	Renderer::popClipRect();
}

void AppsView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);

	drawViewBackground(mSize.x(), mSize.y());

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
	if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return -1;

	Vector2f size = cell();
	const int cols = columns();
	const int col = (int)((x - view.x) / size.x());
	const int row = (int)((y - view.y + mScroll) / size.y());
	const int index = row * cols + col;

	return (col < cols && index >= 0 && index < (int)mItems.size()) ? index : -1;
}

bool AppsView::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		mPointer.press(x, y, mScroll);
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPointer.pressed)
		return false;

	mWindow->releaseMouseCapture();

	if (mPointer.release())
	{
		const int section = sectionAt(x, y);
		if (section >= 0)
			selectSection(section);
		else
		{
			const int index = itemAt(x, y);
			if (index >= 0)
			{
				mSelected = index;
				activate(index);
			}
		}
	}

	return true;
}

void AppsView::onMouseMove(int x, int y)
{
	// a press that travels is a scroll, not a tap
	if (mPointer.drag(x, y, false, mSize.y(), mScroll))
	{
		clampScroll();
		mShownScroll = mScroll; // (it goes with the finger)
	}
}

bool AppsView::onMouseWheel(int delta)
{
	mScroll -= delta * cell().y() * 0.5f;
	clampScroll();
	return true;
}
