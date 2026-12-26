#include "UiMetrics.h"
#include "guis/GuiInstall.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiRetroAchievements.h"
#include "guis/GuiSettings.h"
#include "components/AchievementRow.h"
#include "components/WebImageComponent.h"
#include "Window.h"
#include "Log.h"
#include "Settings.h"
#include "GuiLoading.h"
#include "GuiAchievementsPage.h"
#include "SystemData.h"
#include "FileData.h"
#include "views/ViewController.h"

#include <cmath>
#include <string>
#include "LocaleES.h"

#define PROGRESSHEIGHT (Renderer::getScreenHeight() * 0.008f)

void GuiRetroAchievements::show(Window* window)
{
	window->pushGui(new GuiLoading<RetroAchievementInfo>(window, _("PLEASE WAIT"), 
		[window](auto gui)
		{
			auto summary = RetroAchievements::getUserSummary();
			return RetroAchievements::toRetroAchivementInfo(summary);
		}, 
		[window](RetroAchievementInfo ra)
		{
			if (ra.username.empty() && !ra.error.empty())
				window->pushGui(new GuiMsgBox(window, _("AN ERROR OCCURRED") + "\r\n" + ra.error, _("OK")));
			else if (ra.username.empty())
				window->pushGui(new GuiMsgBox(window, _("AN ERROR OCCURRED"), _("OK")));
			else
				window->pushGui(new GuiRetroAchievements(window, ra));
		}));
}

RetroAchievementProgress::RetroAchievementProgress(Window* window, int valueSoftcore, int valueHardcore, int max, const std::string& label) : GuiComponent(window), 
	mValueSoftCore(valueSoftcore), mValueHardCore(valueHardcore), mMax(max)
{ 
	auto theme = ThemeData::getMenuTheme();

	mText = std::make_shared<TextComponent>(mWindow, label, UiMetrics::atLeast(theme->TextSmall.font, UiMetrics::small()), theme->Text.color);		
	mText->setVerticalAlignment(Alignment::ALIGN_CENTER);
	mText->setHorizontalAlignment(Alignment::ALIGN_CENTER);
}

void RetroAchievementProgress::onSizeChanged()
{
	GuiComponent::onSizeChanged();

	float padding = mSize.x() * 0.1f;
		
	float y = (mSize.y() + PROGRESSHEIGHT) / 2.0f;
		
	mText->setPosition(padding, y);
	mText->setSize(mSize.x() - 2.0f * padding, mText->getFont()->getLetterHeight());
}

void RetroAchievementProgress::setColor(unsigned int color)
{
	mText->setColor(color);
}

void RetroAchievementProgress::render(const Transform4x4f& parentTrans)
{
	if (!isVisible())
		return;

	Transform4x4f trans = parentTrans * getTransform();

	auto rect = Renderer::getScreenRect(trans, mSize);
	if (!Renderer::isVisibleOnScreen(rect))
		return;
		
	int padding = mSize.x() * 0.1f;
	int w = mSize.x() - 2.0 * padding;

	float height = PROGRESSHEIGHT;
	float y = mSize.y() / 2.0f - 1.5f * height;

	Renderer::setMatrix(trans);

	Renderer::drawRect(padding, y, w, height, 0xFFFFFF28, 0xFFFFFF28);

	if (mMax > 0)
	{
		if (mValueSoftCore > 0 && mValueSoftCore > mValueHardCore)
		{
			int cur = (w * mValueSoftCore) / mMax;
			Renderer::drawRect(padding, y, cur, height, RETROACHIEVEMENTS_SOFTCORE_COLOR);
		}

		if (mValueHardCore > 0)
		{
			int cur = (w * mValueHardCore) / mMax;
			Renderer::drawRect(padding, y, cur, height, RETROACHIEVEMENTS_HARDCORE_COLOR);
		}
	}

	mText->render(trans);
}	

GuiRetroAchievements::GuiRetroAchievements(Window* window, RetroAchievementInfo ra) : 
	GuiSettings(window, _("RETROACHIEVEMENTS") + " - " + ra.username, Kind::PAGE)
{
	// Required for WebImageComponent
	setUpdateType(ComponentListFlags::UPDATE_ALWAYS);

	if (!ra.error.empty())
	{
		setSubTitle(ra.error);
		return;
	}

	auto txt = _("Softcore points") + ":\t" + ra.softpoints; 
	txt += "\r\n" + _("Points (hardcore)") + ":\t" + ra.points;
	if (!ra.rank.empty())
		txt += "\r\n" + _("Rank") + ":\t" + ra.rank;

	setSubTitle(txt);

	if (!ra.userpic.empty())
	{
		auto image = std::make_shared<WebImageComponent>(mWindow, 0);  // image expire immediately
		image->setImage(ra.userpic);
		setTitleImage(image);
	}

	for (const RetroAchievementGame& game : ra.games)
	{
		FileData* file = getFileData(game.id);
		const std::string console = file != nullptr ? file->getSourceFileData()->getSystem()->getFullName() : game.consoleName;

		std::string points;
		if (game.scoreHardcore != game.scoreSoftcore || game.scoreHardcore == 0)
			points = Utils::String::format(_("%d of %d softcore points").c_str(), game.scoreSoftcore, game.possibleScore);
		if (game.scoreHardcore != 0)
			points += (points.empty() ? "" : " - ") + Utils::String::format(_("%d of %d hardcore points").c_str(), game.scoreHardcore, game.possibleScore);

		// (the ones that are not in the library are dimmed)
		auto entry = std::make_shared<AchievementRow>(mWindow, game.badge, file != nullptr ? file->getName() : game.name, points, "[" + console + "]", file == nullptr);

		const int percent = game.totalAchievements == 0 ? 0 : (int)std::round(game.wonAchievementsSoftcore * 100.0f / game.totalAchievements);
		entry->setRight(std::make_shared<RetroAchievementProgress>(mWindow, game.wonAchievementsSoftcore, game.wonAchievementsHardcore, game.totalAchievements,
			Utils::String::trim(Utils::String::format(_("%d%% (%d of %d)").c_str(), percent, game.wonAchievementsSoftcore, game.totalAchievements))));

		ComponentListRow row;
		if (!game.id.empty())
		{
			const int gameId = Utils::String::toInteger(game.id);
			row.makeAcceptInputHandler([this, gameId] { GuiAchievementsPage::show(mWindow, gameId); });
		}
		row.addElement(entry, true);

		mMenu.getList()->addRow(row, false, false, file != nullptr ? file->getMetadata(MetaDataId::CheevosId) : "");
	}
	updateSize();

	mMenu.getList()->setCursorChangedCallback([&](const CursorState& state) { updateHelpPrompts(); });

}

bool GuiRetroAchievements::input(InputConfig* config, Input input)
{
	if (config->isMappedTo("x", input) && input.value != 0)
	{
		if (mMenu.size() > 0 && !mMenu.getSelected().empty())
			launch(mWindow, getFileData(mMenu.getSelected()));

		return true;
	}

	return GuiSettings::input(config, input);
}

std::vector<HelpPrompt> GuiRetroAchievements::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("VIEW DETAILS")));

	if (mMenu.getList()->size() > 0 && !mMenu.getList()->getSelected().empty())
		prompts.push_back(HelpPrompt("x", _("LAUNCH")));

	return prompts;
}

// Back to the views, and the game starts
void GuiRetroAchievements::launch(Window* window, FileData* game)
{
	if (game == nullptr)
		return;

	while (window->peekGui() != nullptr && window->peekGui() != ViewController::get())
		delete window->peekGui();

	ViewController::get()->launch(game);
}

FileData* GuiRetroAchievements::getFileData(const std::string& cheevosGameId)
{
	for (auto sys : SystemData::sSystemVector)
	{
		if (!sys->isCheevosSupported())
			continue;

		for (auto file : sys->getRootFolder()->getFilesRecursive(GAME))
			if (file->getMetadata(MetaDataId::CheevosId) == cheevosGameId)
				return file;
	}

	return nullptr;
}
