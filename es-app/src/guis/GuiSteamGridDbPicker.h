#pragma once
#ifndef ES_APP_GUIS_GUI_STEAMGRIDDB_PICKER_H
#define ES_APP_GUIS_GUI_STEAMGRIDDB_PICKER_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "GuiComponent.h"
#include "components/NinePatchComponent.h"
#include "components/TextComponent.h"
#include "components/WebImageComponent.h"
#include "scrapers/SteamGridDBApi.h"

// Popup with a grid of SteamGridDB images: the user moves over the previews and picks one.
//
//   A         pick the image under the cursor
//   X         skip this kind of image (the flow goes on with the next one)
//   B         cancel the whole scrape
//   L / R     previous / next page
class GuiSteamGridDbPicker : public GuiComponent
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
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool onMouseWheel(int delta) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	// Tiles of the grid per page and their shape depend on the kind of image
	void computeLayout();
	void loadPage();
	void updateDetails();
	void finish(Result result);

	void moveCursor(int dx, int dy);
	void changePage(int delta);
	int tileAt(int x, int y) const;

	int pageCount() const;
	int selectedAssetIndex() const { return mPage * mColumns * mRows + mCursor; }
	int tilesInPage() const;

	SteamGridDB::AssetKind mKind;
	std::vector<SteamGridDB::Asset> mAssets;
	DoneFunc mOnDone;

	int mColumns;
	int mRows;
	float mTileAspect; // width / height
	int mPage;
	int mCursor; // tile inside the page

	NinePatchComponent mBox;
	TextComponent mTitle;
	TextComponent mSubtitle;
	TextComponent mDetails;

	std::vector<std::shared_ptr<WebImageComponent>> mTiles;
	std::vector<Vector4f> mTileRects; // x, y, w, h of each tile, relative to the popup

	Result mResult;
	bool mFinished;
};

#endif // ES_APP_GUIS_GUI_STEAMGRIDDB_PICKER_H
