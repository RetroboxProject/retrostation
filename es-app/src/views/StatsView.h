#pragma once
#ifndef ES_APP_VIEWS_STATS_VIEW_H
#define ES_APP_VIEWS_STATS_VIEW_H

#include "GuiComponent.h"
#include "components/TextComponent.h"
#include "views/Wallpaper.h"

#include <memory>
#include <string>
#include <vector>

class SystemData;

// The statistics of what is played, as visual widgets: the time, the launches, how much of the library has
// been played, and the lists of the most played, the last played and the systems. Left and right (or L and R)
// choose the system they are about, or all of them.
class StatsView : public GuiComponent
{
public:
	static void open(Window* window);

	bool input(InputConfig* config, Input input) override;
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

	explicit StatsView(Window* window);

	void rebuild();
	void addBox(float x, float y, float w, float h, unsigned int color);
	void addText(const std::string& text, float x, float y, float w, float h, float size, int align, unsigned int color, bool title = false);
	void choose(int step);

	std::vector<SystemData*> mSystems; // those with games
	int mFilter;                       // 0 is all of them
	std::vector<Box> mBoxes;
	std::vector<std::unique_ptr<TextComponent>> mTexts;
	std::unique_ptr<WallpaperView> mWallpaper;
};

#endif
