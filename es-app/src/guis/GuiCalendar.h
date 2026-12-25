#pragma once
#ifndef ES_APP_GUIS_GUI_CALENDAR_H
#define ES_APP_GUIS_GUI_CALENDAR_H

#include "GuiComponent.h"
#include "components/TextComponent.h"

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

// A calendar to choose a day. It zooms out, as the calendars of the photo apps do: days, the months of a year, the years of a
// decade and the decades. L and R go to the previous or the next month, year, decade... A tap on a cell is the cursor on it and A,
// and on the title it zooms out
class GuiCalendar : public GuiComponent
{
public:
	// Days are year * 10000 + month * 100 + day. start: the one that has the cursor; onPick is called with the chosen one;
	// days: the only ones that can be chosen, which have a dot (the ones with screenshots). With none, any can
	GuiCalendar(Window* window, int start, const std::function<void(int)>& onPick, const std::set<int>& days = {});

	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	enum Level { DAYS = 0, MONTHS, YEARS, DECADES };

	struct Cell
	{
		std::string text;
		bool dimmed;  // out of the period that is shown
		bool dot;     // there is something in it
	};

	// What is shown now
	struct Grid
	{
		std::string title;
		std::vector<std::string> header; // of the columns (it may have none)
		std::vector<Cell> cells;
		int columns = 1;
		int selected = 0;
	};
	Grid buildGrid() const;

	struct Layout { float x, y, w, h, gridTop, cellW, cellH; }; // the window, and the cells in it
	Layout layoutOf(const Grid& grid) const;

	void move(int step);     // so many cells
	void turnPage(int step);
	void zoomOut();
	bool accept() override;
	void close() { delete this; }

	void addMonths(int count);
	bool hasDays(int from, int to) const; // any of mDays between two days (inclusive)

	const std::set<int> mDays;
	const std::function<void(int)> mOnPick;

	Level mLevel;
	int mYear, mMonth, mDay;
	std::vector<std::string> mWeekdays;

	TextComponent* text(size_t index);
	std::vector<std::unique_ptr<TextComponent>> mTexts;
};

#endif // ES_APP_GUIS_GUI_CALENDAR_H
