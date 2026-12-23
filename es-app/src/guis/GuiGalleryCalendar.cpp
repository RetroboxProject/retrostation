#include "guis/GuiGalleryCalendar.h"

#include "views/MainTabs.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "Sound.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <ctime>

// The calendar is worked out by hand (days from year, month, day and back): it does not depend on the time zone
static int daysFromCivil(int y, int m, int d)
{
	y -= m <= 2;
	const int era = (y >= 0 ? y : y - 399) / 400;
	const int yoe = y - era * 400;
	const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + doe - 719468;
}

static void civilFromDays(int z, int& y, int& m, int& d)
{
	z += 719468;
	const int era = (z >= 0 ? z : z - 146096) / 146097;
	const int doe = z - era * 146097;
	const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	y = yoe + era * 400;
	const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const int mp = (5 * doy + 2) / 153;
	d = doy - (153 * mp + 2) / 5 + 1;
	m = mp + (mp < 10 ? 3 : -9);
	y += m <= 2;
}

static int monthLength(int y, int m)
{
	static const int lengths[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0))
		return 29;

	return lengths[m - 1];
}

static std::string monthName(int month)
{
	tm local = {};
	local.tm_mon = month - 1;
	local.tm_mday = 1;

	return Utils::String::toUpper(EsLocale::formatTime("%B", local));
}

GuiGalleryCalendar::GuiGalleryCalendar(Window* window, const std::set<int>& days, int start, const std::function<void(int)>& onPick)
	: GuiComponent(window), mDays(days), mOnPick(onPick), mLevel(DAYS)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mYear = start / 10000;
	mMonth = (start / 100) % 100;
	mDay = start % 100;

	if (mYear < 1970 || mMonth < 1 || mMonth > 12 || mDay < 1)
	{
		time_t now = time(nullptr);
		tm local = *localtime(&now);
		mYear = local.tm_year + 1900;
		mMonth = local.tm_mon + 1;
		mDay = local.tm_mday;
	}

	// the names of the days of the week, from Monday (1970-01-05 was one)
	for (int i = 0; i < 7; i++)
	{
		tm local = {};
		local.tm_wday = (i + 1) % 7;

		const std::string name = Utils::String::toUpper(EsLocale::formatTime("%a", local));
		size_t end = 0;
		for (int letter = 0; letter < 3 && end < name.size(); letter++)
			end = Utils::String::nextCursor(name, end);
		mWeekdays.push_back(name.substr(0, end));
	}
}

TextComponent* GuiGalleryCalendar::text(size_t index)
{
	while (mTexts.size() <= index)
		mTexts.push_back(std::unique_ptr<TextComponent>(new TextComponent(mWindow)));

	return mTexts[index].get();
}

bool GuiGalleryCalendar::hasDays(int from, int to) const
{
	auto it = mDays.lower_bound(from);
	return it != mDays.end() && *it <= to;
}

// What is on the grid for the level: the texts of the cells, which of them have captures and which is the cursor
std::vector<GuiGalleryCalendar::Cell> GuiGalleryCalendar::buildCells(std::string& title, int& columns, int& selected) const
{
	std::vector<Cell> cells;
	selected = 0;

	if (mLevel == DAYS)
	{
		columns = 7;
		title = monthName(mMonth) + " " + std::to_string(mYear);

		const int first = daysFromCivil(mYear, mMonth, 1);
		const int weekday = ((first + 3) % 7 + 7) % 7; // 0 = Monday (1970-01-01 was a Thursday)
		const int length = monthLength(mYear, mMonth);

		for (int i = 0; i < weekday; i++)
			cells.push_back({ "", true, false });

		for (int d = 1; d <= length; d++)
		{
			const int key = mYear * 10000 + mMonth * 100 + d;
			cells.push_back({ std::to_string(d), false, mDays.count(key) != 0 });
		}

		selected = weekday + mDay - 1;
	}
	else if (mLevel == MONTHS)
	{
		columns = 4;
		title = std::to_string(mYear);

		for (int m = 1; m <= 12; m++)
		{
			std::string name = monthName(m);
			if (name.size() > 4)
				name = name.substr(0, 3);

			cells.push_back({ name, false, hasDays(mYear * 10000 + m * 100 + 1, mYear * 10000 + m * 100 + 31) });
		}

		selected = mMonth - 1;
	}
	else if (mLevel == YEARS)
	{
		columns = 4;
		const int start = mYear / 10 * 10;
		title = std::to_string(start) + " - " + std::to_string(start + 9);

		for (int y = start - 1; y <= start + 10; y++)
			cells.push_back({ std::to_string(y), y < start || y > start + 9, hasDays(y * 10000 + 101, y * 10000 + 1231) });

		selected = mYear - (start - 1);
	}
	else
	{
		columns = 4;
		const int decade = mYear / 10; // 202 for 2020
		const int base = decade / 12 * 12;
		title = std::to_string(base * 10) + " - " + std::to_string((base + 11) * 10 + 9);

		for (int i = 0; i < 12; i++)
		{
			const int start = (base + i) * 10;
			cells.push_back({ std::to_string(start) + "s", false, hasDays(start * 10000 + 101, (start + 9) * 10000 + 1231) });
		}

		selected = decade - base;
	}

	return cells;
}

// step: the direction on the grid (1 / -1 along it, +-columns between rows); page: the period before or after
void GuiGalleryCalendar::move(int step, bool page)
{
	if (mLevel == DAYS)
	{
		if (page)
		{
			mMonth += step;
			if (mMonth < 1) { mMonth = 12; mYear--; }
			if (mMonth > 12) { mMonth = 1; mYear++; }
			mDay = std::min(mDay, monthLength(mYear, mMonth));
		}
		else
		{
			// a day at a time, across the months
			int z = daysFromCivil(mYear, mMonth, mDay) + step;
			civilFromDays(z, mYear, mMonth, mDay);
		}
	}
	else if (mLevel == MONTHS)
	{
		if (page)
			mYear += step;
		else
		{
			mMonth += step;
			while (mMonth < 1) { mMonth += 12; mYear--; }
			while (mMonth > 12) { mMonth -= 12; mYear++; }
		}

		mDay = std::min(mDay, monthLength(mYear, mMonth));
	}
	else if (mLevel == YEARS)
	{
		mYear += page ? step * 10 : step;
		mDay = std::min(mDay, monthLength(mYear, mMonth));
	}
	else
	{
		mYear += page ? step * 120 : step * 10;
		mDay = std::min(mDay, monthLength(mYear, mMonth));
	}

	mYear = std::max(1970, std::min(mYear, 2999));
	Sound::navigation(Sound::Nav::Scroll);
}

// A zooms in: month of the year, year of the decade... and on a day, goes to it
void GuiGalleryCalendar::accept()
{
	if (mLevel == DAYS)
	{
		const int key = mYear * 10000 + mMonth * 100 + mDay;
		if (mDays.count(key) == 0)
			return; // (nothing that day)

		auto callback = mOnPick;
		close();
		if (callback)
			callback(key);

		return;
	}

	mLevel = (Level)(mLevel - 1);
	Sound::navigation(Sound::Nav::Select);
	updateHelpPrompts();
}

void GuiGalleryCalendar::zoomOut()
{
	if (mLevel == DECADES)
		return;

	mLevel = (Level)(mLevel + 1);
	Sound::navigation(Sound::Nav::Back);
	updateHelpPrompts();
}

void GuiGalleryCalendar::close()
{
	delete this;
}

bool GuiGalleryCalendar::input(InputConfig* config, Input input)
{
	if (input.value == 0)
		return GuiComponent::input(config, input);

	std::string title;
	int columns = 7, selected = 0;
	buildCells(title, columns, selected);

	if (config->isMappedLike("left", input))
		move(-1, false);
	else if (config->isMappedLike("right", input))
		move(1, false);
	else if (config->isMappedLike("up", input))
		move(-columns, false);
	else if (config->isMappedLike("down", input))
		move(columns, false);
	else if (config->isMappedTo("pageup", input))
		move(-1, true);
	else if (config->isMappedTo("pagedown", input))
		move(1, true);
	else if (config->isMappedTo(BUTTON_OK, input))
		accept();
	else if (config->isMappedTo("x", input))
		zoomOut();
	else if (config->isMappedTo(BUTTON_BACK, input))
		close();
	else
		return GuiComponent::input(config, input);

	return true;
}

// (up and down on the grids of months, years and decades move a row: the step is the number of columns)
void GuiGalleryCalendar::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);

	const float W = mSize.x(), H = mSize.y();
	auto theme = ThemeData::getMenuTheme();

	// what is behind goes dark
	Renderer::drawRect(0.0f, 0.0f, W, H, 0x000000A0);

	std::string title;
	int columns = 7, selected = 0;
	const std::vector<Cell> cells = buildCells(title, columns, selected);

	const float panelW = std::min(W * 0.9f, H * 0.95f);
	const float panelH = H * 0.8f;
	const float panelX = (W - panelW) / 2, panelY = (H - panelH) / 2;
	const float radius = uiRadius();
	const float pad = panelW * 0.04f;

	drawShadow(panelX, panelY, panelW, panelH, radius, H * 0.03f, 0.3f);
	drawPanel(panelX, panelY, panelW, panelH, menuPanelColor(), radius);

	// the title: where the calendar is
	const float titleH = panelH * 0.1f;
	size_t used = 0;
	TextComponent* header = text(used++);
	header->setFont(theme->Title.font);
	header->setColor(theme->Text.color);
	header->setHorizontalAlignment(ALIGN_CENTER);
	header->setVerticalAlignment(ALIGN_CENTER);
	header->setText(title);
	header->setPosition(panelX, panelY + pad * 0.5f);
	header->setSize(panelW, titleH);
	header->render(trans);

	float gridTop = panelY + pad * 0.5f + titleH;

	// the days of the week
	if (mLevel == DAYS)
	{
		const float cellW = (panelW - 2 * pad) / 7;
		const float labelH = panelH * 0.06f;
		for (int i = 0; i < 7; i++)
		{
			TextComponent* label = text(used++);
			label->setFont(theme->TextSmall.font);
			label->setColor(faintText(0x90));
			label->setHorizontalAlignment(ALIGN_CENTER);
			label->setVerticalAlignment(ALIGN_CENTER);
			label->setText(mWeekdays[i]);
			label->setPosition(panelX + pad + i * cellW, gridTop);
			label->setSize(cellW, labelH);
			label->render(trans);
		}

		gridTop += labelH;
	}

	const int rows = (int)((cells.size() + columns - 1) / columns);
	const float cellW = (panelW - 2 * pad) / columns;
	const float cellH = std::min(cellW, (panelY + panelH - pad * 1.6f - gridTop) / std::max(rows, 1));

	for (size_t i = 0; i < cells.size(); i++)
	{
		const Cell& cell = cells[i];
		const float x = panelX + pad + (int)(i % columns) * cellW;
		const float y = gridTop + (int)(i / columns) * cellH;

		Renderer::setMatrix(trans); // (drawing text changes it)

		if ((int)i == selected)
		{
			drawPanel(x + cellW * 0.06f, y + cellH * 0.06f, cellW * 0.88f, cellH * 0.88f, faintText(0x28), radius);
			drawOutline(x + cellW * 0.06f, y + cellH * 0.06f, cellW * 0.88f, cellH * 0.88f, theme->Text.color, uiLine(), radius);
		}

		if (cell.text.empty())
			continue;

		TextComponent* label = text(used++);
		label->setFont(mLevel == DAYS ? theme->Text.font : theme->Text.font);
		label->setColor(cell.dimmed ? faintText(0x60) : theme->Text.color);
		label->setHorizontalAlignment(ALIGN_CENTER);
		label->setVerticalAlignment(ALIGN_CENTER);
		label->setText(cell.text);
		label->setPosition(x, y - cellH * 0.08f);
		label->setSize(cellW, cellH);
		label->render(trans);

		// the dot under what has captures
		if (cell.dot)
		{
			Renderer::setMatrix(trans);
			const float dot = std::max(4.0f, cellH * 0.12f);
			drawPanel(x + (cellW - dot) / 2, y + cellH * 0.78f - dot / 2, dot, dot, theme->TextSmall.color, dot / 2);
		}
	}
}

std::vector<HelpPrompt> GuiGalleryCalendar::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt("lr", mLevel == DAYS ? _("MONTH") : mLevel == MONTHS ? _("YEAR") : _("DECADE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, mLevel == DAYS ? _("GO") : _("ZOOM IN")));
	if (mLevel != DECADES)
		prompts.push_back(HelpPrompt("x", _("ZOOM OUT")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CLOSE")));
	return prompts;
}
