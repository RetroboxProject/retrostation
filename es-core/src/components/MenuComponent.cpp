#include "components/MenuComponent.h"
#include <map>
#include "UiMetrics.h"
#include "resources/IconFont.h"
#include "Window.h"
#include "components/ButtonComponent.h"
#include "components/ImageComponent.h"
#include "components/MultiLineMenuEntry.h"
#include "TextToSpeech.h"

#define BUTTON_GRID_VERT_PADDING  (Renderer::getScreenHeight()*0.0296296)
#define BUTTON_GRID_HORIZ_PADDING (Renderer::getScreenWidth()*0.0094)

#define TITLE_HEIGHT (mTitle->getFont()->getLetterHeight() + (mSubtitle ? TITLE_WITHSUB_VERT_PADDING : TITLE_VERT_PADDING) + (mSubtitle ? mSubtitle->getSize().y() + SUBTITLE_VERT_PADDING : 0))

// The menus that take the whole screen are pages laid out as the settings of a Switch, with the fonts and the colors of the theme:
// the title and the help over darker bands and the list between them, where UiMetrics says for all the screens. The title starts at
// the margin, and the names of the groups and the entries a padding further in.
static float windowPadding() { return Renderer::getScreenWidth() * 0.012f; } // (of the title)
static float pageGap() { return std::round(Renderer::getScreenHeight() * 0.02f); }

// What the entries of the menus are drawn with when the theme has no icon of its own for them
static std::string defaultMenuIcon(const std::string& name)
{
	static const std::map<std::string, std::string> icons =
	{
		{ "iconGame", ":/icons/play-large-fill.svg" }, { "iconGames", ":/icons/dice-fill.svg" },
		{ "iconControllers", ":/icons/retrobox-gamepad.svg" }, { "iconUI", ":/icons/palette-fill.svg" }, { "iconSound", ":/icons/volume-up-fill.svg" },
		{ "iconNetwork", ":/icons/signal-wifi-fill.svg" }, { "iconAdvanced", ":/icons/book-2-fill.svg" }, { "iconScraper", ":/icons/camera-fill.svg" },
		{ "iconAccounts", ":/icons/at-line.svg" }, { "iconUpdates", ":/icons/loop-right-line.svg" }, { "iconSystem", ":/icons/retrobox-settings.svg" }, { "iconDevice", ":/icons/computer-line.svg" },
		{ "iconQuit", ":/icons/retrobox-log-out.svg" }, { "iconShutdown", ":/icons/retrobox-shut-down.svg" }, { "iconFastShutdown", ":/icons/retrobox-shut-down.svg" }, { "iconRestart", ":/icons/restart-line.svg" },
		{ "iconAndroid", ":/icons/simpleicons-android.svg" }
	};

	auto it = icons.find(name);
	return it == icons.cend() ? "" : it->second;
}

MenuComponent::MenuComponent(Window* window, 
	const std::string& title, const std::shared_ptr<Font>& titleFont,
	const std::string& subTitle, bool tabbedUI) 
	: GuiComponent(window),
	mBackground(window), mGrid(window, Vector2i(1, 4)), mTabIndex(0),
	mPageStyle(Renderer::ScreenSettings::fullScreenMenus())
{
	if (tabbedUI)
	{
		// Tabs
		mTabs = std::make_shared<ComponentTab>(mWindow);
		mTabs->setCursorChangedCallback([&](const CursorState& /*state*/)
			{
				int idx = mTabs->getCursorIndex();
				if (mTabIndex != idx)
				{
					mTabIndex = idx;
					OnTabChanged(idx);					
				}
			});
	}

	mMaxHeight = 0;

	auto theme = ThemeData::getMenuTheme();

	addChild(&mBackground);
	addChild(&mGrid);

	mGrid.setZIndex(10);

	mBackground.setImagePath(theme->Background.path, false);
	mBackground.setEdgeColor(theme->Background.color);
	mBackground.setCenterColor(theme->Background.centerColor);
	mBackground.setCornerSize(theme->Background.cornerSize);
	mBackground.setPostProcessShader(theme->Background.menuShader);
	mBackground.setZIndex(2);

	// set up title
	mTitle = std::make_shared<TextComponent>(mWindow);
	mTitle->setColor(theme->Title.color); // 0x555555FF

	if (theme->Title.selectorColor != 0x555555FF)
	{
		mTitle->setBackgroundColor(theme->Title.selectorColor);
		mTitle->setRenderBackground(true);
	}

	mHeaderGrid = std::make_shared<ComponentGrid>(mWindow, Vector2i(2, 2));
	mHeaderGrid->setColWidthPerc(0, 1);
	mHeaderGrid->setColWidthPerc(1, 0);

	mHeaderGrid->setEntry(mTitle, Vector2i(0, 0), false, true);

	setTitle(title, theme->Title.font); //  titleFont
	setSubTitle(subTitle);

	mGrid.setEntry(mHeaderGrid, Vector2i(0, 0), false, true, Vector2i(1, 1), mTabs == nullptr ? GridFlags::BORDER_BOTTOM : GridFlags::BORDER_NONE);
	//mGrid.setEntry(mTitle, Vector2i(0, 0), false);

	mGrid.setUnhandledInputCallback([this](InputConfig* config, Input input) -> bool {
		if (config->isMappedLike("down", input)) {
			mGrid.setCursorTo(mList);
			mList->setCursorIndex(0);
			return true;
		}
		if (config->isMappedLike("up", input)) {
			mList->setCursorIndex(mList->size() - 1);
			if (mButtons.size()) {
				mGrid.moveCursor(Vector2i(0, 1));
			}
			else {
				mGrid.setCursorTo(mList);
			}
			return true;
		}
		return false;
	});

	// set up list which will never change (externally, anyway)
	mList = std::make_shared<ComponentList>(mWindow);

	if (mTabs != nullptr)
		mGrid.setEntry(mTabs, Vector2i(0, 1), false, true, Vector2i(1, 1), mPageStyle ? GridFlags::BORDER_NONE : GridFlags::BORDER_BOTTOM); // (the list of a page has its own)

	mGrid.setEntry(mList, Vector2i(0, 2), true);

	updateGrid();
	applyPageStyle();
	updateSize();

	mGrid.resetCursor();
}

void MenuComponent::applyPageStyle()
{
	const Alignment alignment = !mPageStyle ? ALIGN_CENTER : EsLocale::isRTL() ? ALIGN_RIGHT : ALIGN_LEFT;

	for (auto& text : { mTitle, mSubtitle })
		if (text != nullptr)
		{
			text->setHorizontalAlignment(alignment);
			text->setPadding(mPageStyle ? Vector4f::Zero() : Vector4f(windowPadding(), 0.0f, windowPadding(), 0.0f));
		}

	mTitle->setVisible(!mPageStyle);
	if (mPageStyle && mSubtitle != nullptr && !EsLocale::isRTL())
		mSubtitle->setPadding(Vector4f(UiMetrics::titleLeft(true) - UiMetrics::pageMargin(), 0, 0, 0)); // (under the title)
	updateTitleRows();

	mBackground.setVisible(!mPageStyle); // (the panel of a page is flat)

	mList->setRowMetrics(UiMetrics::rowPadding(), UiMetrics::rowHeight(), mPageStyle ? UiMetrics::pageMargin() : 0.0f);
}

float MenuComponent::getTitleHeight() const
{
	if (!mPageStyle)
		return TITLE_HEIGHT;

	return std::round(UiMetrics::pageTop() + (mSubtitle != nullptr ? mSubtitleHeight + pageGap() : 0.0f));
}

// The part of the header that is the title, over the subtitle
void MenuComponent::updateTitleRows()
{
	const float title = mPageStyle ? UiMetrics::pageTop() : mTitle->getFont()->getLetterHeight() + TITLE_WITHSUB_VERT_PADDING;

	mHeaderGrid->setRowHeightPerc(0, mSubtitle != nullptr ? title / getTitleHeight() : 1);
	mHeaderGrid->setRowHeightPerc(1, 0);
}

void MenuComponent::setPageStyle(bool enabled)
{
	if (mPageStyle == enabled)
		return;

	mPageStyle = enabled;
	applyPageStyle();
	updateSize();
}

bool MenuComponent::input(InputConfig* config, Input input)
{	
	if (mTabs != nullptr && mTabs->size() && mGrid.getSelectedComponent() != mButtonGrid && (config->isMappedLike("left", input) || config->isMappedLike("right", input)))
	{
		bool ret = mTabs->input(config, input);

		if (input.type != TYPE_HAT || input.value != 0) 
			return ret;

		// continue processing if the HAT value was reset to 0
	}

	if (GuiComponent::input(config, input))
		return true;

	return false;
}

void MenuComponent::addTab(const std::string label, const std::string value, bool setCursorHere)
{
	if (mTabs != nullptr)
		mTabs->addTab(label, value, setCursorHere);
}

// The theme may change with the menu open (its options are in one): the list takes its colors as it draws, the rest here
void MenuComponent::followTheme()
{
	const auto& theme = ThemeData::getMenuTheme();
	if (theme == mTheme)
		return;

	mTheme = theme;
	mTitle->setColor(theme->Title.color);
	if (mSubtitle != nullptr)
		mSubtitle->setColor(theme->TextSmall.color);
	mList->followTheme();
}

void MenuComponent::render(const Transform4x4f& parentTrans)
{
	followTheme();
	GuiComponent::render(parentTrans);
}

void MenuComponent::addMenuIcon(Window* window, ComponentListRow& row, const std::string& iconName)
{
	if (iconName.empty())
		return;
		
	auto theme = ThemeData::getMenuTheme();

	std::string iconPath = IconFont::isIcon(iconName) ? iconName : theme->getMenuIcon(iconName);

	// a page has icons whatever the theme; in a window, only if the theme draws them (it does not know all of the entries)
	if (iconPath.empty() && (Renderer::ScreenSettings::fullScreenMenus() || !theme->getMenuIcon("iconQuit").empty()))
		iconPath = defaultMenuIcon(iconName);

	if (!iconPath.empty())
	{
		// icon
		auto icon = std::make_shared<ImageComponent>(window, true);
		icon->setImage(iconPath);
		icon->setColorShift(theme->Text.color);
		icon->setResize(0, std::round(theme->Text.font->getLetterHeight() * (Renderer::ScreenSettings::fullScreenMenusOption() ? 1.7f : 1.25f))); // (over the letters, but inside their line; less in the lower rows of a window)
		row.addElement(icon, false);

		// spacer between icon and text
		auto spacer = std::make_shared<GuiComponent>(window);
		spacer->setSize(std::round(theme->Text.font->getLetterHeight() * 0.85f), 0);
		row.addElement(spacer, false);

		return;
	}

	std::string label;
	if (iconName == "audio")
		label = _U("\uf028");
	else if (iconName == "keyboard")
		label = _U("\uf11c");
	else if (iconName == "joystick")
		label = _U("\uf11b");
	else if (iconName == "mouse")
		label = _U("\uf124");
	else if (iconName == "unknown")
		label = _U("\uf1de");
	
	if (!label.empty())
	{
		auto text = std::make_shared<TextComponent>(window, label, theme->Text.font, theme->Text.color, ALIGN_CENTER);
		row.addElement(text, false);

		// spacer between icon and text
		auto spacer = std::make_shared<GuiComponent>(window);
		spacer->setSize(10, 0);
		row.addElement(spacer, false);
	}
}

void MenuComponent::addWithLabel(const std::string& label, const std::shared_ptr<GuiComponent>& comp, const std::function<void()>& func, const std::string& iconName, bool setCursorHere)
{
	auto theme = ThemeData::getMenuTheme();

	ComponentListRow row;

	addMenuIcon(mWindow, row, iconName);

	auto text = std::make_shared<TextComponent>(mWindow, Utils::String::toUpper(label), theme->Text.font, theme->Text.color);
	row.addElement(text, true);

	if (EsLocale::isRTL())
		text->setHorizontalAlignment(Alignment::ALIGN_RIGHT);

	if (comp != nullptr)
		row.addElement(comp, false);

	if (func != nullptr)
		row.makeAcceptInputHandler(func);

	addRow(row, setCursorHere);
}

void MenuComponent::addWithDescription(const std::string& label, const std::string& description, const std::shared_ptr<GuiComponent>& comp, const std::function<void()>& func, const std::string& iconName, bool setCursorHere, bool multiLine, const std::string& userData, bool doUpdateSize)
{
	auto theme = ThemeData::getMenuTheme();

	ComponentListRow row;

	addMenuIcon(mWindow, row, iconName);

	if (!description.empty())
	{
		if (!multiLine)
			mList->setUpdateType(ComponentListFlags::UpdateType::UPDATE_ALWAYS);			

		row.addElement(std::make_shared<MultiLineMenuEntry>(mWindow, Utils::String::toUpper(label), description, multiLine), true);
	}
	else {
	  auto entry = std::make_shared<TextComponent>(mWindow, Utils::String::toUpper(label), theme->Text.font, theme->Text.color);
	  if (EsLocale::isRTL())
	    entry->setHorizontalAlignment(Alignment::ALIGN_RIGHT);
	  row.addElement(entry, true);
	}

	if (comp != nullptr)
		row.addElement(comp, false);

	if (func != nullptr)
		row.makeAcceptInputHandler(func);


	addRow(row, setCursorHere, doUpdateSize, userData);
}

void MenuComponent::addEntry(const std::string& name, bool add_arrow, const std::function<void()>& func, const std::string& iconName, bool setCursorHere, bool onButtonRelease, const std::string& userData, bool doUpdateSize)
{
	auto theme = ThemeData::getMenuTheme();
	std::shared_ptr<Font> font = theme->Text.font;
	unsigned int color = theme->Text.color;

	// populate the list
	ComponentListRow row;

	addMenuIcon(mWindow, row, iconName);

	auto text = std::make_shared<TextComponent>(mWindow, name, font, color);
	row.addElement(text, true);

	if (EsLocale::isRTL())
		text->setHorizontalAlignment(Alignment::ALIGN_RIGHT);

	if (add_arrow)
	{
		auto arrow = makeArrow(mWindow);

		if (EsLocale::isRTL())
			arrow->setFlipX(true);

		row.addElement(arrow, false);
	}

	if (func != nullptr)
		row.makeAcceptInputHandler(func, onButtonRelease);

	addRow(row, setCursorHere, doUpdateSize, userData);
}

void MenuComponent::setTitle(const std::string& title, const std::shared_ptr<Font>& font)
{
	mTitle->setText(Utils::String::toUpper(title));
	
	if (font != nullptr)
		mTitle->setFont(font);

	mTitle->scrollIfLong();
}

void MenuComponent::setTitleImage(std::shared_ptr<ImageComponent> titleImage, bool replaceTitle)
{
	if (titleImage == nullptr)
	{
		if (mTitleImage != nullptr)
		{
			mHeaderGrid->removeEntry(mTitleImage);
			mTitleImage = nullptr;
		}

		mHeaderGrid->setColWidthPerc(0, 1);
		mHeaderGrid->setColWidthPerc(1, 0);

		return;
	}

	mTitleImage = titleImage;	
	mTitleImage->setPadding(TITLE_HEIGHT * 0.15f);
	
	if (replaceTitle)
	{		
		mTitleImage->setMaxSize(mSize.x() * 0.85f, TITLE_HEIGHT);

		mHeaderGrid->setColWidthPerc(0, 0);
		mHeaderGrid->setColWidthPerc(1, 1);
		mHeaderGrid->setEntry(mTitleImage, Vector2i(0, 0), false, false, Vector2i(2, 2));
		
		if (mTitle)
			mTitle->setVisible(false);

		if (mSubtitle)
			mSubtitle->setVisible(false);
	}
	else
	{
		float width = (float)Math::min((int)Renderer::getScreenHeight(), (int)(Renderer::getScreenWidth() * 0.90f));
		float iw = TITLE_HEIGHT / width;

		mTitleImage->setMaxSize(1.3f * iw * mSize.x(), TITLE_HEIGHT);
		if (mPageStyle)
		{
			// at the end of the band of the title, and under the indicators
			const float gap = pageGap(), side = getTitleHeight() - UiMetrics::titleTop() - gap;
			const float down = (UiMetrics::titleTop() - gap) / 2.0f; // (from the middle of the band, where the grid has it)
			mTitleImage->setPadding(Vector4f(0, down, 0, 0));
			mTitleImage->setMaxSize(side, side + down);
			iw = side / (Renderer::getScreenWidth() - 2 * UiMetrics::pageMargin());
		}

		mHeaderGrid->setColWidthPerc(0, 1 - iw);
		mHeaderGrid->setColWidthPerc(1, iw);
		mHeaderGrid->setEntry(mTitleImage, Vector2i(1, 0), false, false, Vector2i(1, 2));
	}

	updateSize();	
}

void MenuComponent::setSubTitle(const std::string& text)
{
	if (text.empty())
	{
		if (mSubtitle != nullptr)
		{
			mHeaderGrid->removeEntry(mSubtitle);
			mSubtitle = nullptr;			
		}

		updateTitleRows();
		return;
	}
	
	if (mSubtitle == nullptr)
	{
		auto theme = ThemeData::getMenuTheme();

		mSubtitle = std::make_shared<TextComponent>(mWindow, 
			Utils::String::toUpper(Utils::FileSystem::getFileName(text)),
			theme->TextSmall.font, theme->TextSmall.color, ALIGN_CENTER);

		mHeaderGrid->setEntry(mSubtitle, Vector2i(0, 1), false, true);
		if (mList != nullptr)
			applyPageStyle();
	}
	
	mSubtitle->setText(text);
	mSubtitle->setVerticalAlignment(Alignment::ALIGN_TOP);
	mSubtitle->setSize(Renderer::getScreenWidth() * 0.88f, 0);
	mSubtitle->setLineSpacing(1.1);
	mSubtitleHeight = mSubtitle->getSize().y();
	
	updateTitleRows();

	if (mTitleImage != nullptr)
		setTitleImage(mTitleImage);

	updateSize();
}

float MenuComponent::getButtonGridHeight() const
{
	if (mButtonGrid)
		return mButtonGrid->getSize().y();

	return mPageStyle || !mFooter ? 0.0f : ThemeData::getMenuTheme()->Text.font->getHeight() + BUTTON_GRID_VERT_PADDING;
}

float MenuComponent::getTabsHeight() const
{
	if (mTabs == nullptr || mTabs->size() == 0)
		return 0.0f;

	return (mPageStyle ? UiMetrics::titleFont() : mTitle->getFont())->getLetterHeight() * 2;
}

void MenuComponent::updateSize()
{
	if (mPageStyle)
	{
		setSize(Renderer::getScreenWidth(), Renderer::getScreenHeight());
		return;
	}

	const float maxHeight = mMaxHeight <= 0 ? UiMetrics::windowHeight() : std::min(UiMetrics::windowHeight(), mMaxHeight);

	float height = TITLE_HEIGHT + mList->getTotalRowHeight() + getButtonGridHeight() + 2;
	height += getTabsHeight(); // (not the size of the tabs, which they only have once they are laid out)

	if(height > maxHeight)
	{
		height = TITLE_HEIGHT + getTabsHeight() + getButtonGridHeight();
		int i = 0;
		while(i < mList->size())
		{
			float rowHeight = mList->getRowHeight(i);
			if(height + rowHeight < maxHeight)
				height += rowHeight;
			else
				break;
			i++;
		}
	}

	// (the buttons are in one row, which can be longer than the window)
	const float buttons = mButtonGrid != nullptr ? mButtonGrid->getSize().x() : 0.0f;
	setSize(std::max(UiMetrics::windowWidth(), std::min(buttons, (float)Renderer::getScreenWidth())), height);

	if (mTitleImage != nullptr && mTitle != nullptr && mTitle->isVisible())
	{
		mTitle->setHorizontalAlignment(ALIGN_LEFT);
		if (mSubtitle != nullptr)
			mSubtitle->setHorizontalAlignment(ALIGN_LEFT);
	}
}

void MenuComponent::onSizeChanged()
{
	GuiComponent::onSizeChanged();

	mBackground.fitTo(mSize, Vector3f::Zero(), Vector2f(-32, -32));

	// update grid row/col sizes
	mGrid.setRowHeight(0, getTitleHeight(), false);
	mGrid.setRowHeight(3, getButtonGridHeight(), false);

	mGrid.setRowHeight(1, std::max(0.00001f, getTabsHeight()));

	if (mPageStyle)
	{
		// (the page has a margin at each side)
		mGrid.setPosition(UiMetrics::pageMargin(), 0);
		mGrid.setSize(mSize.x() - 2 * UiMetrics::pageMargin(), UiMetrics::pageBottom());
	}
	else
	{
		mGrid.setPosition(0, 0);
		mGrid.setSize(mSize);
	}

	mTitle->scrollIfLong();

	// Fix size if the Title Image replaces the title
	if (mTitleImage != nullptr && !mPageStyle && !mTitle->isVisible())
	{		
		mTitleImage->setOrigin(0.5f, 0.5f);
		mTitleImage->setPosition(getPosition().x() + mSize.x() / 2.0f, getPosition().y() + TITLE_HEIGHT / 2.0f);
		mTitleImage->setMaxSize(mSize.x() * 0.85f, TITLE_HEIGHT);
	}
}

void MenuComponent::clearButtons()
{
	mButtons.clear();
	updateGrid();
	updateSize();
}

void MenuComponent::addButton(const std::string& name, const std::string& helpText, const std::function<void()>& callback)
{
	mButtons.push_back(std::make_shared<ButtonComponent>(mWindow, Utils::String::toUpper(name), helpText, callback));
	updateGrid();
	updateSize();
}

void MenuComponent::setButtonGrid(std::shared_ptr<GuiComponent> grid, bool canFocus, bool showTopBorder)
{
	mButtonGridFocusable = canFocus;
	mButtonGridBorder = showTopBorder;
	if (mButtonGrid)
		mGrid.removeEntry(mButtonGrid);

	mButtonGrid.reset();

	if (grid)
	{
		mButtonGrid = grid;
		mGrid.setEntry(mButtonGrid, Vector2i(0, 3), mButtonGridFocusable, false, Vector2i(1, 1), mButtonGridBorder ? GridFlags::BORDER_TOP : GridFlags::BORDER_NONE);
	}
}

void MenuComponent::updateGrid()
{
	if (mButtonGrid)
		mGrid.removeEntry(mButtonGrid);

	mButtonGrid.reset();

	if (mButtons.size())
	{
		mButtonGrid = makeButtonGrid(mWindow, mButtons);
		mGrid.setEntry(mButtonGrid, Vector2i(0, 3), mButtonGridFocusable, false, Vector2i(1, 1), mButtonGridBorder ? GridFlags::BORDER_TOP : GridFlags::BORDER_NONE);
	}
}

std::vector<HelpPrompt> MenuComponent::getHelpPrompts()
{
	return mGrid.getHelpPrompts();
}

void MenuComponent::onShow()
{
  GuiComponent::onShow();
  //TextToSpeech::getInstance()->say(mTitle->getText());
  getList()->saySelectedLine();
}

std::shared_ptr<ComponentGrid> makeButtonGrid(Window* window, const std::vector< std::shared_ptr<ButtonComponent> >& buttons)
{
	if (buttons.empty())
		return std::make_shared<ComponentGrid>(window, Vector2i(0, 0));

	std::shared_ptr<ComponentGrid> buttonGrid = std::make_shared<ComponentGrid>(window, Vector2i((int)buttons.size(), 2));

	float buttonGridWidth = (float)BUTTON_GRID_HORIZ_PADDING * buttons.size(); // initialize to padding
	for(int i = 0; i < (int)buttons.size(); i++)
	{
		buttonGrid->setEntry(buttons.at(i), Vector2i(i, 0), true, false);
		buttonGridWidth += buttons.at(i)->getSize().x();
	}
	for(unsigned int i = 0; i < buttons.size(); i++)
	{
		buttonGrid->setColWidthPerc(i, (buttons.at(i)->getSize().x() + BUTTON_GRID_HORIZ_PADDING) / buttonGridWidth);
	}

	buttonGrid->setSize(buttonGridWidth, buttons.at(0)->getSize().y() + BUTTON_GRID_VERT_PADDING + 2);
	buttonGrid->setRowHeightPerc(1, 2 / buttonGrid->getSize().y()); // spacer row to deal with dropshadow to make buttons look centered

	return buttonGrid;
}

std::shared_ptr<ComponentGrid> makeVerticalButtonGrid(Window* window, const std::vector< std::shared_ptr<ButtonComponent> >& buttons)
{
	std::shared_ptr<ComponentGrid> buttonGrid = std::make_shared<ComponentGrid>(window, Vector2i(1, (int)buttons.size()));

	float buttonWidth = 0;
	for (auto& button : buttons)
		buttonWidth = Math::max(buttonWidth, button->getSize().x());

	for (int i = 0; i < (int)buttons.size(); i++)
	{
		buttons.at(i)->setSize(buttonWidth, buttons.at(i)->getSize().y());
		buttonGrid->setEntry(buttons.at(i), Vector2i(0, i), true, false);
	}

	float rowHeight = buttons.at(0)->getSize().y() + BUTTON_GRID_VERT_PADDING / 2;
	buttonGrid->setSize(buttonWidth + BUTTON_GRID_HORIZ_PADDING, rowHeight * (float)buttons.size() + BUTTON_GRID_VERT_PADDING / 2);

	return buttonGrid;
}

std::shared_ptr<ImageComponent> makeArrow(Window* window)
{
	auto menuTheme = ThemeData::getMenuTheme();

	auto bracket = std::make_shared<ImageComponent>(window);
	bracket->setImage(ThemeData::getMenuTheme()->Icons.arrow); // ":/arrow.svg");
	bracket->setColorShift(menuTheme->Text.color);
	bracket->setResize(0, round(menuTheme->Text.font->getLetterHeight()));

	return bracket;
}
