#pragma once
#ifndef ES_APP_GUIS_GUI_GRID_PICKER_H
#define ES_APP_GUIS_GUI_GRID_PICKER_H

#include <string>
#include <vector>

#include "GuiComponent.h"
#include "components/NinePatchComponent.h"
#include "components/TextComponent.h"

// Base of the popups with a paged grid of previews where the user moves a cursor and picks one: the frame, the
// title, the page navigation (pad, wheel and taps) and the drawing of the cells live here; what is in each cell
// and what happens when one is chosen is up to the subclass.
//
//   A         choose the cell under the cursor
//   B         cancel
//   L / R     previous / next page
class GuiGridPicker : public GuiComponent
{
public:
	bool input(InputConfig* config, Input input) override;
	bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool onMouseWheel(int delta) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

protected:
	GuiGridPicker(Window* window, const std::string& title, const std::string& subtitle);

	// What the subclass provides
	virtual int itemCount() const = 0;
	virtual void buildCells(int count) = 0;                     // the cells of the page that is shown
	virtual void renderCell(const Transform4x4f& trans, int cell, const Vector4f& rect) = 0;
	virtual void activate() = 0;                                // A on a cell
	virtual void cancel() = 0;                                  // B
	virtual void report() = 0;                                  // the popup is done: delete it and tell who opened it
	virtual void cursorChanged() {}                             // the cursor or the page changed

	// Places the grid of "mColumns" x "mRows" cells in the popup. With an "aspect" (width / height) the cells have
	// that shape and the grid is centred; without it they fill the space.
	void layoutGrid(float gap, float aspect = 0.0f);

	// Shows the page that has the item (and the cursor on it), or the page "mPage"
	void showPage();
	void goTo(int item);

	void markFinished() { mFinished = true; }
	bool finished() const { return mFinished; }

	int perPage() const { return mColumns * mRows; }
	int pageCount() const;
	int cellsInPage() const;
	int selectedItem() const { return mPage * perPage() + mCursor; }
	const Vector4f& cellRect(int cell) const { return mRects[cell]; }

	int mColumns = 4;
	int mRows = 3;
	int mPage = 0;
	int mCursor = 0; // cell inside the page

	TextComponent mDetails; // the line under the grid

private:
	void moveCursor(int dx, int dy);
	void changePage(int delta);
	int cellAt(int x, int y) const;

	NinePatchComponent mBox;
	TextComponent mTitle;
	TextComponent mSubtitle;
	std::vector<Vector4f> mRects; // x, y, w, h of each cell of a page, relative to the popup
	bool mFinished = false;
};

#endif // ES_APP_GUIS_GUI_GRID_PICKER_H
