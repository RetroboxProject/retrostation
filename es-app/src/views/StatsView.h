#pragma once
#ifndef ES_APP_VIEWS_STATS_VIEW_H
#define ES_APP_VIEWS_STATS_VIEW_H

#include "GuiComponent.h"
#include "components/TextComponent.h"
#include "MultiStateInput.h"
#include "views/Wallpaper.h"

#include <memory>
#include <string>
#include <vector>

class SystemData;

// The statistics of what is played, as visual widgets: the time, the launches, how much of the library has
// been played (those stay in place), and under them the lists of the most played, the last played and the
// systems, which scroll when they do not fit. Select chooses the system they are about and how many entries
// the lists have.
class StatsView : public GuiComponent
{
public:
	explicit StatsView(Window* window);

	void onShow() override;
	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	struct Box
	{
		float x, y, w, h;
		unsigned int color;
		float radius;
	};

	void rebuild();
	void addBox(float x, float y, float w, float h, unsigned int color);
	void addText(const std::string& text, float x, float y, float w, float h, float size, int align, unsigned int color, bool title = false);
	void openOptions();
	void scrollBy(int lines);
	void close();

	std::vector<SystemData*> mSystems; // those with games
	int mFilter;                       // 0 is all of them
	int mTop;                          // how many entries the lists have at most
	std::vector<Box> mBoxes;           // what stays in place
	std::vector<std::unique_ptr<TextComponent>> mTexts;
	std::vector<Box> mScrollBoxes;     // what scrolls (from the top of its area)
	std::vector<std::unique_ptr<TextComponent>> mScrollTexts;
	bool mScrolling;                   // what is being added scrolls
	float mAreaY, mAreaH, mContentH, mLine;
	float mScroll, mTarget;
	// touch and mouse: a press that travels scrolls the lists
	bool mPressed = false, mDragging = false;
	int mPressY = 0;
	float mPressScroll = 0;
	int mHeldDy, mHeldMs;
	std::unique_ptr<WallpaperView> mWallpaper;
};

#endif
