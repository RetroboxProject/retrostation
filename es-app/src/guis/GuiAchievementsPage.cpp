#include "RetroAchievements.h"
#include "guis/GuiAchievementsPage.h"

#include "views/MainTabs.h"
#include "views/ViewController.h"
#include "components/ComponentGrid.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "renderers/Renderer.h"
#include "utils/StringUtil.h"
#include "FileData.h"
#include "SystemData.h"
#include "SystemConf.h"
#include "Sound.h"
#include "Window.h"
#include "LocaleES.h"
#include "ThemeData.h"
#include "UiMetrics.h"

#include <algorithm>
#include <cmath>

bool GuiAchievementsPage::isAvailable(FileData* game)
{
	if (game == nullptr || !RetroAchievements::hasWebApi() || !SystemConf::getInstance()->getBool("global.retroachievements") ||
		SystemConf::getInstance()->get("global.retroachievements.username").empty())
		return false;

	FileData* source = game->getSourceFileData();
	SystemData* system = source->getSystem();
	return system != nullptr && system->isGameSystem() && system->isCheevosSupported() && game->hasCheevos();
}

void GuiAchievementsPage::show(Window* window, FileData* game)
{
	show(window, Utils::String::toInteger(game->getMetadata(MetaDataId::CheevosId)));
}

void GuiAchievementsPage::show(Window* window, int gameId)
{
	// the web API asks for the key of the player (retroachievements.org > Settings > Keys)
	if (!RetroAchievements::hasWebApi())
	{
		window->pushGui(new GuiMsgBox(window, _("THE ACHIEVEMENTS NEED YOUR WEB API KEY") + "\r\n" + _("RETROACHIEVEMENTS SETTINGS"), _("OK")));
		return;
	}

	window->pushGui(new GuiLoading<GameInfoAndUserProgress>(window, _("PLEASE WAIT"),
		[gameId](auto)
		{
			return RetroAchievements::getGameInfoAndUserProgress(gameId);
		},
		[window](GameInfoAndUserProgress info)
		{
			if (info.ID == 0)
				window->pushGui(new GuiMsgBox(window, _("AN ERROR OCCURRED") + (info.Title.empty() ? "" : "\r\n" + info.Title), _("OK")));
			else
				window->pushGui(new GuiAchievementsPage(window, info));
		}));
}

GuiAchievementsPage::GuiAchievementsPage(Window* window, const GameInfoAndUserProgress& info)
	: GuiComponent(window)
{
	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());

	mTitle = Utils::String::toUpper(info.Title);
	mCount = (int)info.Achievements.size();

	// the game of the library (to play it from here) and its picture
	mFile = GuiRetroAchievements::getFileData(std::to_string(info.ID));
	if (!info.getImageUrl().empty())
	{
		mCover = std::make_shared<WebImageComponent>(mWindow);
		mCover->setImage(info.getImageUrl());
	}

	std::vector<Item> won, left;
	int points = 0, total = 0;

	for (const Achievement& achievement : info.Achievements)
	{
		Item item;
		item.achievement = achievement;
		item.hardcore = !achievement.DateEarnedHardcore.empty();
		item.earned = item.hardcore || !achievement.DateEarned.empty();

		const int value = Utils::String::toInteger(achievement.Points);
		total += value;

		if (item.earned)
		{
			points += value;
			mWon++;
			if (item.hardcore)
				mWonHardcore++;
			won.push_back(std::move(item));
		}
		else
			left.push_back(std::move(item));
	}

	// the last one won first; those that are left in the order of the game
	std::stable_sort(won.begin(), won.end(), [](const Item& a, const Item& b)
	{
		const std::string& da = a.hardcore ? a.achievement.DateEarnedHardcore : a.achievement.DateEarned;
		const std::string& db = b.hardcore ? b.achievement.DateEarnedHardcore : b.achievement.DateEarned;
		return da > db;
	});
	std::stable_sort(left.begin(), left.end(), [](const Item& a, const Item& b) { return a.achievement.DisplayOrder < b.achievement.DisplayOrder; });

	auto section = [this](const std::string& text, size_t count, std::vector<Item>& items)
	{
		if (items.empty())
			return;

		Item header;
		header.header = true;
		header.text = text + "  (" + std::to_string(count) + ")";
		mItems.push_back(std::move(header));

		for (Item& item : items)
			mItems.push_back(std::move(item));
	};

	section(_("UNLOCKED"), won.size(), won);
	section(_("LOCKED"), left.size(), left);

	for (int i = 0; i < (int)mItems.size(); i++)
		if (!mItems[i].header)
		{
			mCursor = i;
			break;
		}

	mSummary = std::to_string(mWon) + " / " + std::to_string(mCount) + "  (" + std::to_string(mWonHardcore) + " " + _("HARDCORE MODE") + ")   -   " + std::to_string(points) + " / " + std::to_string(total) + " " + _("POINTS");

	if (mCount > 0)
	{
		char label[64];
		snprintf(label, sizeof(label), _("%d%% complete").c_str(), (int)std::round(mWon * 100.0f / mCount));
		mProgress = std::make_shared<RetroAchievementProgress>(mWindow, mWon, mWonHardcore, mCount, label);
	}

	layout();
}

float GuiAchievementsPage::areaTop() const
{
	return mSize.y() * 0.2f;
}

float GuiAchievementsPage::areaHeight() const
{
	return mSize.y() * 0.895f - areaTop();
}

// where each item goes in the list
void GuiAchievementsPage::layout()
{
	const float H = mSize.y();
	mRowH = H * 0.105f;
	const float gap = H * 0.012f;
	const float headerH = H * 0.055f;

	float y = 0;
	for (Item& item : mItems)
	{
		item.y = y;
		item.h = item.header ? headerH : mRowH;
		y += item.h + (item.header ? 0.0f : gap);
	}

	mContentH = y;
	mScroll = mTarget = std::min(mScroll, std::max(0.0f, mContentH - areaHeight()));
}

std::string GuiAchievementsPage::fit(const std::shared_ptr<Font>& font, const std::string& text, float width) const
{
	if (font->sizeText(text).x() <= width)
		return text;

	std::string cut = text;
	while (!cut.empty() && font->sizeText(cut + "...").x() > width)
		cut.erase(Utils::String::prevCursor(cut, cut.size()));

	return Utils::String::trim(cut) + "...";
}

// The texts and the badge of a row, made when it is first seen (a game can have hundreds, and each badge is a download)
void GuiAchievementsPage::build(Item& item, float width)
{
	if (item.title != nullptr || item.header)
		return;

	auto theme = ThemeData::getMenuTheme();
	const float pad = mSize.x() * 0.012f;
	const float side = mRowH * 0.76f;
	const float left = pad + side + pad;
	const float right = width * 0.2f;
	const float textW = width - left - right - pad;

	const std::string fontPath = theme->Text.font->getPath();
	// (no smaller than the texts of the overlay's menu, whatever the screen)
	auto big = Font::get((int)std::max(mRowH * 0.27f, UiMetrics::medium()), fontPath);
	auto small = Font::get((int)std::max(mRowH * 0.2f, UiMetrics::small()), fontPath);
	const unsigned int color = theme->Text.color;
	const unsigned int soft = (color & 0xFFFFFF00) | (item.earned ? 0xB0 : 0x80);

	item.title.reset(new TextComponent(mWindow, fit(big, item.achievement.Title, textW), big, (color & 0xFFFFFF00) | (item.earned ? 0xFF : 0xB8)));
	item.title->setPosition(left, mRowH * 0.12f);
	item.title->setSize(textW, mRowH * 0.38f);
	item.title->setVerticalAlignment(ALIGN_CENTER);

	item.description.reset(new TextComponent(mWindow, fit(small, item.achievement.Description, textW), small, soft));
	item.description->setPosition(left, mRowH * 0.5f);
	item.description->setSize(textW, mRowH * 0.36f);
	item.description->setVerticalAlignment(ALIGN_CENTER);

	item.points.reset(new TextComponent(mWindow, item.achievement.Points + " " + _("PTS"), big, (color & 0xFFFFFF00) | (item.earned ? 0xFF : 0x90), ALIGN_RIGHT));
	item.points->setPosition(width - right - pad, mRowH * 0.12f);
	item.points->setSize(right, mRowH * 0.38f);
	item.points->setVerticalAlignment(ALIGN_CENTER);

	if (item.earned)
	{
		std::string date = item.hardcore ? item.achievement.DateEarnedHardcore : item.achievement.DateEarned;
		item.date.reset(new TextComponent(mWindow, date.substr(0, 10), small, item.hardcore ? RETROACHIEVEMENTS_HARDCORE_COLOR : RETROACHIEVEMENTS_SOFTCORE_COLOR, ALIGN_RIGHT));
		item.date->setPosition(width - right - pad, mRowH * 0.5f);
		item.date->setSize(right, mRowH * 0.36f);
		item.date->setVerticalAlignment(ALIGN_CENTER);
	}

	item.badge = std::make_shared<WebImageComponent>(mWindow);
	item.badge->setOrigin(0.5f, 0.5f);
	item.badge->setPosition(pad + side / 2, mRowH / 2);
	item.badge->setMaxSize(side, side);
	item.badge->setImage(item.achievement.getBadgeUrl());
	if (!item.earned)
		item.badge->setOpacity(110);
}

void GuiAchievementsPage::select(int delta)
{
	int next = mCursor;
	for (int i = mCursor + delta; i >= 0 && i < (int)mItems.size(); i += delta)
		if (!mItems[i].header)
		{
			next = i;
			break;
		}

	if (next == mCursor)
		return;

	mCursor = next;
	ensureVisible();
	Sound::navigation(Sound::Nav::Scroll);
}

// the first of the next section (or of the one before)
void GuiAchievementsPage::jumpSection(int direction)
{
	int next = mCursor;
	if (direction > 0)
	{
		for (int i = mCursor + 1; i < (int)mItems.size(); i++)
			if (mItems[i].header && i + 1 < (int)mItems.size())
			{
				next = i + 1;
				break;
			}
	}
	else
	{
		int start = mCursor;
		while (start > 0 && !mItems[start - 1].header)
			start--;

		next = start > 1 ? start - 2 : mCursor;
		while (next > 0 && !(mItems[next - 1].header))
			next--;
	}

	if (next != mCursor && next >= 0 && next < (int)mItems.size() && !mItems[next].header)
	{
		mCursor = next;
		ensureVisible();
		Sound::navigation(Sound::Nav::Scroll);
	}
}

void GuiAchievementsPage::ensureVisible()
{
	if (mCursor < 0)
		return;

	const Item& item = mItems[mCursor];
	const float room = areaHeight();

	// a header above the first row of a section is shown with it
	float top = item.y;
	if (mCursor > 0 && mItems[mCursor - 1].header)
		top = mItems[mCursor - 1].y;

	if (top < mTarget)
		mTarget = top;
	else if (item.y + item.h > mTarget + room)
		mTarget = item.y + item.h - room;

	mTarget = std::min(std::max(mTarget, 0.0f), std::max(0.0f, mContentH - room));
}

void GuiAchievementsPage::scrollBy(int rows)
{
	select(rows);
}

bool GuiAchievementsPage::onMouseWheel(int delta)
{
	scrollBy(-delta);
	return true;
}

bool GuiAchievementsPage::input(InputConfig* config, Input input)
{
	const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;
	if (dy != 0)
	{
		if (input.value != 0)
		{
			scrollBy(dy);
			mHeld.press(0, dy);
		}
		else
			mHeld.release();

		return true;
	}

	if (input.value == 0)
		return GuiComponent::input(config, input);

	if (config->isMappedLike("pagedown", input) || config->isMappedLike("right", input))
	{
		jumpSection(1);
		return true;
	}

	if (config->isMappedLike("pageup", input) || config->isMappedLike("left", input))
	{
		jumpSection(-1);
		return true;
	}

	if (config->isMappedTo("x", input) && mFile != nullptr)
	{
		launchGame();
		return true;
	}

	if (config->isMappedTo(BUTTON_BACK, input))
	{
		Sound::navigation(Sound::Nav::Back);
		delete this;
		return true;
	}

	return GuiComponent::input(config, input);
}

void GuiAchievementsPage::update(int deltaTime)
{
	GuiComponent::update(deltaTime);

	mHeld.update(deltaTime, mWindow->peekGui() == this, [this](int, int dy) { scrollBy(dy); });

	const float step = std::min(1.0f, deltaTime / 90.0f);
	mScroll += (mTarget - mScroll) * step;
	if (std::fabs(mTarget - mScroll) < 0.5f)
		mScroll = mTarget;

	if (mCover != nullptr)
		mCover->update(deltaTime);

	// the badges that are shown are the ones that load
	for (Item& item : mItems)
		if (item.badge != nullptr && item.y + item.h > mScroll - mRowH && item.y < mScroll + areaHeight() + mRowH)
			item.badge->update(deltaTime);
}

void GuiAchievementsPage::render(const Transform4x4f& parentTrans)
{
	const Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	drawViewBackground(trans, mSize.x(), mSize.y(), areaTop());
	if (mWindow->peekGui() == this)
		mWindow->renderHelpPromptsEarly(parentTrans);
	Renderer::setMatrix(trans);

	auto theme = ThemeData::getMenuTheme();
	const float W = mSize.x(), H = mSize.y();
	const float margin = W * 0.03f;
	const unsigned int color = theme->Text.color;

	// the title and what is won
	const std::string fontPath = theme->Text.font->getPath();
	auto titleFont = UiMetrics::titleFont();
	auto summaryFont = Font::get((int)std::max(H * 0.03f, UiMetrics::medium()), fontPath);
	// the picture of the game, at the left of its name
	const float coverSide = H * 0.115f;
	float textX = margin;
	if (mCover != nullptr)
	{
		mCover->setOrigin(0, 0);
		mCover->setPosition(margin, H * 0.078f);
		mCover->setMaxSize(coverSide, coverSide);
		mCover->render(trans);
		textX = margin + coverSide + W * 0.012f;
		Renderer::setMatrix(trans);
	}

	TextComponent title(mWindow, fit(titleFont, mTitle, W - margin - textX), titleFont, theme->Title.color);
	title.setPosition(textX, H * 0.085f);
	title.setSize(W - margin - textX, H * 0.06f);
	title.setVerticalAlignment(ALIGN_CENTER);
	title.render(trans);

	const float panelY = H * 0.15f, panelH = H * 0.0425f;
	Renderer::setMatrix(trans);
	if (mCount == 0)
	{
		TextComponent none(mWindow, _("THIS GAME HAS NO ACHIEVEMENTS YET"), summaryFont, (color & 0xFFFFFF00) | 0xB0, ALIGN_CENTER);
		none.setPosition(margin, H * 0.4f);
		none.setSize(W - 2 * margin, H * 0.06f);
		none.render(trans);
		return;
	}

	TextComponent summary(mWindow, mSummary, summaryFont, (color & 0xFFFFFF00) | 0xC8);
	summary.setPosition(textX, panelY);
	summary.setSize(W * 0.6f - textX, panelH);
	summary.setVerticalAlignment(ALIGN_CENTER);
	summary.render(trans);

	if (mProgress != nullptr)
	{
		mProgress->setPosition(W * 0.62f, panelY + panelH * 0.1f);
		mProgress->setSize(W - margin - W * 0.62f, panelH * 0.8f);
		mProgress->render(trans);
	}

	// the list, as the panels of the other views, cut at the top and the bottom
	const float rowW = W - 2 * margin - W * 0.012f;
	const float top = areaTop(), room = areaHeight();
	const Vector3f move = trans.translation();
	Renderer::pushClipRect(Renderer::Rect((int)move.x(), (int)(move.y() + top), (int)W, (int)room));

	for (int i = 0; i < (int)mItems.size(); i++)
	{
		Item& item = mItems[i];
		const float y = top + item.y - mScroll;
		if (y + item.h < top || y > top + room)
			continue;

		Transform4x4f rowTrans = trans;
		rowTrans.translate(Vector3f(margin, y, 0));
		Renderer::setMatrix(rowTrans);

		if (item.header)
		{
			TextComponent head(mWindow, item.text, summaryFont, (color & 0xFFFFFF00) | 0xB0);
			head.setPosition(W * 0.004f, 0);
			head.setSize(rowW, item.h);
			head.setVerticalAlignment(ALIGN_CENTER);
			head.render(rowTrans);
			continue;
		}

		build(item, rowW);

		drawRaised(mWindow, rowTrans, 0, 0, rowW, item.h, item.earned ? faintText(0x38) : faintPanel(), uiRadius());

		item.badge->render(rowTrans);
		item.title->render(rowTrans);
		item.description->render(rowTrans);
		item.points->render(rowTrans);
		if (item.date != nullptr)
			item.date->render(rowTrans);

		if (i == mCursor)
		{
			Renderer::setMatrix(rowTrans);
			drawOutline(0, 0, rowW, item.h, color, uiLine(), uiRadius());
		}
	}

	Renderer::popClipRect();
	Renderer::setMatrix(trans);

	// the bar of what is not shown
	if (mContentH > room)
	{
		const float barH = room * room / mContentH;
		const float barY = top + (room - barH) * (mScroll / (mContentH - room));
		drawPanel(W - margin * 0.7f, barY, W * 0.005f, barH, ((color & 0xFFFFFF00) | 0xA0), W * 0.0025f);
	}
}

// Back to the views and play the game that is open here
void GuiAchievementsPage::launchGame()
{
	FileData* file = mFile;
	Window* window = mWindow;

	while (window->peekGui() != nullptr && window->peekGui() != ViewController::get())
		delete window->peekGui();

	ViewController::get()->launch(file);
}

std::vector<HelpPrompt> GuiAchievementsPage::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down", _("SCROLL")));
	prompts.push_back(HelpPrompt("left/right", _("SECTION")));
	if (mFile != nullptr)
		prompts.push_back(HelpPrompt("x", _("LAUNCH")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
