#include "views/StatsView.h"

#include "views/MainTabs.h"
#include "views/ViewController.h"
#include "FileData.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "MetaData.h"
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

void StatsView::open(Window* window)
{
	window->pushGui(new StatsView(window));
}

StatsView::StatsView(Window* window) : GuiComponent(window), mFilter(0)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	mWallpaper = std::unique_ptr<WallpaperView>(new WallpaperView(window));

	for (SystemData* system : SystemData::sSystemVector)
		if (!system->isCollection() && !system->isHomeOnly() && system->getGameCountInfo()->visibleGames > 0)
			mSystems.push_back(system);

	rebuild();
}

void StatsView::choose(int step)
{
	const int count = (int)mSystems.size() + 1;
	mFilter = (mFilter + step + count) % count;
	rebuild();
}

void StatsView::addBox(float x, float y, float w, float h, unsigned int color)
{
	mBoxes.push_back({ x, y, w, h, color, uiRadius() });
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
	mTexts.push_back(std::move(t));
}

// Everything is worked out again when the system changes: it is a handful of numbers
void StatsView::rebuild()
{
	mBoxes.clear();
	mTexts.clear();

	// the numbers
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

			total += stat.seconds;
			launches += stat.plays;
			perSystem[system] += stat.seconds;

			if (stat.plays > 0 || stat.seconds > 0 || !stat.last.empty())
			{
				played++;
				games.push_back(stat);
			}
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
	const float rowTwoY = rowOneY + rowOneH + gap;
	const float rowTwoH = H - H * 0.13f - rowTwoY;
	const float colW = (W - 2 * margin - 2 * gap) / 3;
	const unsigned int text = theme->Text.color;
	const unsigned int soft = (text & 0xFFFFFF00) | 0xA8;
	const unsigned int white = 0xFFFFFFFF;

	auto col = [&](int i) { return margin + i * (colW + gap); };

	// what the numbers are about
	const std::string scope = mFilter == 0 ? _("ALL SYSTEMS") : Utils::String::toUpper(mSystems[mFilter - 1]->getFullName());
	addText(_("STATISTICS"), margin, top, W * 0.3f, chooserH, chooserH * 0.5f, ALIGN_LEFT, text, true);
	addText("<  " + scope + "  >", W * 0.3f, top, W - W * 0.3f - margin, chooserH, chooserH * 0.42f, ALIGN_RIGHT, text);

	// the big numbers, on solid colors
	struct Big { unsigned int color; std::string head; std::string value; std::string foot; };
	const int percent = count > 0 ? played * 100 / count : 0;
	const Big bigs[3] =
	{
		{ 0x0C3C9AFF, _("PLAY TIME"), duration(total), games.empty() ? "" : _("AVERAGE") + " " + duration(total / std::max(1, played)) },
		{ 0x4B36A8FF, _("LAUNCHES"), std::to_string(launches), played > 0 ? _("AVERAGE") + " " + std::to_string(launches * 10 / std::max(1, played) / 10) + "." + std::to_string(launches * 10 / std::max(1, played) % 10) : "" },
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

	// the lists
	const int rows = 5;
	const float headH = rowTwoH * 0.16f;
	const float lineH = (rowTwoH - headH - rowTwoH * 0.06f) / rows;
	const float lineText = std::min(lineH * 0.5f, W * 0.017f);

	auto panel = [&](int i, const std::string& head)
	{
		addBox(col(i), rowTwoY, colW, rowTwoH, (text & 0xFFFFFF00) | (lightScheme() ? 0x1C : 0x14));
		addText(head, col(i) + colW * 0.05f, rowTwoY + rowTwoH * 0.02f, colW * 0.9f, headH, headH * 0.5f, ALIGN_LEFT, text, true);
	};

	auto rowY = [&](int r) { return rowTwoY + headH + rowTwoH * 0.02f + r * lineH; };

	// the most played, by time, with a bar each
	std::vector<GameStat> byTime = games;
	std::stable_sort(byTime.begin(), byTime.end(), [](const GameStat& a, const GameStat& b) { return a.seconds > b.seconds; });
	panel(0, _("MOST PLAYED"));
	for (int r = 0; r < rows && r < (int)byTime.size(); r++)
	{
		if (byTime[r].seconds <= 0)
			break;

		const float x = col(0) + colW * 0.05f, w = colW * 0.9f, y = rowY(r);
		const float fraction = (float)byTime[r].seconds / (float)byTime[0].seconds;
		addBox(x, y + lineH * 0.78f, w, lineH * 0.12f, (text & 0xFFFFFF00) | 0x28);
		addBox(x, y + lineH * 0.78f, w * fraction, lineH * 0.12f, 0x0A8F82FF);
		addText(byTime[r].game->getName(), x, y, w * 0.68f, lineH * 0.7f, lineText, ALIGN_LEFT, text);
		addText(duration(byTime[r].seconds), x + w * 0.68f, y, w * 0.32f, lineH * 0.7f, lineText, ALIGN_RIGHT, soft);
	}

	// the last played
	std::vector<GameStat> byDate = games;
	std::stable_sort(byDate.begin(), byDate.end(), [](const GameStat& a, const GameStat& b) { return a.last > b.last; });
	panel(1, _("RECENTLY PLAYED"));
	for (int r = 0; r < rows && r < (int)byDate.size(); r++)
	{
		if (byDate[r].last.empty())
			break;

		const float x = col(1) + colW * 0.05f, w = colW * 0.9f, y = rowY(r);
		addText(byDate[r].game->getName(), x, y, w * 0.62f, lineH * 0.9f, lineText, ALIGN_LEFT, text);
		addText(dayOf(byDate[r].last), x + w * 0.62f, y, w * 0.38f, lineH * 0.9f, lineText, ALIGN_RIGHT, soft);
	}

	// by system when they are all, the most launched when it is one
	if (mFilter == 0)
	{
		std::vector<SystemStat> bySystem;
		for (auto& entry : perSystem)
			if (entry.second > 0)
				bySystem.push_back({ entry.first, entry.second });

		std::stable_sort(bySystem.begin(), bySystem.end(), [](const SystemStat& a, const SystemStat& b) { return a.seconds > b.seconds; });
		panel(2, _("TIME BY SYSTEM"));
		for (int r = 0; r < rows && r < (int)bySystem.size(); r++)
		{
			const float x = col(2) + colW * 0.05f, w = colW * 0.9f, y = rowY(r);
			const float fraction = (float)bySystem[r].seconds / (float)bySystem[0].seconds;
			addBox(x, y + lineH * 0.78f, w, lineH * 0.12f, (text & 0xFFFFFF00) | 0x28);
			addBox(x, y + lineH * 0.78f, w * fraction, lineH * 0.12f, 0xB0346FFF);
			addText(bySystem[r].system->getFullName(), x, y, w * 0.68f, lineH * 0.7f, lineText, ALIGN_LEFT, text);
			addText(duration(bySystem[r].seconds), x + w * 0.68f, y, w * 0.32f, lineH * 0.7f, lineText, ALIGN_RIGHT, soft);
		}
	}
	else
	{
		std::vector<GameStat> byPlays = games;
		std::stable_sort(byPlays.begin(), byPlays.end(), [](const GameStat& a, const GameStat& b) { return a.plays > b.plays; });
		panel(2, _("MOST LAUNCHED"));
		for (int r = 0; r < rows && r < (int)byPlays.size(); r++)
		{
			if (byPlays[r].plays <= 0)
				break;

			const float x = col(2) + colW * 0.05f, w = colW * 0.9f, y = rowY(r);
			const float fraction = (float)byPlays[r].plays / (float)byPlays[0].plays;
			addBox(x, y + lineH * 0.78f, w, lineH * 0.12f, (text & 0xFFFFFF00) | 0x28);
			addBox(x, y + lineH * 0.78f, w * fraction, lineH * 0.12f, 0xB0346FFF);
			addText(byPlays[r].game->getName(), x, y, w * 0.78f, lineH * 0.7f, lineText, ALIGN_LEFT, text);
			addText(std::to_string(byPlays[r].plays) + "x", x + w * 0.78f, y, w * 0.22f, lineH * 0.7f, lineText, ALIGN_RIGHT, soft);
		}
	}

	if (games.empty())
		addText(_("NOTHING PLAYED YET"), margin, rowTwoY, W - 2 * margin, rowTwoH, rowTwoH * 0.1f, ALIGN_CENTER, soft);
}

bool StatsView::input(InputConfig* config, Input input)
{
	if (input.value != 0)
	{
		if (config->isMappedLike("left", input) || config->isMappedTo("pageup", input)) { choose(-1); return true; }
		if (config->isMappedLike("right", input) || config->isMappedTo("pagedown", input)) { choose(1); return true; }

		if (config->isMappedTo(BUTTON_BACK, input))
		{
			delete this;
			return true;
		}
	}

	return GuiComponent::input(config, input);
}

void StatsView::update(int deltaTime)
{
	GuiComponent::update(deltaTime);
	ViewController::get()->updateStatusBar(deltaTime);
}

void StatsView::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	mWallpaper->render(trans);
	Renderer::setMatrix(trans);
	drawEdgeFades(mSize.x(), mSize.y());

	for (const Box& box : mBoxes)
	{
		Renderer::setMatrix(trans);
		if (box.h > uiLine() * 3 && box.w > uiLine() * 3 && box.radius > 0 && box.h > box.radius * 1.5f)
			drawPanel(box.x, box.y, box.w, box.h, box.color, box.radius);
		else
			Renderer::drawRect(box.x, box.y, box.w, box.h, box.color);
	}

	for (auto& text : mTexts)
		text->render(trans);

	ViewController::get()->renderStatusBar(trans);
}

std::vector<HelpPrompt> StatsView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("left/right", _("SYSTEM")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
