#pragma once
#ifndef ES_APP_VIEWS_MAIN_TABS_H
#define ES_APP_VIEWS_MAIN_TABS_H

#include "GuiComponent.h"
#include "components/TextComponent.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

// The three tabs the main screen is made of (see ViewController)
enum MainTab
{
	TAB_HOME = 0,    // tiles, widgets and the apps
	TAB_LIBRARY = 1, // the systems and the game lists
	TAB_GAME = 2,    // the game that is open (only while there is one)
	MAIN_TAB_COUNT
};

// What marks the selected entry, taken from the theme's menu style the way the menus do, and made
// readable: a theme's selector can be transparent or close to its selected text color
unsigned int menuSelectionColor();
unsigned int menuSelectionTextColor();

// The strip along the top of the screen. It is drawn over the views, outside their camera, with the
// colors and the font of the theme's menu style; it takes touch and mouse clicks.
class MainTabBar : public GuiComponent
{
public:
	MainTabBar(Window* window);
	~MainTabBar();

	static float getBarHeight();
	static float getBarWidth();

	void setSelected(MainTab tab);
	MainTab getSelected() const { return mSelected; }

	void setTabAvailable(MainTab tab, bool available);
	bool isTabAvailable(MainTab tab) const { return mTabs[tab].available; }

	// The tab after/before the selected one that is available (the selected one if there is none)
	MainTab neighbour(int direction) const;

	void setOnSelect(const std::function<void(MainTab)>& func) { mOnSelect = func; }

	void onThemeChanged();
	void onSizeChanged() override;
	void render(const Transform4x4f& parentTrans) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;

private:
	struct Tab
	{
		Tab() : available(true), x(0), w(0) {}
		bool available;
		float x, w;
		std::unique_ptr<TextComponent> text;
	};

	void rebuild();
	int tabAt(float screenX) const;

	Tab mTabs[MAIN_TAB_COUNT];
	MainTab mSelected;
	int mPressed;
	std::function<void(MainTab)> mOnSelect;
};

// What the Home and Game tabs show until their real content exists: the tab's name and, if any, a line
class TabPlaceholderView : public GuiComponent
{
public:
	TabPlaceholderView(Window* window, const std::string& title);

	void setLine(const std::string& line);

	void onSizeChanged() override;
	void render(const Transform4x4f& parentTrans) override;

private:
	TextComponent mTitle;
	TextComponent mLine;
};

#endif // ES_APP_VIEWS_MAIN_TABS_H
