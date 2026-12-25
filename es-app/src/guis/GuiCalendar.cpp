#include "guis/GuiCalendar.h"

#include "InputConfig.h"
#include "LocaleES.h"
#include "Sound.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"

#include <algorithm>
#include <cmath>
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

// The first letters of a name (of any alphabet)
static std::string shortName(const std::string& name)
{
	size_t end = 0;
	for (int letter = 0; letter < 3 && end < name.size(); letter++)
		end = Utils::String::nextCursor(name, end);
	return name.substr(0, end);
}

static std::string monthName(int month)
{
	tm local = {};
	local.tm_mon = month - 1;
	local.tm_mday = 1;

	return Utils::String::toUpper(EsLocale::formatTime("%B", local));
}

GuiCalendar::GuiCalendar(Window* window, int start, const std::function<void(int)>& onPick, const std::set<int>& days)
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

		mWeekdays.push_back(shortName(Utils::String::toUpper(EsLocale::formatTime("%a", local))));
	}
}

bool GuiCalendar::hasDays(int from, int to) const
{
	auto it = mDays.lower_bound(from);
	return it != mDays.end() && *it <= to;
}

// What is on the grid for the level
GuiCalendar::Grid GuiCalendar::buildGrid() const
{
	Grid grid;
	std::vector<Cell>& cells = grid.cells;

	if (mLevel == DAYS)
	{
		grid.columns = 7;
		grid.header = mWeekdays;
		grid.title = monthName(mMonth) + " " + std::to_string(mYear);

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

		grid.selected = weekday + mDay - 1;
	}
	else if (mLevel == MONTHS)
	{
		grid.columns = 4;
		grid.title = std::to_string(mYear);

		for (int m = 1; m <= 12; m++)
			cells.push_back({ shortName(monthName(m)), false, hasDays(mYear * 10000 + m * 100 + 1, mYear * 10000 + m * 100 + 31) });

		grid.selected = mMonth - 1;
	}
	else if (mLevel == YEARS)
	{
		grid.columns = 4;
		const int start = mYear / 10 * 10;
		grid.title = std::to_string(start) + " - " + std::to_string(start + 9);

		for (int y = start - 1; y <= start + 10; y++)
			cells.push_back({ std::to_string(y), y < start || y > start + 9, hasDays(y * 10000 + 101, y * 10000 + 1231) });

		grid.selected = mYear - (start - 1);
	}
	else
	{
		grid.columns = 4;
		const int decade = mYear / 10; // 202 for 2020
		const int base = decade / 12 * 12;
		grid.title = std::to_string(base * 10) + " - " + std::to_string((base + 11) * 10 + 9);

		for (int i = 0; i < 12; i++)
		{
			const int start = (base + i) * 10;
			cells.push_back({ std::to_string(start) + "s", false, hasDays(start * 10000 + 101, (start + 9) * 10000 + 1231) });
		}

		grid.selected = decade - base;
	}

	return grid;
}

// Along the grid of the level: days (across the months), months, years or decades
void GuiCalendar::move(int step)
{
	if (mLevel == DAYS)
		civilFromDays(daysFromCivil(mYear, mMonth, mDay) + step, mYear, mMonth, mDay);
	else
		addMonths(mLevel == MONTHS ? step : mLevel == YEARS ? step * 12 : step * 120);

	mYear = std::max(1970, std::min(mYear, 2999));
	Sound::navigation(Sound::Nav::Scroll);
}

// The period before or after: a month, a year, a decade, or the 12 decades that are shown
void GuiCalendar::turnPage(int step)
{
	addMonths(mLevel == DAYS ? step : mLevel == MONTHS ? step * 12 : mLevel == YEARS ? step * 120 : step * 1440);
	mYear = std::max(1970, std::min(mYear, 2999));
	Sound::navigation(Sound::Nav::Scroll);
}

void GuiCalendar::addMonths(int count)
{
	const int months = mYear * 12 + mMonth - 1 + count;
	mYear = months / 12;
	mMonth = months % 12 + 1;
	mDay = std::min(mDay, monthLength(mYear, mMonth));
}

// A zooms in: month of the year, year of the decade... and on a day, chooses it
bool GuiCalendar::accept()
{
	if (mLevel == DAYS)
	{
		const int key = mYear * 10000 + mMonth * 100 + mDay;
		if (!mDays.empty() && mDays.count(key) == 0)
			return true; // (nothing that day)

		auto callback = mOnPick;
		close();
		if (callback)
			callback(key);

		return true;
	}

	mLevel = (Level)(mLevel - 1);
	Sound::navigation(Sound::Nav::Select);
	return true;
}

void GuiCalendar::zoomOut()
{
	if (mLevel == DECADES)
		return;

	mLevel = (Level)(mLevel + 1);
	Sound::navigation(Sound::Nav::Back);
}

TextComponent* GuiCalendar::text(size_t index)
{
	while (mTexts.size() <= index)
		mTexts.push_back(std::unique_ptr<TextComponent>(new TextComponent(mWindow)));

	return mTexts[index].get();
}

GuiCalendar::Layout GuiCalendar::layoutOf(const Grid& grid) const
{
	Layout at;
	at.w = std::min(mSize.x() * 0.9f, mSize.y() * 0.95f);
	at.h = mSize.y() * 0.8f;
	at.x = (mSize.x() - at.w) / 2.0f;
	at.y = (mSize.y() - at.h) / 2.0f;

	const float pad = at.w * 0.04f;
	const int rows = std::max(1, (int)((grid.cells.size() + grid.columns - 1) / grid.columns));
	at.gridTop = at.y + pad * 0.5f + at.h * (grid.header.empty() ? 0.1f : 0.16f); // (after the title, and the names of the columns)
	at.cellW = (at.w - 2 * pad) / grid.columns;
	const float room = at.y + at.h - pad * 1.6f - at.gridTop;
	at.cellH = std::min(at.cellW, room / rows);
	if (grid.header.empty())
		at.gridTop += (room - at.cellH * rows) / 2.0f;
	return at;
}

bool GuiCalendar::input(InputConfig* config, Input input)
{
	if (input.value == 0)
		return GuiComponent::input(config, input);

	const int columns = buildGrid().columns;

	if (config->isMappedLike("left", input))
		move(-1);
	else if (config->isMappedLike("right", input))
		move(1);
	else if (config->isMappedLike("up", input))
		move(-columns);
	else if (config->isMappedLike("down", input))
		move(columns);
	else if (config->isMappedTo("pageup", input))
		turnPage(-1);
	else if (config->isMappedTo("pagedown", input))
		turnPage(1);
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

bool GuiCalendar::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;
	if (!pressed)
		return true;

	const Grid grid = buildGrid();
	const Layout at = layoutOf(grid);

	// (out of the window it closes, as the menus do)
	if (x < at.x || x >= at.x + at.w || y < at.y || y >= at.y + at.h)
	{
		close();
		return true;
	}

	if (y < at.y + at.h * 0.1f) // (the title)
	{
		zoomOut();
		return true;
	}

	const int column = (int)std::floor((x - at.x - (at.w - at.cellW * grid.columns) / 2.0f) / at.cellW);
	const int row = (int)std::floor((y - at.gridTop) / at.cellH);
	const int cell = row * grid.columns + column;
	if (column < 0 || column >= grid.columns || row < 0 || cell >= (int)grid.cells.size() || grid.cells[cell].text.empty())
		return true;

	if (cell != grid.selected)
		move(cell - grid.selected);
	accept();
	return true;
}

void GuiCalendar::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);

	auto theme = ThemeData::getMenuTheme();
	const Grid grid = buildGrid();
	const Layout at = layoutOf(grid);
	const float radius = uiRadius();
	const float left = at.x + (at.w - at.cellW * grid.columns) / 2.0f;

	// what is behind goes dark
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x000000A0);
	drawRaised(mWindow, trans, at.x, at.y, at.w, at.h, menuPanelColor(), radius);

	size_t used = 0;
	auto draw = [&](const std::string& value, const std::shared_ptr<Font>& font, unsigned int color, float x, float y, float w, float h)
	{
		TextComponent* label = text(used++);
		label->setFont(font);
		label->setColor(color);
		label->setHorizontalAlignment(ALIGN_CENTER);
		label->setVerticalAlignment(ALIGN_CENTER);
		label->setText(value);
		label->setPosition(x, y);
		label->setSize(w, h);
		label->render(trans);
	};

	draw(grid.title, theme->Title.font, theme->Text.color, at.x, at.y + at.w * 0.02f, at.w, at.h * 0.1f);

	const float headerH = at.h * 0.06f;
	for (size_t i = 0; i < grid.header.size(); i++)
		draw(grid.header[i], theme->TextSmall.font, faintText(0x90), left + i * at.cellW, at.gridTop - headerH, at.cellW, headerH);

	for (size_t i = 0; i < grid.cells.size(); i++)
	{
		const Cell& cell = grid.cells[i];
		const float x = left + (int)(i % grid.columns) * at.cellW;
		const float y = at.gridTop + (int)(i / grid.columns) * at.cellH;

		Renderer::setMatrix(trans); // (drawing text changes it)

		if ((int)i == grid.selected)
		{
			drawPanel(x + at.cellW * 0.06f, y + at.cellH * 0.06f, at.cellW * 0.88f, at.cellH * 0.88f, faintText(0x28), radius);
			drawOutline(x + at.cellW * 0.06f, y + at.cellH * 0.06f, at.cellW * 0.88f, at.cellH * 0.88f, theme->Text.color, uiLine(), radius);
		}

		if (cell.text.empty())
			continue;

		draw(cell.text, theme->Text.font, cell.dimmed ? faintText(0x60) : theme->Text.color, x, y - (cell.dot ? at.cellH * 0.08f : 0.0f), at.cellW, at.cellH);

		if (cell.dot)
		{
			Renderer::setMatrix(trans);
			const float dot = std::max(4.0f, at.cellH * 0.12f);
			drawPanel(x + (at.cellW - dot) / 2, y + at.cellH * 0.78f - dot / 2, dot, dot, theme->TextSmall.color, dot / 2);
		}
	}

	mWindow->renderHelpPromptsEarly(parentTrans); // (over a page there is none)
}

std::vector<HelpPrompt> GuiCalendar::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt("lr", mLevel == DAYS ? _("MONTH") : mLevel == MONTHS ? _("YEAR") : _("DECADE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, mLevel != DAYS ? _("ZOOM IN") : mDays.empty() ? _("SELECT") : _("GO")));
	if (mLevel != DECADES)
		prompts.push_back(HelpPrompt("x", _("ZOOM OUT")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CLOSE")));
	return prompts;
}
