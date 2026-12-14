#include "views/MainTabs.h"

#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "ThemeData.h"
#include "LocaleES.h"
#include "Window.h"

#include <algorithm>
#include <cmath>

static float luma(unsigned int rgba, unsigned int under)
{
	float a = (rgba & 0xFF) / 255.0f;
	auto channel = [&](int shift) { return (((rgba >> shift) & 0xFF) * a + ((under >> shift) & 0xFF) * (1.0f - a)) / 255.0f; };
	return 0.299f * channel(24) + 0.587f * channel(16) + 0.114f * channel(8);
}

unsigned int menuSelectionColor()
{
	unsigned int color = ThemeData::getMenuTheme()->Text.selectorColor;
	return (color & 0xFF) >= 0x80 ? color : 0xFFFFFF30;
}

unsigned int menuSelectionTextColor()
{
	auto theme = ThemeData::getMenuTheme();
	unsigned int background = menuSelectionColor();
	unsigned int text = (background & 0xFF) >= 0x80 ? theme->Text.selectedColor : theme->Text.color;

	// over the dark base the views are drawn on
	if (fabsf(luma(background, 0x101010FF) - luma(text, 0x101010FF)) >= 0.35f)
		return text;

	return luma(background, 0x101010FF) > 0.5f ? 0x000000FF : 0xFFFFFFFF;
}

static std::string tabLabel(MainTab tab)
{
	switch (tab)
	{
	case TAB_HOME: return _("HOME");
	case TAB_LIBRARY: return _("LIBRARY");
	case TAB_GAME: return _("GAME");
	default: return "";
	}
}

float MainTabBar::getBarHeight()
{
	return std::max(32.0f, Renderer::getScreenHeight() * 0.055f);
}

// Compact and centered, so the corners stay free for what themes draw there (title, clock, network)
float MainTabBar::getBarWidth()
{
	return std::max(std::min(Renderer::getScreenWidth() * 0.45f, (float)Renderer::getScreenWidth()), std::min(360.0f, (float)Renderer::getScreenWidth()));
}

MainTabBar::MainTabBar(Window* window) : GuiComponent(window), mSelected(TAB_LIBRARY), mPressed(-1)
{
	for (int i = 0; i < MAIN_TAB_COUNT; i++)
		mTabs[i].text = std::unique_ptr<TextComponent>(new TextComponent(window));

	mTabs[TAB_GAME].available = false;

	setPosition((Renderer::getScreenWidth() - getBarWidth()) / 2, 0);
	setSize(getBarWidth(), getBarHeight());
	rebuild();
}

MainTabBar::~MainTabBar()
{
}

void MainTabBar::onSizeChanged()
{
	GuiComponent::onSizeChanged();
	rebuild();
}

void MainTabBar::onThemeChanged()
{
	rebuild();
}

void MainTabBar::setSelected(MainTab tab)
{
	mSelected = tab;
	rebuild();
}

void MainTabBar::setTabAvailable(MainTab tab, bool available)
{
	if (mTabs[tab].available == available)
		return;

	mTabs[tab].available = available;
	rebuild();
}

MainTab MainTabBar::neighbour(int direction) const
{
	int step = direction < 0 ? -1 : 1;
	for (int i = (int)mSelected + step; i >= 0 && i < MAIN_TAB_COUNT; i += step)
		if (mTabs[i].available)
			return (MainTab)i;

	return mSelected;
}

// Lays the labels out: equal slots across the bar, only for the tabs that are available
void MainTabBar::rebuild()
{
	auto theme = ThemeData::getMenuTheme();

	int count = 0;
	for (int i = 0; i < MAIN_TAB_COUNT; i++)
		if (mTabs[i].available)
			count++;

	if (count == 0)
		return;

	float slot = mSize.x() / (float)count;
	float x = 0;

	for (int i = 0; i < MAIN_TAB_COUNT; i++)
	{
		Tab& tab = mTabs[i];
		if (!tab.available)
			continue;

		tab.x = x;
		tab.w = slot;
		x += slot;

		tab.text->setFont(theme->Text.font);
		tab.text->setText(tabLabel((MainTab)i));
		tab.text->setHorizontalAlignment(ALIGN_CENTER);
		tab.text->setVerticalAlignment(ALIGN_CENTER);
		tab.text->setColor((MainTab)i == mSelected ? menuSelectionTextColor() : theme->Text.color);
		tab.text->setPosition(tab.x, 0);
		tab.text->setSize(tab.w, mSize.y());
	}
}

void MainTabBar::render(const Transform4x4f& parentTrans)
{
	if (!isVisible())
		return;

	auto theme = ThemeData::getMenuTheme();

	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);

	unsigned char opacity = getOpacity();
	auto withOpacity = [opacity](unsigned int color)
	{
		unsigned int alpha = (color & 0xFF) * opacity / 255;
		return (color & 0xFFFFFF00) | alpha;
	};

	// the bar sits over whatever the view draws: a dark veil keeps the labels readable on any theme
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), withOpacity(0x000000B0));

	for (int i = 0; i < MAIN_TAB_COUNT; i++)
	{
		Tab& tab = mTabs[i];
		if (!tab.available)
			continue;

		if ((MainTab)i == mSelected)
		{
			Renderer::drawRect(tab.x, 0.0f, tab.w, mSize.y(), withOpacity(menuSelectionColor()));

			float line = std::max(2.0f, mSize.y() * 0.07f);
			Renderer::drawRect(tab.x, mSize.y() - line, tab.w, line, withOpacity(menuSelectionTextColor()));
		}

		tab.text->setOpacity(opacity);
		tab.text->render(trans);
	}
}

int MainTabBar::tabAt(float screenX) const
{
	for (int i = 0; i < MAIN_TAB_COUNT; i++)
		if (mTabs[i].available && screenX - getPosition().x() >= mTabs[i].x && screenX - getPosition().x() < mTabs[i].x + mTabs[i].w)
			return i;

	return -1;
}

bool MainTabBar::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	if (pressed)
	{
		mPressed = tabAt((float)x);
		return mPressed >= 0;
	}

	// the click counts if it ends on the tab it started on
	int released = tabAt((float)x);
	int started = mPressed;
	mPressed = -1;

	if (started < 0 || started != released)
		return false;

	if ((MainTab)started != mSelected && mOnSelect)
		mOnSelect((MainTab)started);

	return true;
}

TabPlaceholderView::TabPlaceholderView(Window* window, const std::string& title) : GuiComponent(window), mTitle(window), mLine(window)
{
	auto theme = ThemeData::getMenuTheme();

	mTitle.setFont(theme->Title.font);
	mTitle.setText(title);
	mTitle.setColor(theme->Title.color);
	mTitle.setHorizontalAlignment(ALIGN_CENTER);

	mLine.setFont(theme->Text.font);
	mLine.setColor(theme->Text.color);
	mLine.setHorizontalAlignment(ALIGN_CENTER);

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
}

void TabPlaceholderView::setLine(const std::string& line)
{
	mLine.setText(line);
}

void TabPlaceholderView::onSizeChanged()
{
	float h = mSize.y() * 0.1f;

	mTitle.setPosition(0, mSize.y() * 0.4f);
	mTitle.setSize(mSize.x(), h);
	mLine.setPosition(0, mSize.y() * 0.4f + h);
	mLine.setSize(mSize.x(), h);
}

void TabPlaceholderView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	mTitle.render(trans);
	mLine.render(trans);
}
