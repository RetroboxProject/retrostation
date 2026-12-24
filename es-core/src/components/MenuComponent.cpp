#include "components/MenuComponent.h"
#include <map>
#include "UiMetrics.h"
#include "Window.h"
#include "components/ButtonComponent.h"
#include "components/ImageComponent.h"
#include "components/MultiLineMenuEntry.h"
#include "TextToSpeech.h"

#define BUTTON_GRID_VERT_PADDING  (Renderer::getScreenHeight()*0.0296296)
#define BUTTON_GRID_HORIZ_PADDING (Renderer::getScreenWidth()*0.0052083333)

#define TITLE_HEIGHT (mTitle->getFont()->getLetterHeight() + (mSubtitle ? TITLE_WITHSUB_VERT_PADDING : TITLE_VERT_PADDING) + (mSubtitle ? mSubtitle->getSize().y() + SUBTITLE_VERT_PADDING : 0))

// The menus that take the whole screen are pages laid out as the settings of a Switch, with the fonts and the colors of the theme:
// the title and the help over darker bands and the list between them, where UiMetrics says for all the screens. The title starts at
// the margin, and the names of the groups and the entries a padding further in.
static float pagePadding() { return std::round(Renderer::getScreenWidth() * 0.02f); }
static float windowPadding() { return Renderer::getScreenWidth() * 0.012f; } // (of the title)
static float pageGap() { return std::round(Renderer::getScreenHeight() * 0.02f); }
static float pageRowHeight() { return std::round(Renderer::getScreenHeight() * 0.078f); }

// What the entries of the menus are drawn with in a page when the theme has no icon of its own for them
static std::string defaultMenuIcon(const std::string& name)
{
	static const std::map<std::string, std::string> icons =
	{
		{ "iconGame", ":/menu/play.svg" }, { "iconHome", ":/home.svg" }, { "iconGames", ":/menu/games.svg" },
		{ "iconControllers", ":/dock/controller.svg" }, { "iconUI", ":/menu/ui.svg" }, { "iconSound", ":/menu/sound.svg" },
		{ "iconNetwork", ":/menu/network.svg" }, { "iconAdvanced", ":/menu/collections.svg" }, { "iconScraper", ":/menu/scraper.svg" },
		{ "iconCloud", ":/cloud.svg" }, { "iconUpdates", ":/menu/updates.svg" }, { "iconSystem", ":/menu/system.svg" },
		{ "iconEmulators", ":/menu/emulators.svg" }, { "iconQuit", ":/menu/quit.svg" }, { "iconAndroid", ":/menu/android.svg" }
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
	mTitle->setMarquee(0, 1.0f);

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

	mTitle->setFont(ThemeData::getMenuTheme()->Title.font);
	if (mBackButton != nullptr)
		mBackButton->setVisible(mPageStyle);
	if (mPageStyle)
	{
		// (after the button to go back, and from the middle of the header to the one of the row of the title)
		const float row = UiMetrics::pageTitleHeight(mTitle->getFont());
		float left = 0.0f;
		if (mBackButton != nullptr)
		{
			const float side = std::round(row * 1.15f);
			mBackButton->setSize(side, side);
			mBackButton->setPosition(UiMetrics::pageMargin(), std::round(UiMetrics::titleTop() + (row - side) / 2.0f));
			if (!EsLocale::isRTL())
				left = side * 1.4f;
		}
		mTitle->setPadding(Vector4f(left, UiMetrics::titleTop() + (row - UiMetrics::pageTop(row)) / 2.0f, 0, 0));
		if (mSubtitle != nullptr)
			mSubtitle->setPadding(Vector4f(left, 0, 0, 0));
	}
	updateTitleRows();

	mBackground.setVisible(!mPageStyle); // (the panel of a page is flat)

	if (mPageStyle || Renderer::ScreenSettings::fullScreenMenusOption())
		mList->setRowMetrics(pagePadding(), pageRowHeight(), mPageStyle ? UiMetrics::pageMargin() : 0.0f);
	else
		mList->setRowMetrics(10.0f, 0.0f);
}

float MenuComponent::getTitleHeight() const
{
	if (!mPageStyle)
		return TITLE_HEIGHT;

	return std::round(getPageTop() + (mSubtitle != nullptr ? mSubtitleHeight + pageGap() : 0.0f));
}

float MenuComponent::getPageTop() const
{
	return UiMetrics::pageTop(UiMetrics::pageTitleHeight(mTitle->getFont()));
}

// The part of the header that is the title, over the subtitle
void MenuComponent::updateTitleRows()
{
	const float title = mPageStyle ? getPageTop() : mTitle->getFont()->getLetterHeight() + TITLE_WITHSUB_VERT_PADDING;

	mHeaderGrid->setRowHeightPerc(0, mSubtitle != nullptr ? title / getTitleHeight() : 1);
	mHeaderGrid->setRowHeightPerc(1, 0);
}

// A title that is wider than the menu moves
void MenuComponent::fitTitle()
{
	const Vector4f& padding = mTitle->getPadding();
	const bool fits = mTitle->getFont()->sizeText(mTitle->getText()).x() <= mTitle->getSize().x() - padding.x() - padding.z() + 1;
	mTitle->setAutoScroll(fits ? TextComponent::AutoScrollType::NONE : TextComponent::AutoScrollType::HORIZONTAL);
}

void MenuComponent::setPageStyle(bool enabled)
{
	if (mPageStyle == enabled)
		return;

	mPageStyle = enabled;
	applyPageStyle();
	updateSize();
}

void MenuComponent::setBackButton(const std::shared_ptr<GuiComponent>& button)
{
	if (mBackButton != nullptr)
		removeChild(mBackButton.get());

	mBackButton = button;
	if (mBackButton != nullptr)
	{
		mBackButton->setZIndex(11);
		addChild(mBackButton.get());
	}
	applyPageStyle();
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

void MenuComponent::renderPage(const Transform4x4f& trans, const Vector2f& size, float header)
{
	const auto& theme = ThemeData::getMenuTheme();
	const unsigned int lineColor = (theme->Text.color & 0xFFFFFF00) | 0x40;
	const float line = std::max(1.0f, std::round(UiMetrics::unit() / 540.0f));
	const float bottom = UiMetrics::pageBottom();

	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, header, size.x(), bottom - header, theme->getPageColor());
	Renderer::drawRect(0.0f, 0.0f, size.x(), header, theme->getPageEdgeColor());
	Renderer::drawRect(0.0f, bottom, size.x(), size.y() - bottom, theme->getPageEdgeColor());
	Renderer::drawRect(0.0f, header, size.x(), line, lineColor);
	Renderer::drawRect(0.0f, bottom, size.x(), line, lineColor);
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

	if (mPageStyle)
		renderPage(parentTrans * getTransform(), mSize, getTitleHeight());

	GuiComponent::render(parentTrans);

	// (the help is under what is pushed over the main view: a page has its own)
	if (mPageStyle && mWindow->peekGui() == getParent())
		mWindow->renderHelpPromptsEarly(parentTrans);
}

void MenuComponent::addMenuIcon(Window* window, ComponentListRow& row, const std::string& iconName)
{
	if (iconName.empty())
		return;
		
	auto theme = ThemeData::getMenuTheme();

	std::string iconPath = theme->getMenuIcon(iconName);
	if (iconPath.empty() && iconName == "iconCloud")
		iconPath = ":/cloud.svg"; // themes may set their own

	// the entries that move between the sections of the main screen get one when the theme draws
	// icons in its menus
	if (iconPath.empty() && !theme->getMenuIcon("iconQuit").empty())
	{
		if (iconName == "iconHome")
			iconPath = ":/home.svg";
		else if (iconName == "iconGame")
			iconPath = ":/game.svg";
		else if (iconName == "iconAndroid")
			iconPath = ":/menu/android.svg";
	}

	if (iconPath.empty() && Renderer::ScreenSettings::fullScreenMenus())
		iconPath = defaultMenuIcon(iconName);

	if (!iconPath.empty())
	{
		// icon
		auto icon = std::make_shared<ImageComponent>(window, true);
		icon->setImage(iconPath);
		icon->setColorShift(theme->Text.color);
		icon->setResize(0, theme->Text.font->getLetterHeight() * 1.25f);
		row.addElement(icon, false);

		// spacer between icon and text
		auto spacer = std::make_shared<GuiComponent>(window);
		spacer->setSize(10, 0);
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

	fitTitle();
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

	return mPageStyle ? 0.0f : ThemeData::getMenuTheme()->Text.font->getHeight() + BUTTON_GRID_VERT_PADDING;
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
	if (mTabs != nullptr && mTabs->size())
		height += mTabs->getSize().y();

	if(height > maxHeight)
	{
		height = TITLE_HEIGHT + getButtonGridHeight();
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

	setSize(UiMetrics::windowWidth(), height);
	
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

	if (mTabs == nullptr || mTabs->size() == 0)
		mGrid.setRowHeight(1, 0.00001f);
	else
	{
		const float titleHeight = mTitle->getFont()->getLetterHeight();
		mGrid.setRowHeight(1, titleHeight * 2);
	}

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

	fitTitle();

	// Fix size if the Title Image replaces the title
	if (mTitleImage != nullptr && (mTitle == nullptr || !mTitle->isVisible()))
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
