#include "Sound.h"
#include "views/StatsView.h"

#include "guis/GuiMenu.h"
#include "guis/GuiSettings.h"
#include "views/Palette.h"
#include "views/MainTabs.h"
#include "UiMetrics.h"
#include "views/ViewController.h"
#include "Library.h"
#include "FileData.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "MetaData.h"
#include "Settings.h"
#include "SystemData.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <map>

namespace
{
	struct GameStat
	{
		FileData* game;
		long seconds;
		int plays;
		std::string last;
	};

	struct SystemStat
	{
		SystemData* system;
		long seconds;
	};

	std::string fitText(const std::shared_ptr<Font>& font, const std::string& text, float width)
	{
		if (font->sizeText(text).x() <= width)
			return text;

		std::string cut = text;
		while (!cut.empty() && font->sizeText(cut + "...").x() > width)
			cut = Utils::String::trim(cut.substr(0, Utils::String::prevCursor(cut, cut.size())));

		return cut + "...";
	}

	// 3 h 25 min, or 40 min
	std::string duration(long seconds)
	{
		const long minutes = seconds / 60;
		if (minutes < 60)
			return std::to_string(minutes) + " " + _("MIN");

		return std::to_string(minutes / 60) + " " + _("H") + " " + std::to_string(minutes % 60) + " " + _("MIN");
	}

	std::string dayOf(const std::string& stamp)
	{
		if (stamp.size() < 8)
			return "";

		return stamp.substr(0, 4) + "-" + stamp.substr(4, 2) + "-" + stamp.substr(6, 2);
	}
}

// How many entries the lists can have
static const int TOP_STEPS[] = { 5, 10, 25, 50, 100 };

StatsView::StatsView(Window* window)
	: ScrollPage(window, _("STATISTICS")), mFilter(0), mTop(5), mScrolling(false), mAreaY(0), mAreaH(0), mContentH(0), mLine(0)
{
	mPageHeader->setOverPicture(true);
}

// As behind a menu in a window: the theme's fade, over the color that contrasts with its text
void StatsView::renderBackdrop(const Transform4x4f& trans)
{
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), Palette::BACKGROUND.of(lightScheme()));
	mWindow->renderMenuFade(trans);
}

// What was played may have changed since it was last shown
void StatsView::onShow()
{
	ScrollPage::onShow();
	rebuild();
}

// Its options: the filter and how many entries the lists have; both are kept
void StatsView::openOptions()
{
	mHeld.release();

	auto s = new GuiSettings(mWindow, _("STATISTICS"), "", nullptr, true);

	std::vector<std::pair<std::string, std::string>> systems;
	systems.push_back(std::make_pair(_("ALL SYSTEMS"), std::string()));
	for (SystemData* system : mSystems)
		systems.push_back(std::make_pair(Utils::String::toUpper(system->getFullName()), system->getName()));
	s->addOptionList(_("SYSTEM"), systems, "StatsSystem", true, nullptr, ":/icons/retrobox-gamepad.svg");

	std::vector<std::pair<std::string, std::string>> tops;
	for (int top : TOP_STEPS)
		tops.push_back(std::make_pair(_("TOP") + " " + std::to_string(top), std::to_string(top)));
	s->addOptionList(_("ENTRIES IN THE LISTS"), tops, "StatsTop", true, nullptr, ":/icons/list-ordered.svg");

	s->onFinalize([this]
	{
		rebuild();
		scrollTo(0, true);
	});

	GuiMenu::addHomeEntry(s->getMenu(), mWindow);
	mWindow->pushGui(s);
}

void StatsView::addBox(float x, float y, float w, float h, unsigned int color, Look look)
{
	(mScrolling ? mScrollBoxes : mBoxes).push_back({ x, y, w, h, color, uiRadius(), look });
}

void StatsView::addText(const std::string& text, float x, float y, float w, float h, float size, int align, unsigned int color)
{
	std::unique_ptr<TextComponent> t(new TextComponent(mWindow));
	t->setFont(UiMetrics::textFont((int)std::max(8.0f, size)));
	t->setHorizontalAlignment((Alignment)align);
	t->setVerticalAlignment(ALIGN_CENTER);
	t->setColor(color);
	t->setPosition(x, y);
	t->setSize(w, h);
	t->setText(fitText(t->getFont(), text, w));
	(mScrolling ? mScrollTexts : mTexts).push_back(std::move(t));
}

// Everything is worked out again when the options change: it is a handful of numbers
void StatsView::rebuild()
{
	mSystems.clear();
	for (SystemData* system : SystemData::sSystemVector)
		if (!system->isCollection() && !system->isHomeOnly() && (system->getGameCountInfo()->visibleGames > 0 || system->isGroupSystem()) && !system->isGroupChildSystem())
			mSystems.push_back(system);

	// what was chosen in the menu (a system that is not there any more means all of them)
	mFilter = 0;
	const std::string chosen = Settings::getInstance()->getString("StatsSystem");
	for (size_t i = 0; i < mSystems.size(); i++)
		if (mSystems[i]->getName() == chosen)
			mFilter = (int)i + 1;

	mTop = std::max(1, atoi(Settings::getInstance()->getString("StatsTop").c_str()));

	mBoxes.clear();
	mTexts.clear();
	mScrollBoxes.clear();
	mScrollTexts.clear();
	mScrolling = false;

	// the numbers: a game is played when it has been launched or has time (a game that was never played has the
	// date ES gives it, so the date says nothing)
	std::vector<GameStat> games;
	std::map<SystemData*, long> perSystem;
	long total = 0;
	int launches = 0, played = 0, count = 0;

	for (SystemData* system : SystemData::sSystemVector)
	{
		if (system->isCollection() || system->isHomeOnly() || system->getGameCountInfo()->visibleGames <= 0)
			continue;

		SystemData* displaySystem = system->getParentGroupSystem();
		if (mFilter > 0 && displaySystem != mSystems[mFilter - 1])
			continue;

		for (FileData* game : system->getRootFolder()->getFilesRecursive(GAME))
		{
			count++;
			GameStat stat;
			stat.game = game;
			stat.seconds = game->getMetadata().getInt(MetaDataId::GameTime);
			stat.plays = game->getMetadata().getInt(MetaDataId::PlayCount);
			stat.last = game->getMetadata().get(MetaDataId::LastPlayed);

			if (stat.plays <= 0 && stat.seconds <= 0)
				continue;

			if (stat.last.compare(0, 4, "1971") < 0)
				stat.last.clear();

			total += stat.seconds;
			launches += stat.plays;
			perSystem[displaySystem] += stat.seconds;
			played++;
			games.push_back(stat);
		}
	}

	// the layout
	auto theme = ThemeData::getMenuTheme();
	const float W = mSize.x(), H = mSize.y();
	const float margin = UiMetrics::pageMargin();
	const float gap = H * 0.025f;
	const float rowOneY = viewTop();
	const float rowOneH = H * 0.2f;
	const unsigned int text = theme->Text.color;
	const unsigned int soft = (text & 0xFFFFFF00) | 0xA8;
	const unsigned int white = 0xFFFFFFFF;
	const float colW = (W - 2 * margin - 2 * gap) / 3;

	auto col = [&](int i) { return margin + i * (colW + gap); };

	// what the numbers are about
	const std::string scope = mFilter == 0 ? _("ALL SYSTEMS") : Utils::String::toUpper(mSystems[mFilter - 1]->getFullName());
	mPageHeader->setDetail(scope + "  -  " + _("TOP") + " " + std::to_string(mTop));

	// the big numbers, on solid colors: the accent of the theme and the color of the titles of its subsections, dark enough for
	// white letters (each box a shade darker than the one before, as a theme may have only one color)
	const unsigned int accent = cursorColor(), group = theme->Group.color;
	const auto shade = [](unsigned int color, float amount)
	{
		const float bright = ThemeData::ThemeMenu::luminance(color);
		const float factor = amount * (bright > 0.35f ? 0.35f / bright : 1.0f);
		const auto part = [&](int shift) { return (unsigned int)(((color >> shift) & 0xFF) * factor) << shift; };
		return part(24) | part(16) | part(8) | 0xFF;
	};
	struct Big { unsigned int color; std::string head; std::string value; std::string foot; };
	const int percent = count > 0 ? played * 100 / count : 0;
	const int tenths = played > 0 ? launches * 10 / played : 0;
	const Big bigs[3] =
	{
		{ shade(accent, 1.0f), _("PLAY TIME"), duration(total), played > 0 ? _("AVERAGE") + " " + duration(total / played) : "" },
		{ shade(group, 0.85f), _("LAUNCHES"), std::to_string(launches), played > 0 ? _("AVERAGE") + " " + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) : "" },
		{ shade(accent, 0.7f), _("GAMES PLAYED"), std::to_string(played) + " / " + std::to_string(count), "" }
	};

	for (int i = 0; i < 3; i++)
	{
		const float x = col(i);
		addBox(x, rowOneY, colW, rowOneH, bigs[i].color, Look::Raised);
		addText(bigs[i].head, x + colW * 0.06f, rowOneY + rowOneH * 0.08f, colW * 0.88f, rowOneH * 0.2f, rowOneH * 0.14f, ALIGN_LEFT, white);
		addText(bigs[i].value, x + colW * 0.06f, rowOneY + rowOneH * 0.28f, colW * 0.88f, rowOneH * 0.42f, rowOneH * 0.34f, ALIGN_LEFT, white);
		addText(bigs[i].foot, x + colW * 0.06f, rowOneY + rowOneH * 0.72f, colW * 0.88f, rowOneH * 0.18f, rowOneH * 0.12f, ALIGN_LEFT, 0xFFFFFFC8);
	}

	// the share of the library that has been played, as a bar in the third
	{
		const float x = col(2) + colW * 0.06f, y = rowOneY + rowOneH * 0.76f, w = colW * 0.88f, h = rowOneH * 0.08f;
		addBox(x, y, w, h, 0xFFFFFF50);
		addBox(x, y, w * percent / 100.0f, h, 0xFFFFFFFF);
		addText(std::to_string(percent) + "%", x, rowOneY + rowOneH * 0.5f, w, rowOneH * 0.22f, rowOneH * 0.14f, ALIGN_RIGHT, white);
	}

	// the lists: they scroll in the room that is left under the numbers
	mAreaY = rowOneY + rowOneH + gap;
	mAreaH = UiMetrics::pageBottom() - mAreaY;

	std::vector<GameStat> byTime = games;
	std::stable_sort(byTime.begin(), byTime.end(), [](const GameStat& a, const GameStat& b) { return a.seconds > b.seconds; });
	while (!byTime.empty() && byTime.back().seconds <= 0)
		byTime.pop_back();

	std::vector<GameStat> byDate;
	for (const GameStat& stat : games)
		if (!stat.last.empty())
			byDate.push_back(stat);
	std::stable_sort(byDate.begin(), byDate.end(), [](const GameStat& a, const GameStat& b) { return a.last > b.last; });

	// by system when they are all, the most launched when it is one
	std::vector<SystemStat> bySystem;
	std::vector<GameStat> byPlays = games;
	if (mFilter == 0)
	{
		for (auto& entry : perSystem)
			if (entry.second > 0)
				bySystem.push_back({ entry.first, entry.second });

		std::stable_sort(bySystem.begin(), bySystem.end(), [](const SystemStat& a, const SystemStat& b) { return a.seconds > b.seconds; });
	}
	else
	{
		std::stable_sort(byPlays.begin(), byPlays.end(), [](const GameStat& a, const GameStat& b) { return a.plays > b.plays; });
		while (!byPlays.empty() && byPlays.back().plays <= 0)
			byPlays.pop_back();
	}

	const size_t thirdSize = mFilter == 0 ? bySystem.size() : byPlays.size();
	const int rows = std::max(1, (int)std::min<size_t>(mTop, std::max(byTime.size(), std::max(byDate.size(), thirdSize))));

	mScrolling = true;
	mLine = H * 0.06f;
	const float headH = H * 0.07f;
	const float lineText = std::min(mLine * 0.5f, W * 0.017f);
	// the panels reach the foot of the area, but for a gap (more when the lists are longer: then they scroll)
	const float panelH = std::max(headH + rows * mLine + mLine * 0.3f, mAreaH - gap);
	mContentH = panelH + gap;

	auto panel = [&](int i, const std::string& head)
	{
		addBox(col(i), 0, colW, panelH, pagePanelColor(), Look::Card);
		addText(head, col(i) + colW * 0.05f, H * 0.005f, colW * 0.9f, headH, rowOneH * 0.14f, ALIGN_LEFT, text);
	};

	auto rowY = [&](int r) { return headH + r * mLine; };

	// a name, a value and (if given) a bar of that share
	auto line = [&](int i, int r, const std::string& name, const std::string& value, float fraction, unsigned int bar)
	{
		const float x = col(i) + colW * 0.05f, w = colW * 0.9f, y = rowY(r);
		if (fraction >= 0)
		{
			addBox(x, y + mLine * 0.78f, w, mLine * 0.1f, (text & 0xFFFFFF00) | 0x28);
			addBox(x, y + mLine * 0.78f, w * fraction, mLine * 0.1f, bar);
		}
		// (the value is always whole: the name has what is left)
		const float valueW = std::ceil(UiMetrics::textFont((int)std::max(8.0f, lineText))->sizeText(value).x()) + 1.0f;
		addText(name, x, y, w - valueW - w * 0.04f, mLine * 0.74f, lineText, ALIGN_LEFT, text);
		addText(value, x + w - valueW, y, valueW, mLine * 0.74f, lineText, ALIGN_RIGHT, soft);
	};

	panel(0, _("MOST PLAYED"));
	for (int r = 0; r < rows && r < (int)byTime.size(); r++)
		line(0, r, byTime[r].game->getName(), duration(byTime[r].seconds), (float)byTime[r].seconds / (float)byTime[0].seconds, accent | 0xFF);

	panel(1, _("RECENTLY PLAYED"));
	for (int r = 0; r < rows && r < (int)byDate.size(); r++)
		line(1, r, byDate[r].game->getName(), dayOf(byDate[r].last), -1, 0);

	if (mFilter == 0)
	{
		panel(2, _("TIME BY SYSTEM"));
		for (int r = 0; r < rows && r < (int)bySystem.size(); r++)
			line(2, r, bySystem[r].system->getFullName(), duration(bySystem[r].seconds), (float)bySystem[r].seconds / (float)bySystem[0].seconds, group | 0xFF);
	}
	else
	{
		panel(2, _("MOST LAUNCHED"));
		for (int r = 0; r < rows && r < (int)byPlays.size(); r++)
			line(2, r, byPlays[r].game->getName(), std::to_string(byPlays[r].plays) + "x", (float)byPlays[r].plays / (float)byPlays[0].plays, group | 0xFF);
	}

	if (games.empty())
		addText(Library::pending() ? _("Loading...") : _("NOTHING PLAYED YET"), margin, headH, W - 2 * margin, mAreaH - headH, H * 0.025f, ALIGN_CENTER, soft);

	mScrolling = false;
	scrollTo(mTarget);
}

void StatsView::move(int, int dy)
{
	const float before = mTarget;
	scrollTo(mTarget + dy * mLine);
	if (mTarget != before)
		Sound::navigation(Sound::Nav::Scroll);
}

void StatsView::renderPage(const Transform4x4f& trans)
{
	auto drawBox = [&](const Transform4x4f& t, const Box& box)
	{
		Renderer::setMatrix(t);
		if (box.look == Look::Raised)
			drawRaised(mWindow, t, box.x, box.y, box.w, box.h, box.color, box.radius);
		else if (box.look == Look::Card)
			drawCard(box.x, box.y, box.w, box.h, box.color, box.radius);
		else if (box.h > uiLine() * 3 && box.w > uiLine() * 3 && box.radius > 0 && box.h > box.radius * 1.5f)
			drawPanel(box.x, box.y, box.w, box.h, box.color, box.radius);
		else
			Renderer::drawRect(box.x, box.y, box.w, box.h, box.color);
	};

	for (const Box& box : mBoxes)
		drawBox(trans, box);

	for (auto& t : mTexts)
		t->render(trans);

	// the lists, cut at the room they scroll in
	Transform4x4f area = trans;
	area.translate(Vector3f(0.0f, mAreaY - mScroll, 0.0f));
	Renderer::pushClipRect(Renderer::Rect((int)trans.translation().x(), (int)(trans.translation().y() + mAreaY - uiLine()), (int)mSize.x(), (int)(mAreaH + uiLine()))); // (with the edge of the shadows)

	for (const Box& box : mScrollBoxes)
		drawBox(area, box);

	for (auto& t : mScrollTexts)
		t->render(area);

	Renderer::popClipRect();
}

std::vector<HelpPrompt> StatsView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down", _("SCROLL")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("HOME")));
	return prompts;
}
