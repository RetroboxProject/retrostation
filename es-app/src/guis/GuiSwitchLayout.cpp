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

	// The sizes of the help strip, as the overlay has them (fractions of its unit)
	const float HELP_HEIGHT = 0.0683f;
	const float HELP_GLYPH = 0.0268f;
	const float HELP_GAP = 0.0098f;
	const float HELP_SPACE = 0.0244f;
	const float BORDER = 0.0037f;

	std::string sentenceCase(const std::string& label)
	{
		std::string text = Utils::String::toLower(label);
		if (!text.empty() && (unsigned char)text[0] < 0x80)
			text[0] = (char)toupper((unsigned char)text[0]);

		return text;
	}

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
	  mCursor(0), mScroll(0), mShown(-1), mWanted(0), mWaited(0), mHeld(0), mHeldTime(0)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();
	const float unit = UiMetrics::unit();

	mLine = std::max(1.0f, std::round(unit / 540.0f));
	mBorder = std::max(2.0f, std::round(unit * BORDER));
	mHelpH = std::round(unit * HELP_HEIGHT);

	mMargin = std::round(w * 0.045f);
	mHeaderH = std::round(h * 0.14f);
	mNavW = std::round(w * 0.31f);
	mPaneX = mMargin + mNavW + std::round(w * 0.03f);
	mPaneW = w - mPaneX - mMargin;

	mHelpTop = h - std::round(h * 0.015f) - mHelpH;
	mNavTop = mHeaderH + std::round(h * 0.03f);
	mNavBottom = mHelpTop - mLine - std::round(h * 0.02f);

	auto font = ThemeData::getMenuTheme()->Text.font;
	mRowH = std::max(std::round(h * 0.085f), std::round(UiMetrics::medium() * 2.3f));
	(void)font;
	mIconSize = std::round(UiMetrics::medium() * 1.3f);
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
	auto theme = ThemeData::getMenuTheme();

	auto font = UiMetrics::atLeast(theme->Title.font, std::round(UiMetrics::unit() * 0.028f * 1.2f));
	mTitle = std::make_shared<TextComponent>(mWindow, mTitleText, font, theme->Text.color);
	mTitle->setVerticalAlignment(ALIGN_CENTER);
	mTitle->setPosition(mMargin, 0);
	mTitle->setSize((float)Renderer::getScreenWidth() * 0.6f, mHeaderH - mLine);

	for (auto& entry : mEntries)
	{
		const float padding = std::round(mRowH * 0.4f);
		const float icons = entry.icon != nullptr ? mIconSize + std::round(padding * 0.6f) : 0;
		entry.label->setSize(mNavW - 2 * padding - icons, mRowH);
	}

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

void SwitchLayout::update(int deltaTime)
{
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

	for (int i = mScroll; i < (int)mEntries.size() && i < mScroll + visible; i++)
	{
		const float y = mNavTop + (i - mScroll) * mRowH;

		if (i == mCursor)
		{
			Renderer::setMatrix(trans);
			Renderer::drawRect(mMargin, y, mNavW, mRowH, faintText(0x1A));

			// the border is thick and of the color that marks the selection, and fainter when the settings have the focus
			unsigned int color = menuSelectionColor();
			if (mFocusPane)
				color = (color & 0xFFFFFF00) | ((color & 0xFF) / 3);

			drawFrame(mMargin, y, mNavW, mRowH, mBorder, color);
		}

		auto label = mEntries[i].label;
		float x = mMargin + padding;

		if (mEntries[i].icon != nullptr)
		{
			auto icon = mEntries[i].icon;
			icon->setColorShift(i == mCursor && !mFocusPane ? menuSelectionTextColor() : ThemeData::getMenuTheme()->Text.color);
			icon->setPosition(x, y + std::round((mRowH - mIconSize) / 2.0f));
			icon->render(trans);
			x += mIconSize + std::round(padding * 0.6f);
		}

		label->setPosition(x, y);
		label->setColor(i == mCursor && !mFocusPane ? menuSelectionTextColor() : ThemeData::getMenuTheme()->Text.color);
		label->render(trans);
	}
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

// The help is drawn here, under a separator and to the right, with the sizes of the overlay
void SwitchLayout::updateHelp()
{
	const auto prompts = helpPrompts();

	std::string key;
	for (const auto& prompt : prompts)
		key += prompt.first + "\x1f" + prompt.second + "\x1e";

	if (key == mHelpKey)
		return;

	mHelpKey = key;
	mHelp.clear();

	const float unit = UiMetrics::unit();
	const float glyph = std::round(unit * HELP_GLYPH);
	const float gap = std::round(unit * HELP_GAP);

	auto theme = ThemeData::getMenuTheme();
	auto font = UiMetrics::atLeast(theme->TextSmall.font, UiMetrics::small());
	const unsigned int color = theme->Text.color;

	HelpStyle style;

	for (const auto& prompt : prompts)
	{
		HelpItem item;

		std::string label = sentenceCase(prompt.second);
		const float textWidth = std::ceil(font->sizeText(label).x());

		auto icon = style.iconMap.find(prompt.first);
		if (icon != style.iconMap.cend() && !icon->second.empty())
		{
			item.glyph = std::make_shared<ImageComponent>(mWindow);
			item.glyph->setImage(icon->second);
			item.glyph->setMaxSize(glyph, glyph);
			item.glyph->setColorShift(color);
		}

		item.text = std::make_shared<TextComponent>(mWindow, label, font, color);
		item.text->setVerticalAlignment(ALIGN_CENTER);
		item.text->setSize(textWidth + 2, mHelpH);

		item.width = (item.glyph != nullptr ? glyph + gap : 0) + textWidth;
		mHelp.push_back(item);
	}
}

void SwitchLayout::renderHelp(const Transform4x4f& trans)
{
	updateHelp();

	const float w = (float)Renderer::getScreenWidth();
	const float unit = UiMetrics::unit();
	const float glyph = std::round(unit * HELP_GLYPH);
	const float gap = std::round(unit * HELP_GAP);
	const float space = std::round(unit * HELP_SPACE);

	Renderer::setMatrix(trans);
	Renderer::drawRect(mMargin, mHelpTop - mLine, w - 2 * mMargin, mLine, faintText(0x40));

	float used = 0;
	for (size_t i = 0; i < mHelp.size(); i++)
		used += mHelp[i].width + (i > 0 ? space : 0);

	float x = w - mMargin - used;
	for (auto& item : mHelp)
	{
		if (item.glyph != nullptr)
		{
			item.glyph->setPosition(x, mHelpTop + std::round((mHelpH - glyph) / 2.0f));
			item.glyph->render(trans);
			x += glyph + gap;
		}

		item.text->setPosition(x, mHelpTop);
		item.text->render(trans);
		x += item.width - (item.glyph != nullptr ? glyph + gap : 0) + space;
	}
}

void SwitchLayout::render(const Transform4x4f& trans)
{
	const float w = (float)Renderer::getScreenWidth();
	const float h = (float)Renderer::getScreenHeight();

	Renderer::setMatrix(trans);

	// the panel of the menus of the theme (the plain white of a theme that has none counts as dark, as it does everywhere)
	Renderer::drawRect(0, 0, w, h, menuPanelColor() | 0xFF);

	// the title, over a separator
	if (mTitle != nullptr)
		mTitle->render(trans);

	Renderer::setMatrix(trans);
	Renderer::drawRect(mMargin, mHeaderH - mLine, w - 2 * mMargin, mLine, faintText(0x40));

	renderNav(trans);

	if (!mPanes.empty())
	{
		placePane();
		paneList()->render(trans);
	}

	renderHelp(trans);
}
