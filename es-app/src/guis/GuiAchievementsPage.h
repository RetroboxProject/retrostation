#pragma once
#ifndef ES_APP_GUIS_GUI_ACHIEVEMENTS_PAGE_H
#define ES_APP_GUIS_GUI_ACHIEVEMENTS_PAGE_H

#include "views/HeldDirection.h"
#include "GuiComponent.h"
#include "RetroAchievements.h"
#include "components/TextComponent.h"
#include "components/WebImageComponent.h"
#include "GuiRetroAchievements.h"

#include <memory>
#include <string>
#include <vector>

// The achievements of a game, those that are won and those that are left: a page of its own that opens from the
// game. It is asked for once, when it opens (while it is open the game is not being played, so nothing can change).
class GuiAchievementsPage : public GuiComponent
{
public:
	// Whether RetroAchievements is on and signed in (with the settings of the menus), and the game can have achievements
	static bool isAvailable(FileData* game);

	// Asks for the achievements of the game and opens the page with them
	static void show(Window* window, FileData* game);

	// The same, for a game of RetroAchievements that may not be in the library (the list of the games of the account)
	static void show(Window* window, int gameId);

	bool input(InputConfig* config, Input input) override;
	bool onMouseWheel(int delta) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	struct Item
	{
		bool header = false;
		std::string text;       // the title of a section
		Achievement achievement;
		bool earned = false;
		bool hardcore = false;
		float y = 0;            // where it is in the list
		float h = 0;
		std::unique_ptr<TextComponent> title, description, points, date;
		std::shared_ptr<WebImageComponent> badge;
	};

	GuiAchievementsPage(Window* window, const GameInfoAndUserProgress& info);

	void layout();
	void build(Item& item, float width);
	void select(int delta);
	void jumpSection(int direction);
	void ensureVisible();
	void scrollBy(int rows);
	void launchGame();
	float areaTop() const;
	float areaHeight() const;
	std::string fit(const std::shared_ptr<Font>& font, const std::string& text, float width) const;

	std::string mTitle;
	std::string mSummary;
	int mWon = 0, mWonHardcore = 0, mCount = 0;
	std::shared_ptr<RetroAchievementProgress> mProgress;
	std::shared_ptr<WebImageComponent> mCover;
	FileData* mFile = nullptr; // the game of the library, to play it from here
	std::vector<Item> mItems;
	int mCursor = -1;
	float mContentH = 0;
	float mScroll = 0, mTarget = 0;
	float mRowH = 0;
	HeldDirection mHeld;
};

#endif // ES_APP_GUIS_GUI_ACHIEVEMENTS_PAGE_H
