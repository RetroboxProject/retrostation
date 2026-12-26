#pragma once
#ifndef ES_APP_GUIS_GUI_ACHIEVEMENTS_PAGE_H
#define ES_APP_GUIS_GUI_ACHIEVEMENTS_PAGE_H

#include "RetroAchievements.h"
#include "guis/GuiSettings.h"

#include <string>
#include <vector>

class FileData;

// The achievements of a game, those that are won and those that are left: a page of its own that opens from the
// game. It is asked for once, when it opens (while it is open the game is not being played, so nothing can change).
class GuiAchievementsPage : public GuiSettings
{
public:
	// Whether RetroAchievements is on and signed in (with the settings of the menus), and the game can have achievements
	static bool isAvailable(FileData* game);

	// Asks for the achievements of the game and opens the page with them
	static void show(Window* window, FileData* game);

	// The same, for a game of RetroAchievements that may not be in the library (the list of the games of the account)
	static void show(Window* window, int gameId);

	bool input(InputConfig* config, Input input) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	GuiAchievementsPage(Window* window, const GameInfoAndUserProgress& info);

	void addSection(const std::string& name, const std::vector<Achievement>& achievements);

	FileData* mFile; // the game of the library, to play it from here
};

#endif // ES_APP_GUIS_GUI_ACHIEVEMENTS_PAGE_H
