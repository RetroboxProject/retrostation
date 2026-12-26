#include "guis/GuiAchievementsPage.h"

#include "FileData.h"
#include "LocaleES.h"
#include "SystemConf.h"
#include "SystemData.h"
#include "Window.h"
#include "components/AchievementRow.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiRetroAchievements.h"
#include "utils/StringUtil.h"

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

// (in hardcore mode, if it was won in both)
static const std::string& dateEarned(const Achievement& achievement)
{
	return achievement.DateEarnedHardcore.empty() ? achievement.DateEarned : achievement.DateEarnedHardcore;
}

GuiAchievementsPage::GuiAchievementsPage(Window* window, const GameInfoAndUserProgress& info)
	: GuiSettings(window, info.Title, Kind::PAGE), mFile(GuiRetroAchievements::getFileData(std::to_string(info.ID)))
{
	setUpdateType(ComponentListFlags::UPDATE_ALWAYS); // (the badges load meanwhile)

	std::vector<Achievement> won, left;
	int points = 0, total = 0, hardcore = 0;

	for (const Achievement& achievement : info.Achievements)
	{
		const bool earned = !dateEarned(achievement).empty();
		const int value = Utils::String::toInteger(achievement.Points);
		total += value;
		if (earned)
			points += value;
		if (!achievement.DateEarnedHardcore.empty())
			hardcore++;

		(earned ? won : left).push_back(achievement);
	}

	// the last one won first; those that are left in the order of the game
	std::stable_sort(won.begin(), won.end(), [](const Achievement& a, const Achievement& b) { return dateEarned(a) > dateEarned(b); });
	std::stable_sort(left.begin(), left.end(), [](const Achievement& a, const Achievement& b) { return a.DisplayOrder < b.DisplayOrder; });

	const int count = (int)info.Achievements.size();
	if (count == 0)
		setSubTitle(_("THIS GAME HAS NO ACHIEVEMENTS YET"));
	else
		setSubTitle(std::to_string(won.size()) + " / " + std::to_string(count) + "  (" + std::to_string(hardcore) + " " + _("HARDCORE MODE") + ")\r\n" +
			std::to_string(points) + " / " + std::to_string(total) + " " + _("POINTS") + "\r\n" +
			Utils::String::format(_("%d%% complete").c_str(), (int)std::round(won.size() * 100.0f / count)));

	if (!info.getImageUrl().empty())
	{
		auto image = std::make_shared<WebImageComponent>(mWindow);
		image->setImage(info.getImageUrl());
		setTitleImage(image);
	}

	addSection(_("UNLOCKED"), won);
	addSection(_("LOCKED"), left);
	updateSize();
}

void GuiAchievementsPage::addSection(const std::string& name, const std::vector<Achievement>& achievements)
{
	if (achievements.empty())
		return;

	mMenu.addGroup(name + "  (" + std::to_string(achievements.size()) + ")", false, false);

	for (Achievement achievement : achievements)
	{
		const std::string& date = dateEarned(achievement);
		auto entry = std::make_shared<AchievementRow>(mWindow, achievement.getBadgeUrl(), achievement.Title, achievement.Description, "", date.empty());
		entry->setRight(achievement.Points + " " + _("PTS"), date.substr(0, 10), achievement.DateEarnedHardcore.empty() ? RETROACHIEVEMENTS_SOFTCORE_COLOR : RETROACHIEVEMENTS_HARDCORE_COLOR);

		ComponentListRow row;
		row.addElement(entry, true);
		mMenu.addRow(row, false, false);
	}
}

bool GuiAchievementsPage::input(InputConfig* config, Input input)
{
	if (config->isMappedTo("x", input) && input.value != 0 && !isLeaving())
	{
		GuiRetroAchievements::launch(mWindow, mFile);
		return true;
	}

	return GuiSettings::input(config, input);
}

std::vector<HelpPrompt> GuiAchievementsPage::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down", _("SCROLL")));
	if (mFile != nullptr)
		prompts.push_back(HelpPrompt("x", _("LAUNCH")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	return prompts;
}
