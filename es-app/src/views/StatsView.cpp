#include "Sound.h"
#include "views/StatsView.h"

#include "guis/GuiSettings.h"
#include "views/MainTabs.h"
#include "views/ViewController.h"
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

static const int REPEAT_DELAY = 380;
static const int REPEAT_RATE = 85;

StatsView::StatsView(Window* window)
	: GuiComponent(window), mFilter(0), mTop(5), mScrolling(false), mAreaY(0), mAreaH(0), mContentH(0), mLine(0), mScroll(0), mTarget(0),
	mHeldDy(0), mHeldMs(0)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	for (SystemData* system : SystemData::sSystemVector)
		if (!system->isCollection() && !system->isHomeOnly() && system->getGameCountInfo()->visibleGames > 0)
			mSystems.push_back(system);

	rebuild();
}

// Back to Home, which is where the statistics hang from
void StatsView::close()
{
	mHeldDy = 0;
	ViewController::get()->goToTab(TAB_HOME);
}

// What was played may have changed since it was last shown
void StatsView::onShow()
{
	GuiComponent::onShow();
	mHeldDy = 0;
	rebuild();
}

// The menu of Select, as the one of Home: the filter and how many entries the lists have; both are kept
void StatsView::openOptions()
{
	auto s = new GuiSettings(mWindow, _("STATISTICS"), "", nullptr, true);

	std::vector<std::pair<std::string, std::string>> systems;
	systems.push_back(std::make_pair(_("ALL SYSTEMS"), std::string()));
	for (SystemData* system : mSystems)
		systems.push_back(std::make_pair(Utils::String::toUpper(system->getFullName()), system->getName()));
	s->addOptionList(_("SYSTEM"), systems, "StatsSystem", true);

	std::vector<std::pair<std::string, std::string>> tops;
	for (int top : TOP_STEPS)
		tops.push_back(std::make_pair(_("TOP") + " " + std::to_string(top), std::to_string(top)));
	s->addOptionList(_("ENTRIES IN THE LISTS"), tops, "StatsTop", true);

	s->onFinalize([this]
	{
		mTarget = mScroll = 0;
		rebuild();
	});

	mWindow->pushGui(s);
}

void StatsView::addBox(float x, float y, float w, float h, unsigned int color)
{
	(mScrolling ? mScrollBoxes : mBoxes).push_back({ x, y, w, h, color, uiRadius() });
}

void StatsView::addText(const std::string& text, float x, float y, float w, float h, float size, int align, unsigned int color, bool title)
{
	auto theme = ThemeData::getMenuTheme();

	std::unique_ptr<TextComponent> t(new TextComponent(mWindow));
	t->setFont(Font::get((int)std::max(8.0f, size), (title ? theme->Title.font : theme->Text.font)->getPath()));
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

	for (SystemData* system : mSystems)
	{
		if (mFilter > 0 && system != mSystems[mFilter - 1])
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
			perSystem[system] += stat.seconds;
			played++;
			games.push_back(stat);
		}
	}

	// the layout
	auto theme = ThemeData::getMenuTheme();
	const float W = mSize.x(), H = mSize.y();
	const float margin = W * 0.03f;
	const float gap = H * 0.025f;
	const float top = H * 0.115f;
	const float chooserH = H * 0.06f;
	const float rowOneY = top + chooserH + gap;
	const float rowOneH = H * 0.2f;
	const unsigned int text = theme->Text.color;
	const unsigned int soft = (text & 0xFFFFFF00) | 0xA8;
	const unsigned int white = 0xFFFFFFFF;
	const float colW = (W - 2 * margin - 2 * gap) / 3;

	auto col = [&](int i) { return margin + i * (colW + gap); };

	// what the numbers are about
	const std::string scope = mFilter == 0 ? _("ALL SYSTEMS") : Utils::String::toUpper(mSystems[mFilter - 1]->getFullName());
	addText(_("STATISTICS"), margin, top, W * 0.3f, chooserH, chooserH * 0.5f, ALIGN_LEFT, text, true);
	addText(scope + "  -  " + _("TOP") + " " + std::to_string(mTop), W * 0.3f, top, W - W * 0.3f - margin, chooserH, chooserH * 0.42f, ALIGN_RIGHT, text);

	// the big numbers, on solid colors
	struct Big { unsigned int color; std::string head; std::string value; std::string foot; };
	const int percent = count > 0 ? played * 100 / count : 0;
	const int tenths = played > 0 ? launches * 10 / played : 0;
	const Big bigs[3] =
	{
		{ 0x0C3C9AFF, _("PLAY TIME"), duration(total), played > 0 ? _("AVERAGE") + " " + duration(total / played) : "" },
		{ 0x4B36A8FF, _("LAUNCHES"), std::to_string(launches), played > 0 ? _("AVERAGE") + " " + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) : "" },
		{ 0x0A8F82FF, _("GAMES PLAYED"), std::to_string(played) + " / " + std::to_string(count), "" }
	};

	for (int i = 0; i < 3; i++)
	{
		const float x = col(i);
		addBox(x, rowOneY, colW, rowOneH, bigs[i].color);
		addText(bigs[i].head, x + colW * 0.06f, rowOneY + rowOneH * 0.08f, colW * 0.88f, rowOneH * 0.2f, rowOneH * 0.14f, ALIGN_LEFT, white, true);
		addText(bigs[i].value, x + colW * 0.06f, rowOneY + rowOneH * 0.28f, colW * 0.88f, rowOneH * 0.42f, rowOneH * 0.34f, ALIGN_LEFT, white, true);
		addText(bigs[i].foot, x + colW * 0.06f, rowOneY + rowOneH * 0.72f, colW * 0.88f, rowOneH * 0.18f, rowOneH * 0.12f, ALIGN_LEFT, 0xFFFFFFC8);
	}

	// the share of the library that has been played, as a bar in the third
	{
		const float x = col(2) + colW * 0.06f, y = rowOneY + rowOneH * 0.76f, w = colW * 0.88f, h = rowOneH * 0.08f;
		addBox(x, y, w, h, 0xFFFFFF50);
		addBox(x, y, w * percent / 100.0f, h, 0xFFFFFFFF);
		addText(std::to_string(percent) + "%", x, rowOneY + rowOneH * 0.5f, w, rowOneH * 0.22f, rowOneH * 0.14f, ALIGN_RIGHT, white, true);
	}

	// the lists: they scroll in the room that is left under the numbers
	mAreaY = rowOneY + rowOneH + gap;
	mAreaH = H - H * 0.085f - mAreaY;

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
	// the panels reach the foot of the area (more when the lists are longer: then they scroll)
	const float panelH = std::max(headH + rows * mLine + mLine * 0.3f, mAreaH);
	mContentH = panelH;

	auto panel = [&](int i, const std::string& head)
	{
		addBox(col(i), 0, colW, panelH, (text & 0xFFFFFF00) | (lightScheme() ? 0x1C : 0x14));
		addText(head, col(i) + colW * 0.05f, H * 0.005f, colW * 0.9f, headH, headH * 0.5f, ALIGN_LEFT, text, true);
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
		addText(name, x, y, w * 0.66f, mLine * 0.74f, lineText, ALIGN_LEFT, text);
		addText(value, x + w * 0.66f, y, w * 0.34f, mLine * 0.74f, lineText, ALIGN_RIGHT, soft);
	};

	panel(0, _("MOST PLAYED"));
	for (int r = 0; r < rows && r < (int)byTime.size(); r++)
		line(0, r, byTime[r].game->getName(), duration(byTime[r].seconds), (float)byTime[r].seconds / (float)byTime[0].seconds, 0x0A8F82FF);

	panel(1, _("RECENTLY PLAYED"));
	for (int r = 0; r < rows && r < (int)byDate.size(); r++)
		line(1, r, byDate[r].game->getName(), dayOf(byDate[r].last), -1, 0);

	if (mFilter == 0)
	{
		panel(2, _("TIME BY SYSTEM"));
		for (int r = 0; r < rows && r < (int)bySystem.size(); r++)
			line(2, r, bySystem[r].system->getFullName(), duration(bySystem[r].seconds), (float)bySystem[r].seconds / (float)bySystem[0].seconds, 0xB0346FFF);
	}
	else
	{
		panel(2, _("MOST LAUNCHED"));
		for (int r = 0; r < rows && r < (int)byPlays.size(); r++)
			line(2, r, byPlays[r].game->getName(), std::to_string(byPlays[r].plays) + "x", (float)byPlays[r].plays / (float)byPlays[0].plays, 0xB0346FFF);
	}

	if (games.empty())
		addText(_("NOTHING PLAYED YET"), margin, headH, W - 2 * margin, mAreaH - headH, H * 0.04f, ALIGN_CENTER, soft);

	mScrolling = false;
	mTarget = std::min(mTarget, std::max(0.0f, mContentH - mAreaH));
	mScroll = std::min(mScroll, mTarget);
}

void StatsView::scrollBy(int lines)
{
	const float maxScroll = std::max(0.0f, mContentH - mAreaH);
	const float before = mTarget;
	mTarget = std::min(std::max(mTarget + lines * mLine, 0.0f), maxScroll);
	if (mTarget != before)
		Sound::navigation(Sound::Nav::Scroll);
}

bool StatsView::input(InputConfig* config, Input input)
{
	const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;
	if (dy != 0)
	{
		if (input.value != 0)
		{
			scrollBy(dy);
			mHeldDy = dy;
			mHeldMs = -REPEAT_DELAY;
		}
		else
			mHeldDy = 0; // (the release of a hat or an axis matches all of its directions)

		return true;
	}

	if (input.value != 0)
	{
		if (config->isMappedTo("select", input))
		{
			openOptions();
			return true;
		}

		if (config->isMappedTo(BUTTON_BACK, input))
		{
			close();
			return true;
		}
	}

	return GuiComponent::input(config, input);
}

bool StatsView::onMouseClick(int button, bool pressed, int x, int y)
{
	(void)x;
	if (button != 1)
		return false;

	if (pressed)
	{
		mPressed = true;
		mDragging = false;
		mPressY = y;
		mPressScroll = mScroll;
		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPressed)
		return false;

	mWindow->releaseMouseCapture();
	mPressed = false;
	mDragging = false;
	return true;
}

void StatsView::onMouseMove(int x, int y)
{
	(void)x;
	if (!mPressed)
		return;

	// a press that travels is a scroll
	const float travelled = (float)(y - mPressY);
	if (!mDragging && std::fabs(travelled) > std::max(8.0f, mSize.y() * 0.015f))
		mDragging = true;

	if (mDragging)
	{
		// the lists go with the finger
		mTarget = mScroll = std::min(std::max(mPressScroll - travelled, 0.0f), std::max(0.0f, mContentH - mAreaH));
	}
}

bool StatsView::onMouseWheel(int delta)
{
	scrollBy(-delta);
	return true;
}

void StatsView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	// the repeat ends when something else has the input (its release would not come here)
	if (mWindow->peekGui() != ViewController::get())
		mHeldDy = 0;

	if (mHeldDy != 0)
	{
		mHeldMs += deltaTime;
		while (mHeldMs >= REPEAT_RATE)
		{
			mHeldMs -= REPEAT_RATE;
			scrollBy(mHeldDy);
		}
	}

	const float step = std::min(1.0f, deltaTime / 90.0f);
	mScroll += (mTarget - mScroll) * step;
	if (fabsf(mTarget - mScroll) < 0.5f)
		mScroll = mTarget;
}

void StatsView::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	// the same gradient of grays as Apps: from dark gray to black, or from very light gray to a less light one under a light scheme
	if (lightScheme())
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0xF0F0F0FF, 0xD2D2D2FF, true);
	else
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x2E2E2EFF, 0x000000FF, true);

	auto drawBox = [&](const Transform4x4f& t, const Box& box)
	{
		Renderer::setMatrix(t);
		if (box.h > uiLine() * 3 && box.w > uiLine() * 3 && box.radius > 0 && box.h > box.radius * 1.5f)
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
	Renderer::pushClipRect(Renderer::Rect((int)trans.translation().x(), (int)(trans.translation().y() + mAreaY), (int)mSize.x(), (int)mAreaH));

	for (const Box& box : mScrollBoxes)
		drawBox(area, box);

	for (auto& t : mScrollTexts)
		t->render(area);

	Renderer::popClipRect();

	// where the lists are, if they do not fit
	if (mContentH > mAreaH)
	{
		const float barW = mSize.x() * 0.004f;
		const float barH = mAreaH * mAreaH / mContentH;
		const float barY = mAreaY + (mAreaH - barH) * (mScroll / (mContentH - mAreaH));
		Renderer::setMatrix(trans);
		Renderer::drawRect(mSize.x() - mSize.x() * 0.015f, barY, barW, barH, ThemeData::getMenuTheme()->Text.color & 0xFFFFFFA0);
	}

}

std::vector<HelpPrompt> StatsView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down", _("SCROLL")));
	prompts.push_back(HelpPrompt("select", _("OPTIONS")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
