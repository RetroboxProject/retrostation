#include "guis/GuiSteamGridDbPicker.h"

#include "LocaleES.h"
#include "utils/StringUtil.h"
#include "views/MainTabs.h"

namespace
{
	const float TILE_GAP = 10.0f;
	const double IMAGE_CACHE_SECONDS = 120.0;
}

GuiSteamGridDbPicker::GuiSteamGridDbPicker(Window* window, const std::string& title, const std::string& subtitle,
	SteamGridDB::AssetKind kind, const std::vector<SteamGridDB::Asset>& assets, const DoneFunc& onDone)
	: GuiGridPicker(window, title, subtitle), mAssets(assets), mOnDone(onDone)
{
	// Shape of the previews: covers are portrait, icons square and logos wide
	float aspect = 2.0f / 3.0f;
	switch (kind)
	{
	case SteamGridDB::AssetKind::Grid:
		mColumns = 4; mRows = 2; aspect = 2.0f / 3.0f;
		break;
	case SteamGridDB::AssetKind::Hero:
	case SteamGridDB::AssetKind::FrontHero:
		mColumns = 2; mRows = 4; aspect = 3.1f;
		break;
	case SteamGridDB::AssetKind::Icon:
		mColumns = 6; mRows = 3; aspect = 1.0f;
		break;
	case SteamGridDB::AssetKind::Logo:
		mColumns = 3; mRows = 4; aspect = 2.0f;
		break;
	}

	layoutGrid(TILE_GAP, aspect);
	showPage();
}

void GuiSteamGridDbPicker::buildCells(int count)
{
	mTiles.clear();

	for (int i = 0; i < count; i++)
	{
		const auto& asset = mAssets[mPage * perPage() + i];
		const Vector4f& rect = cellRect(i);

		auto image = std::make_shared<WebImageComponent>(mWindow, IMAGE_CACHE_SECONDS);
		image->setIsLinear(true);
		image->setAllowFading(false);
		image->setOrigin(0.5f, 0.5f);
		image->setPosition(rect.x() + rect.z() / 2, rect.y() + rect.w() / 2);
		image->setMaxSize(rect.z() - 2 * uiLine() - 6, rect.w() - 2 * uiLine() - 6);
		image->setImage(asset.thumbUrl.empty() ? asset.url : asset.thumbUrl);

		mTiles.push_back(image);
	}
}

void GuiSteamGridDbPicker::renderCell(const Transform4x4f& trans, int cell, const Vector4f&)
{
	mTiles[cell]->render(trans);
}

void GuiSteamGridDbPicker::cursorChanged()
{
	if (mAssets.empty())
	{
		mDetails.setText("");
		return;
	}

	const auto& asset = mAssets[selectedItem()];

	std::string text = std::to_string(asset.width) + "x" + std::to_string(asset.height);

	if (!asset.author.empty())
		text += "   -   " + Utils::String::toUpper(asset.author);

	text += "   -   " + std::string(asset.score >= 0 ? "+" : "") + std::to_string(asset.score);
	text += "   -   " + _("PAGE") + " " + std::to_string(mPage + 1) + "/" + std::to_string(pageCount());

	mDetails.setText(text);
}

void GuiSteamGridDbPicker::finish(Result result)
{
	if (finished())
		return;

	markFinished();
	mResult = result;
}

bool GuiSteamGridDbPicker::input(InputConfig* config, Input input)
{
	if (!finished() && input.value != 0 && config->isMappedTo("x", input))
	{
		finish(Result::Skipped);
		return true;
	}

	return GuiGridPicker::input(config, input);
}

void GuiSteamGridDbPicker::update(int deltaTime)
{
	for (auto& tile : mTiles)
		tile->update(deltaTime);

	GuiGridPicker::update(deltaTime);
}

void GuiSteamGridDbPicker::report()
{
	auto onDone = mOnDone;
	const Result result = mResult;

	SteamGridDB::Asset picked;
	if (result == Result::Picked)
		picked = mAssets[selectedItem()];

	delete this;

	if (onDone != nullptr)
		onDone(result, picked);
}

std::vector<HelpPrompt> GuiSteamGridDbPicker::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
	prompts.push_back(HelpPrompt("l", _("PREVIOUS PAGE")));
	prompts.push_back(HelpPrompt("r", _("NEXT PAGE")));
	prompts.push_back(HelpPrompt(BUTTON_OK, _("SELECT")));
	prompts.push_back(HelpPrompt("x", _("SKIP")));
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
	return prompts;
}
