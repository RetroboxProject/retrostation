#pragma once
#ifndef ES_APP_GUIS_GUI_STEAMGRIDDB_PICKER_H
#define ES_APP_GUIS_GUI_STEAMGRIDDB_PICKER_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "guis/GuiGridPicker.h"
#include "components/WebImageComponent.h"
#include "scrapers/SteamGridDBApi.h"

// Popup with a grid of SteamGridDB images: the user moves over the previews and picks one.
//
//   A         pick the image under the cursor
//   X         skip this kind of image (the flow goes on with the next one)
//   B         cancel the whole scrape
//   L / R     previous / next page
class GuiSteamGridDbPicker : public GuiGridPicker
{
public:
	enum class Result
	{
		Picked,
		Skipped,
		Cancelled
	};

	// "onDone" is called once the popup is gone; "picked" is only valid for Result::Picked
	typedef std::function<void(Result result, const SteamGridDB::Asset& picked)> DoneFunc;

	GuiSteamGridDbPicker(Window* window, const std::string& title, const std::string& subtitle,
		SteamGridDB::AssetKind kind, const std::vector<SteamGridDB::Asset>& assets, const DoneFunc& onDone);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

protected:
	int itemCount() const override { return (int)mAssets.size(); }
	void buildCells(int count) override;
	void renderCell(const Transform4x4f& trans, int cell, const Vector4f& rect) override;
	void activate() override { finish(Result::Picked); }
	void cancel() override { finish(Result::Cancelled); }
	void report() override;
	void cursorChanged() override;

private:
	void finish(Result result);

	std::vector<SteamGridDB::Asset> mAssets;
	DoneFunc mOnDone;
	Result mResult = Result::Cancelled;

	std::vector<std::shared_ptr<WebImageComponent>> mTiles;
};

#endif // ES_APP_GUIS_GUI_STEAMGRIDDB_PICKER_H
