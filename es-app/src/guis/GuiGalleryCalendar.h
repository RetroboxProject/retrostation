#pragma once
#ifndef ES_APP_GUIS_GUI_GALLERY_CALENDAR_H
#define ES_APP_GUIS_GUI_GALLERY_CALENDAR_H

#include "GuiComponent.h"
#include "components/TextComponent.h"

#include <functional>
#include <memory>
#include <set>
#include <vector>

// A calendar to go to the day of a screenshot: the days of the month with a dot under those that have captures.
// It zooms out, as the calendars of the photo apps do: days, the months of a year, the years of a decade and the
// decades. A picks (it zooms in, or chooses the day), X zooms out, L and R go to the previous or the next month,
// year, decade...
class GuiGalleryCalendar : public GuiComponent
{
public:
	// days: the days that have captures, as year * 10000 + month * 100 + day; start: the day that has the cursor;
	// onPick is called with the chosen day
	GuiGalleryCalendar(Window* window, const std::set<int>& days, int start, const std::function<void(int)>& onPick);

	bool input(InputConfig* config, Input input) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	enum Level { DAYS = 0, MONTHS, YEARS, DECADES };

	struct Cell
	{
		std::string text;
		bool dimmed;  // out of the period that is shown
		bool dot;     // there are captures
	};

	void move(int step, bool page);
	bool accept() override;
	void zoomOut();
	void close();
	std::vector<Cell> buildCells(std::string& title, int& columns, int& selected) const;
	bool hasDays(int from, int to) const; // any capture between two days (inclusive)

	TextComponent* text(size_t index);

	std::set<int> mDays;
	std::function<void(int)> mOnPick;

	Level mLevel;
	int mYear, mMonth, mDay;

	std::vector<std::unique_ptr<TextComponent>> mTexts;
	std::vector<std::string> mWeekdays;
};

#endif // ES_APP_GUIS_GUI_GALLERY_CALENDAR_H
