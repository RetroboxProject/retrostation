#pragma once
#ifndef ES_APP_VIEWS_STATS_VIEW_H
#define ES_APP_VIEWS_STATS_VIEW_H

#include "components/TextComponent.h"
#include "views/ScrollPage.h"

#include <memory>
#include <string>
#include <vector>

class SystemData;

// The statistics of what is played, as visual widgets: the time, the launches, how much of the library has
// been played (those stay in place), and under them the lists of the most played, the last played and the
// systems, which scroll when they do not fit. Select chooses the system they are about and how many entries
// the lists have.
class StatsView : public ScrollPage
{
public:
	explicit StatsView(Window* window);

	void onShow() override;
	std::vector<HelpPrompt> getHelpPrompts() override;
	void openOptions() override;

protected:
	void renderBackdrop(const Transform4x4f& trans) override;
	void renderPage(const Transform4x4f& trans) override;
	void move(int dx, int dy) override;
	float scrollTop() const override { return mAreaY; }
	float scrollRoom() const override { return mAreaH; }
	float contentHeight() const override { return mContentH; }
	float wheelStep() const override { return mLine; }

private:
	// a bar or a line, a card with content, or one with a color of its own
	enum class Look { Flat, Card, Raised };

	struct Box
	{
		float x, y, w, h;
		unsigned int color;
		float radius;
		Look look;
	};

	void rebuild();
	void addBox(float x, float y, float w, float h, unsigned int color, Look look = Look::Flat);
	void addText(const std::string& text, float x, float y, float w, float h, float size, int align, unsigned int color);

	std::vector<SystemData*> mSystems; // those with games
	int mFilter;                       // 0 is all of them
	int mTop;                          // how many entries the lists have at most
	std::vector<Box> mBoxes;           // what stays in place
	std::vector<std::unique_ptr<TextComponent>> mTexts;
	std::vector<Box> mScrollBoxes;     // what scrolls (from the top of its area)
	std::vector<std::unique_ptr<TextComponent>> mScrollTexts;
	bool mScrolling;                   // what is being added scrolls
	float mAreaY, mAreaH, mContentH, mLine;
};

#endif
