#pragma once
#ifndef ES_APP_GUIS_GUI_TILE_ART_PICKER_H
#define ES_APP_GUIS_GUI_TILE_ART_PICKER_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "GuiComponent.h"
#include "components/ImageComponent.h"
#include "components/NinePatchComponent.h"
#include "components/TextComponent.h"

// Popup to choose the picture of a tile of Home: a preview of each picture the game has (the usual one first),
// and a last option to scrape another one from SteamGridDB.
//
//   A         the picture under the cursor (or, on the last option, go and scrape one)
//   B         cancel
//   L / R     previous / next page
class GuiTileArtPicker : public GuiComponent
{
public:
	struct Entry
	{
		std::string label;   // what it is
		std::string preview; // the file shown ("" on the option that scrapes)
		std::string value;   // what the tile keeps ("" for the usual picture)
		bool scrape = false; // the option that goes to scrape a picture (it has no preview)
	};

	enum class Result { Picked, Scrape, Cancelled };

	// "onDone" is called once the popup is gone; "index" is the entry picked (Result::Picked)
	typedef std::function<void(Result result, int index)> DoneFunc;

	// "current": the entry that is the picture now, where the cursor starts
	GuiTileArtPicker(Window* window, const std::string& title, const std::string& subtitle, const std::vector<Entry>& entries, int current, const DoneFunc& onDone);

	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool onMouseWheel(int delta) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

private:
	void layout();
	void loadPage();
	void moveCursor(int dx, int dy);
	void changePage(int delta);
	int perPage() const { return mColumns * mRows; }
	int pageCount() const;
	int entryIndex() const { return mPage * perPage() + mCursor; }
	int tilesInPage() const;
	void finish(Result result);

	std::vector<Entry> mEntries;
	DoneFunc mOnDone;

	int mColumns = 4;
	int mRows = 3;
	int mPage = 0;
	int mCursor = 0;

	NinePatchComponent mBox;
	TextComponent mTitle;
	TextComponent mSubtitle;
	TextComponent mDetails;

	std::vector<std::shared_ptr<ImageComponent>> mImages;
	std::vector<std::shared_ptr<TextComponent>> mLabels;
	std::vector<Vector4f> mRects; // x, y, w, h of each cell of a page, relative to the popup

	Result mResult = Result::Cancelled;
	bool mFinished = false;
};

#endif // ES_APP_GUIS_GUI_TILE_ART_PICKER_H
