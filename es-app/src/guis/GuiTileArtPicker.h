#pragma once
#ifndef ES_APP_GUIS_GUI_TILE_ART_PICKER_H
#define ES_APP_GUIS_GUI_TILE_ART_PICKER_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "guis/GuiGridPicker.h"
#include "components/ImageComponent.h"

// Popup to choose the picture of a tile of Home: a preview of each picture the game has (the usual one first),
// and a last option to scrape another one from SteamGridDB.
//
//   A         the picture under the cursor (or, on the last option, go and scrape one)
//   B         cancel
//   L / R     previous / next page
class GuiTileArtPicker : public GuiGridPicker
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

	std::vector<HelpPrompt> getHelpPrompts() override;

protected:
	int itemCount() const override { return (int)mEntries.size(); }
	void buildCells(int count) override;
	void renderCell(const Transform4x4f& trans, int cell, const Vector4f& rect) override;
	void activate() override { finish(mEntries[selectedItem()].scrape ? Result::Scrape : Result::Picked); }
	void cancel() override { finish(Result::Cancelled); }
	void report() override;
	void cursorChanged() override;

private:
	void finish(Result result);

	std::vector<Entry> mEntries;
	DoneFunc mOnDone;
	Result mResult = Result::Cancelled;

	std::vector<std::shared_ptr<ImageComponent>> mImages;
	std::vector<std::shared_ptr<TextComponent>> mLabels;
};

#endif // ES_APP_GUIS_GUI_TILE_ART_PICKER_H
