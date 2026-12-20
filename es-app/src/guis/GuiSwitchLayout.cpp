#include "guis/GuiSwitchLayout.h"

#include "guis/GuiSettings.h"
#include "renderers/Renderer.h"
#include "views/MainTabs.h"
#include "utils/StringUtil.h"
#include "HelpStyle.h"
#include "ThemeData.h"
#include "Settings.h"
#include "Window.h"
#include "UiMetrics.h"
#include "LocaleES.h"
#include <algorithm>
#include <map>

namespace
{
	// The sections whose settings are only shown by highlighting them: the ones that build a plain list of settings and
	// do nothing else (the others, as the network ones, scan or change things when they are built)
	bool isPreviewable(const std::string& icon, bool arrow)
	{
		return arrow && (icon == "iconUI" || icon == "iconSound" || icon == "iconAdvanced" || icon == "iconSystem" || icon == "iconGames");
	}

	const int PREVIEW_DELAY = 140; // ms to wait for the cursor to stop before building what it is over
	const int REPEAT_DELAY = 400;
	const int REPEAT_EVERY = 100;

	const int SLIDE_TIME = 200; // ms of the move between the sections and the settings

	// What each entry of the main menu is drawn with when the theme has no icon of its own for it
	std::string defaultIcon(const std::string& name)
	{
		static const std::map<std::string, std::string> icons =
		{
			{ "iconGame", ":/menu/play.svg" }, { "iconHome", ":/home.svg" }, { "iconGames", ":/menu/games.svg" },
			{ "iconControllers", ":/menu/controllers.svg" }, { "iconUI", ":/menu/ui.svg" }, { "iconSound", ":/menu/sound.svg" },
			{ "iconNetwork", ":/menu/network.svg" }, { "iconAdvanced", ":/menu/collections.svg" }, { "iconScraper", ":/menu/scraper.svg" },
			{ "iconCloud", ":/cloud.svg" }, { "iconUpdates", ":/menu/updates.svg" }, { "iconSystem", ":/menu/system.svg" },
			{ "iconQuit", ":/menu/quit.svg" }
		};

		auto it = icons.find(name);
		return it == icons.cend() ? "" : it->second;
	}

	// The settings in the panel are drawn with the text as big as the one of the sections: while their rows are built, the fonts
	// of the menus are at least the ones of the overlay (the rows keep the font they are built with)
	class BiggerFonts
	{
	public:
		BiggerFonts() : mTheme(ThemeData::getMenuTheme())
		{
			mText = mTheme->Text.font;
			mSmall = mTheme->TextSmall.font;
			mGroup = mTheme->Group.font;

			mTheme->Text.font = UiMetrics::atLeast(mText, UiMetrics::medium());
			mTheme->TextSmall.font = UiMetrics::atLeast(mSmall, UiMetrics::small());
			mTheme->Group.font = UiMetrics::atLeast(mGroup, UiMetrics::small());
		}

		~BiggerFonts()
		{
			mTheme->Text.font = mText;
			mTheme->TextSmall.font = mSmall;
			mTheme->Group.font = mGroup;
		}

	private:
		std::shared_ptr<ThemeData::ThemeMenu> mTheme;
		std::shared_ptr<Font> mText, mSmall, mGroup;
	};

	void drawFrame(float x, float y, float w, float h, float t, unsigned int color)
	{
		Renderer::drawRect(x, y, w, t, color);
		Renderer::drawRect(x, y + h - t, w, t, color);
		Renderer::drawRect(x, y + t, t, h - 2 * t, color);
		Renderer::drawRect(x + w - t, y + t, t, h - 2 * t, color);
	}
}

bool SwitchLayout::enabled()
{
	return Settings::getInstance()->getBool("SwitchMenus");
}

SwitchLayout::Capture::Capture(SwitchLayout* layout, bool everything) : mLayout(layout)
{
	mPrevious = layout->mWindow->getPushCapture();
	mPreviousEverything = layout->mCapturingEverything;

	layout->mCapturingEverything = everything;
	layout->mWindow->setPushCapture([layout](GuiComponent* gui) { return layout->capture(gui); });
}

SwitchLayout::Capture::~Capture()
{
	mLayout->mWindow->setPushCapture(mPrevious);
	mLayout->mCapturingEverything = mPreviousEverything;
}

SwitchLayout::SwitchLayout(Window* window, GuiComponent* owner)
	: mWindow(window), mOwner(owner), mTouched(false), mFocusPane(false), mInInput(false), mCapturingEverything(false),
	  mCursor(0), mScroll(0), mShown(-1), mWanted(0), mWaited(0), mHeld(0), mHeldTime(0), mStyle(window), mSlide(0)
{
	const float w = (float)Renderer::getScreenWidth();

	mLine = mStyle.line;
	mBorder = mStyle.border;
	mMargin = mStyle.margin;
	mHeaderH = mStyle.headerH;
	mNavTop = mStyle.top;
	mNavBottom = mStyle.bottom;
	mRowH = mStyle.rowH;
	mIconSize = std::round(UiMetrics::medium() * 1.3f);

	// the sections are wide while they are the ones that move and narrower when a section's settings are
	mNavWide = std::round(w * 0.31f);
	mNavNarrow = std::round(w * 0.22f);
	mNavW = mNavWide;
	mPaneX = mMargin + mNavW + std::round(w * 0.03f);
	mPaneW = w - mPaneX - mMargin;
}

SwitchLayout::~SwitchLayout()
{
	closePanes();

	for (auto gui : mDiscard)
		delete gui;
}

void SwitchLayout::addEntry(const std::string& name, bool arrow, const std::function<void()>& func, const std::string& iconName)
{
	auto theme = ThemeData::getMenuTheme();

	// (the font of the menus of the theme, at least as big as the overlay has its text)
	auto font = UiMetrics::atLeast(theme->Text.font, UiMetrics::medium());

	Entry entry;
	entry.name = name;
	entry.func = func;
	entry.arrow = arrow;
	entry.preview = isPreviewable(iconName, arrow);
	entry.label = std::make_shared<TextComponent>(mWindow, name, font, theme->Text.color);
	entry.label->setVerticalAlignment(ALIGN_CENTER);
	if (EsLocale::isRTL())
		entry.label->setHorizontalAlignment(ALIGN_RIGHT);

	std::string iconPath = theme->getMenuIcon(iconName);
	if (iconPath.empty())
		iconPath = defaultIcon(iconName);

	if (!iconPath.empty())
	{
		entry.icon = std::make_shared<ImageComponent>(mWindow, true);
		entry.icon->setImage(iconPath);
		entry.icon->setColorShift(theme->Text.color);
		entry.icon->setResize(0, mIconSize);
	}

	mEntries.push_back(entry);
}

void SwitchLayout::finish()
{
	mStyle.setTitle(mTitleText);

	for (auto& entry : mEntries)
		entry.label->setSize(0, mRowH); // (as wide as the text: what does not fit is cut)

	mWanted = 0;
	showSection(0);
}

std::shared_ptr<ComponentList> SwitchLayout::paneList() const
{
	if (mPanes.empty())
		return nullptr;

	return mPanes.back()->getMenu().getList();
}

// Only the first page of a section goes to the panel: the ones it opens go over everything, except when the section
// itself is replaced by another (it closes and opens its own again, as the ones that reload themselves do)
bool SwitchLayout::capture(GuiComponent* gui)
{
	GuiSettings* settings = dynamic_cast<GuiSettings*>(gui);
	if (settings == nullptr)
	{
		// (what is not a list of settings, as a question, is not for the panel: when only looking, it is not wanted at all.
		// It is deleted later, as who pushed it may still use it)
		if (!mCapturingEverything)
			return false;

		mDiscard.push_back(gui);
		return true;
	}

	if (!mPanes.empty())
		return false;

	mPanes.push_back(settings);
	settings->setOnDestroy([this](GuiSettings* destroyed)
	{
		auto it = std::find(mPanes.begin(), mPanes.end(), destroyed);
		if (it == mPanes.end())
			return;

		mPanes.erase(it);

		if (!mInInput) // (inside of an input, what replaces it may be coming)
			focusPane(false);
	});

	settings->onShow();

	placePane();
	focusPane(mFocusPane);
	return true;
}

void SwitchLayout::placePane()
{
	auto list = paneList();
	if (list == nullptr)
		return;

	const Vector2f size(mPaneW, mNavBottom - mNavTop);

	list->setMinRowHeight(mRowH);

	// (the menu of the settings lays its list out again when it changes, so this is also done on each frame)
	if (list->getSize() != size)
		list->setSize(size);

	if (list->getPosition().x() != mPaneX || list->getPosition().y() != mNavTop)
		list->setPosition(mPaneX, mNavTop);
}

void SwitchLayout::focusPane(bool pane)
{
	auto list = paneList();

	mFocusPane = pane && list != nullptr;
	mHeld = 0;

	if (mFocusPane)
		list->onFocusGained();
	else if (list != nullptr)
		list->onFocusLost();

	mOwner->updateHelpPrompts();
}

void SwitchLayout::closePanes()
{
	while (!mPanes.empty())
		popPane();

	mTouched = false;
}

// What was not touched is thrown away as it was shown (nothing to save, and nothing that follows from a change);
// what was is closed as the menus are, with B
void SwitchLayout::popPane()
{
	GuiSettings* settings = mPanes.back();
	mPanes.pop_back();
	settings->setOnDestroy(nullptr);

	if (mTouched)
		settings->close();
	else
	{
		settings->setSave(false);
		delete settings;
	}
}

void SwitchLayout::showSection(int index)
{
	closePanes();
	mFocusPane = false;
	mShown = index;

	if (index < 0 || index >= (int)mEntries.size() || !mEntries[index].preview)
		return;

	BiggerFonts fonts;
	Capture capture(this, true);
	mEntries[index].func();
}

// A section that is not shown by highlighting it, built when it is accepted
void SwitchLayout::openSection(int index)
{
	closePanes();
	mFocusPane = false;
	mShown = index;

	{
		BiggerFonts fonts;
		Capture capture(this, false);
		mEntries[index].func();
	}

	mTouched = true;
	if (!mPanes.empty())
		focusPane(true);
}

void SwitchLayout::moveCursor(int amount)
{
	const int count = (int)mEntries.size();
	if (count == 0)
		return;

	mCursor = (mCursor + amount + count) % count;
	mWanted = mCursor;
	mWaited = 0;

	const int visible = std::max(1, (int)((mNavBottom - mNavTop) / mRowH));
	if (mCursor < mScroll)
		mScroll = mCursor;
	else if (mCursor >= mScroll + visible)
		mScroll = mCursor - visible + 1;
}

bool SwitchLayout::input(InputConfig* config, Input input)
{
	// (a release of the d-pad or of a stick does not always tell which direction it was: any release stops the repeat)
	if (input.value == 0)
		mHeld = 0;

	if (mFocusPane)
	{
		if (config->isMappedTo(BUTTON_BACK, input))
		{
			if (input.value == 0)
				return true;

			// back to the sections, with what was changed saved and the section shown again as it is now
			const int shown = mShown;
			closePanes();
			showSection(shown);
			focusPane(false);
			return true;
		}

		if (config->isMappedTo("start", input))
			return false;

		auto list = paneList();
		if (list == nullptr)
		{
			focusPane(false);
			return true;
		}

		mTouched = true;

		bool handled;
		{
			BiggerFonts fonts;
			Capture capture(this, false);
			mInInput = true;
			handled = list->input(config, input);
			mInInput = false;
		}

		// (the page was closed and nothing took its place)
		if (mFocusPane && mPanes.empty())
			focusPane(false);

		return handled;
	}

	if (config->isMappedLike("up", input) || config->isMappedLike("down", input))
	{
		const int direction = config->isMappedLike("up", input) ? -1 : 1;
		if (input.value != 0)
		{
			moveCursor(direction);
			mHeld = direction;
			mHeldTime = 0;
		}
		else if (mHeld == direction)
			mHeld = 0;

		return true;
	}

	if (input.value != 0 && (config->isMappedTo(BUTTON_OK, input) || config->isMappedLike("right", input)))
	{
		const int index = mCursor;

		if (index >= 0 && index < (int)mEntries.size())
		{
			const Entry& entry = mEntries[index];

			if (entry.preview)
			{
				if (mShown != index)
					showSection(index);

				if (paneList() != nullptr)
					focusPane(true);
			}
			else if (entry.arrow && config->isMappedTo(BUTTON_OK, input) && entry.func != nullptr)
				openSection(index);
			else if (config->isMappedTo(BUTTON_OK, input) && entry.func != nullptr)
				entry.func(); // (an action: it can delete the menu, so nothing is touched after it)
		}

		return true;
	}

	return false;
}

void SwitchLayout::updateSlide(int deltaTime)
{
	const float target = mFocusPane ? 1.0f : 0.0f;
	const float step = (float)deltaTime / SLIDE_TIME;

	if (mSlide < target)
		mSlide = std::min(target, mSlide + step);
	else if (mSlide > target)
		mSlide = std::max(target, mSlide - step);

	const float w = (float)Renderer::getScreenWidth();
	const float e = mSlide * mSlide * (3.0f - 2.0f * mSlide);

	mNavW = std::round(mNavWide + (mNavNarrow - mNavWide) * e);
	mPaneX = mMargin + mNavW + std::round(w * 0.03f);
	mPaneW = w - mPaneX - mMargin;
}

void SwitchLayout::update(int deltaTime)
{
	updateSlide(deltaTime);

	for (auto gui : mDiscard)
		delete gui;

	mDiscard.clear();

	if (mHeld != 0 && !mFocusPane)
	{
		mHeldTime += deltaTime;
		while (mHeldTime >= REPEAT_DELAY + REPEAT_EVERY)
		{
			mHeldTime -= REPEAT_EVERY;
			moveCursor(mHeld);
		}
	}

	// the section is built when the cursor stops, not on each entry it goes through
	if (mWanted != mShown && !mFocusPane)
	{
		mWaited += deltaTime;
		if (mWaited >= PREVIEW_DELAY)
			showSection(mWanted);
	}

	if (!mPanes.empty())
	{
		BiggerFonts fonts;
		Capture capture(this, false);
		mInInput = true; // (what the page does by itself, as reloading, can replace it)
		mPanes.back()->update(deltaTime);
		mInInput = false;

		if (mFocusPane && mPanes.empty())
			focusPane(false);
	}
}

void SwitchLayout::renderNav(const Transform4x4f& trans)
{
	const float padding = std::round(mRowH * 0.4f);
	const int visible = std::max(1, (int)((mNavBottom - mNavTop) / mRowH));
	auto theme = ThemeData::getMenuTheme();

	// (what does not fit when the sections are narrower is cut)
	const Vector3f offset = trans.translation();
	Renderer::pushClipRect(Vector2i((int)(offset.x() + mMargin), (int)(offset.y() + mNavTop)), Vector2i((int)mNavW, (int)(mNavBottom - mNavTop)));

	for (int i = mScroll; i < (int)mEntries.size() && i < mScroll + visible; i++)
	{
		const float y = mNavTop + (i - mScroll) * mRowH;
		const bool active = i == mCursor && !mFocusPane;

		if (i == mCursor)
		{
			Renderer::setMatrix(trans);

			// solid while the sections are the ones that move; an outline when it is the settings
			if (active)
				Renderer::drawRect(mMargin, y, mNavW, mRowH, menuSelectionColor());
			else
				drawFrame(mMargin, y, mNavW, mRowH, mBorder, menuSelectionColor());
		}

		const unsigned int color = active ? menuSelectionTextColor() : theme->Text.color;

		auto label = mEntries[i].label;
		float x = mMargin + padding;

		if (mEntries[i].icon != nullptr)
		{
			auto icon = mEntries[i].icon;
			icon->setColorShift(color);
			icon->setPosition(x, y + std::round((mRowH - mIconSize) / 2.0f));
			icon->render(trans);
			x += mIconSize + std::round(padding * 0.6f);
		}

		label->setColor(color);
		label->setPosition(x, y);
		label->render(trans);
	}

	Renderer::popClipRect();
}

std::vector<HelpPrompt> SwitchLayout::helpPrompts()
{
	std::vector<HelpPrompt> prompts;

	if (mFocusPane && paneList() != nullptr)
	{
		prompts = paneList()->getHelpPrompts();
		prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	}
	else
	{
		prompts.push_back(HelpPrompt("up/down", _("CHOOSE")));
		prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));
		prompts.push_back(HelpPrompt("start", _("CLOSE")));
	}

	return prompts;
}

void SwitchLayout::render(const Transform4x4f& trans)
{
	mStyle.renderFrame(trans);

	renderNav(trans);

	if (!mPanes.empty())
	{
		placePane();
		paneList()->render(trans);
	}

	mStyle.renderHelp(trans, helpPrompts());
}
