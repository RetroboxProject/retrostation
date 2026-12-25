#include "views/HomeViewShared.h"
#include "UiMetrics.h"

void HomeView::updateEditHint()
{
	if (mTileMode != TileMode::Edit)
		mEditHint->setText("");
	else if (mPadGrab)
		mEditHint->setText(_("MOVING THE TILE"));
	else if (mPadHandle >= 0)
		mEditHint->setText(_("RESIZING THE TILE"));
	else
		mEditHint->setText(_("EDITING THE TILES"));
}

// One step in a direction: the cursor, or the tile that is being moved or resized
void HomeView::stepDirection(int dx, int dy)
{
	using HomeLayout::Direction;

	// choosing the color of the background: the directions go through the strip
	if (mColorMode)
	{
		if (dx != 0)
			cycleTileColor(dx);
		return;
	}

	// it sounds when something moved: the cursor, the dock, or the tile that is being moved or resized
	const auto state = [this]
	{
		std::string key = std::to_string(mCursorCol) + "," + std::to_string(mCursorRow) + "," + std::to_string(mTileSelected) + "," + std::to_string(mDock) + "," + std::to_string(mDockFocus);
		if (mTileSelected >= 0 && mTileSelected < (int)mTiles.size())
			key += "," + std::to_string(mTiles[mTileSelected].col) + "," + std::to_string(mTiles[mTileSelected].row) + "," + std::to_string(mTiles[mTileSelected].w) + "," + std::to_string(mTiles[mTileSelected].h);
		return key;
	};
	const std::string before = state();

	if (mPadGrab)
		moveSelectedTile(dx < 0 ? Direction::Left : dx > 0 ? Direction::Right : dy < 0 ? Direction::Up : Direction::Down);
	else if (mPadHandle >= 0)
		pullHandle(mPadHandle, mPadHandle < 2 ? dx : dy);
	else
	{
		move(dx, dy);

		// (the tile that the cursor reaches is the one that is edited)
		if (mTileMode == TileMode::Edit && mTileSelected >= 0)
			touchTile(mTileSelected);
	}

	// the cursor goes with the tile that is moved
	if ((mPadGrab || mPadHandle >= 0) && mTileSelected >= 0 && mTileSelected < (int)mCells.size())
	{
		mCursorCol = mCells[mTileSelected].col;
		mCursorRow = mCells[mTileSelected].row;
	}

	if (state() != before)
	{
		Sound::navigation(Sound::Nav::Scroll);
		ViewController::get()->updateHelpPrompts(); // (each tile has its own)
	}
}

// What the buttons do while the tiles are edited (the directions are in input(): they repeat). Everything here is a way
// to do what a finger does: grab a tile (A), choose a side to pull (L1, R1), the picture of the tile (BUTTON_OPTIONS, a tap on it)
bool HomeView::tileModeInput(InputConfig* config, Input input)
{
	if (config->isMappedTo(BUTTON_OK, input))
	{
		if (mTileSelected < 0)
			openWidgetPicker(); // (an empty cell: the button +)
		else if (mPadGrab || mPadHandle >= 0)
			releasePad();
		else
			grabTile();
	}
	else if (config->isMappedTo(BUTTON_BACK, input))
	{
		if (mPadGrab || mPadHandle >= 0)
			releasePad();
		else
			endEdit();
	}
	else if (config->isMappedTo(BUTTON_OPTIONS, input))
	{
		releasePad();
		openArtworkPicker();
	}
	else if (config->isMappedTo("y", input))
	{
		if (paletteAvailable())
			cycleTileColor(1);
	}
	else if (config->isMappedTo("x", input))
	{
		// (the way of the bin for the buttons: the tile that is selected goes)
		if (mTileSelected >= 0 && !mPadGrab && mPadHandle < 0)
			removeSelectedTile();
	}
	else if ((config->isMappedTo("pageup", input) || config->isMappedTo("pagedown", input)) && mTileSelected >= 0 && !mPadGrab)
		cycleHandle(config->isMappedTo("pagedown", input) ? 1 : -1);

	// nothing else gets through meanwhile
	return true;
}

// Letting go of what the buttons hold: the changes were already shown, now they are kept
void HomeView::releasePad()
{
	if (!mPadGrab && mPadHandle < 0)
		return;

	mPadGrab = false;
	mPadHandle = -1;
	saveTiles();
	updateEditHint();
	ViewController::get()->updateHelpPrompts();
}

// The side that the directions pull: the next one (or the previous one) around the tile, from the left one
void HomeView::cycleHandle(int step)
{
	static const int order[4] = { 0, 2, 1, 3 }; // left, top, right, bottom
	int at = -1;
	for (int i = 0; i < 4; i++)
		if (order[i] == mPadHandle)
			at = i;

	mPadHandle = at < 0 ? (step > 0 ? 1 : 0) : order[(at + step + 4) % 4];
	updateEditHint();
	Sound::navigation(Sound::Nav::Scroll);
}

// The buttons take the selected tile, to move it
void HomeView::grabTile()
{
	touchTile(mTileSelected);
	mPadGrab = true;
	updateEditHint();
	ViewController::get()->updateHelpPrompts();
}

void HomeView::addTile(const HomeLayout::Tile& wanted)
{
	// there are no two tiles for the same thing
	for (const HomeLayout::Tile& other : mTiles)
		if (HomeLayout::identity(other) == HomeLayout::identity(wanted))
		{
			mWindow->displayNotificationMessage(_("THERE IS ALREADY A TILE FOR THIS ON HOME"));
			return;
		}

	HomeLayout::Tile tile = wanted;
	HomeLayout::fix(mTiles);

	// on the empty cell of the cursor, if the tile fits around it (it may take the cells to the left or above too)
	if (mTileSelected < 0)
	{
		bool done = false;
		for (int up = 0; up < tile.h && !done; up++)
			for (int left = 0; left < tile.w && !done; left++)
			{
				std::vector<HomeLayout::Tile> test = mTiles;
				HomeLayout::Tile candidate = tile;
				candidate.col = mCursorCol - left;
				candidate.row = mCursorRow - up;
				test.push_back(candidate);

				std::vector<HomeLayout::Cell> cells = HomeLayout::place(test);
				if (cells.back().col == candidate.col && cells.back().row == candidate.row)
				{
					tile = candidate;
					done = true;
				}
			}
	}

	mTiles.push_back(tile);
	mTileSelected = (int)mTiles.size() - 1;
	mCells = HomeLayout::place(mTiles);
	HomeLayout::fix(mTiles);
	saveTiles();
	relayoutTiles();
	ensureVisible();
}

void HomeView::removeSelectedTile()
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	// it can be moved and resized, but there is always one
	if (mTiles[mTileSelected].kind == HomeLayout::Kind::NowPlaying)
	{
		mWindow->displayNotificationMessage(_("THIS TILE CANNOT BE REMOVED"));
		return;
	}

#ifdef __ANDROID__
	if (mTiles[mTileSelected].kind == HomeLayout::Kind::AndroidWidget)
		AndroidBridge::widgetRelease(mTiles[mTileSelected].widgetId);
#endif

	// what is around it stays where it is: there is a gap now
	HomeLayout::fix(mTiles);
	mTiles.erase(mTiles.begin() + mTileSelected);
	const HomeLayout::Cell freed = mCells[mTileSelected];
	mCells = HomeLayout::place(mTiles);
	mCursorCol = freed.col;
	mCursorRow = freed.row;
	mTileSelected = -1; // the cursor stays on the cell that was left
	saveTiles();
	relayoutTiles();
	clampScroll();
}

// A side of the tile moves one cell in the direction of the buttons: the same as pulling its handle with a finger (a
// positive delta is to the right or down). The limits are the ones of the handles: see tryRect
void HomeView::pullHandle(int handle, int delta)
{
	if (delta == 0 || mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	HomeLayout::fix(mTiles);
	const HomeLayout::Tile t = mTiles[mTileSelected];
	switch (handle)
	{
	case 0: tryRect(mTileSelected, t.col + delta, t.row, t.w - delta, t.h); break; // left
	case 1: tryRect(mTileSelected, t.col, t.row, t.w + delta, t.h); break;        // right
	case 2: tryRect(mTileSelected, t.col, t.row + delta, t.w, t.h - delta); break; // top
	case 3: tryRect(mTileSelected, t.col, t.row, t.w, t.h + delta); break;        // bottom
	}
}

// One cell in that direction: the same as dropping the tile there (see moveTileTo)
void HomeView::moveSelectedTile(HomeLayout::Direction direction)
{
	if (mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const int dcol = direction == HomeLayout::Direction::Left ? -1 : direction == HomeLayout::Direction::Right ? 1 : 0;
	const int drow = direction == HomeLayout::Direction::Up ? -1 : direction == HomeLayout::Direction::Down ? 1 : 0;

	HomeLayout::fix(mTiles);
	const HomeLayout::Cell here = HomeLayout::place(mTiles)[mTileSelected];
	moveTileTo(mTileSelected, here.col + dcol, here.row + drow, mTiles);
}

// The one way a tile is moved, with the buttons or with a finger: it goes to (col, row) over the tiles that were as `base`
// (what is in the way makes room: see HomeLayout::relocate). False when it does not fit there; nothing changes then.
bool HomeView::moveTileTo(int index, int col, int row, const std::vector<HomeLayout::Tile>& base)
{
	std::vector<HomeLayout::Tile> test = base;
	if (!HomeLayout::relocate(test, index, col, row))
		return false;

	mTiles = test;
	applyTiles();
	return true;
}

// The ones that show the picture of a game or an app that is always the same
bool HomeView::tileHasPictures(int index) const
{
	return gameOfTile(index) != nullptr && mTiles[index].kind != HomeLayout::Kind::Continue;
}

// The picture of the tile: a preview of each one the game has (the usual one, those of its media, those scraped
// from SteamGridDB before or taken from a file) and the options to get another
void HomeView::openArtworkPicker()
{
	if (!tileHasPictures(mTileSelected))
		return;

	FileData* game = gameOfTile(mTileSelected);
	const HomeLayout::Tile tile = mTiles[mTileSelected];
	const bool app = AppsView::isApp(game);

	std::vector<GuiTileArtPicker::Entry> entries;
	HomeLayout::Tile usual = tile;
	usual.art.clear();
	usual.picture.clear();
	bool custom = false;
	entries.push_back({ _("DEFAULT"), tileArtwork(usual, game, app, custom), "" });

	int current = 0;
	const std::string chosen = !tile.art.empty() ? tile.art : (tile.picture.empty() ? "" : TileArtScrape::picturePath(game, tile.picture));
	for (const Art& art : artworkOf(game))
	{
		if (!chosen.empty() && art.path == chosen)
			current = (int)entries.size();

		entries.push_back({ art.label, art.path, art.path });
	}

	const int fromFile = (int)entries.size();
	entries.push_back({ _("FROM A FILE"), "", "", true });
	entries.push_back({ "STEAMGRIDDB", "", "", true });

	Window* window = mWindow;
	const std::string name = game->getName();

	// the tile is looked for again when the choice is made: the dashboard may have changed meanwhile
	auto choose = [this, tile, game](const std::string& art)
	{
		for (int i = 0; i < (int)mTiles.size(); i++)
			if (mTiles[i].kind == tile.kind && mTiles[i].system == tile.system && mTiles[i].path == tile.path)
			{
				// a picture of the media of the frontend is kept as its kind; another one, as the file
				mTiles[i].picture = TileArtScrape::pictureKind(game, art);
				mTiles[i].art = mTiles[i].picture.empty() ? art : "";
				saveTiles();
				relayoutTiles(); // (the view of the tile is not the one it had)
				return;
			}
	};

	window->pushGui(new GuiTileArtPicker(window, _("CHANGE THE PICTURE"), name, entries, current,
		[window, entries, fromFile, choose, game](GuiTileArtPicker::Result result, int picked)
		{
			if (result != GuiTileArtPicker::Result::Picked || picked < 0 || picked >= (int)entries.size())
				return;

			if (!entries[picked].more)
				choose(entries[picked].value);
			else if (picked != fromFile)
				TileArtScrape::start(window, game, choose);
			else
				SystemPicker::image(window, _("CHANGE THE PICTURE"), "", [window, choose, game](const std::string& path)
				{
					const std::string saved = TileArtScrape::savePicture(game, path);
					if (saved.empty())
						window->pushGui(new GuiMsgBox(window, _("THE IMAGE COULD NOT BE SAVED")));
					else
						choose(saved);
				});
		}));
}

void HomeView::pinShortcut(Window* window, FileData* game)
{
	std::vector<HomeLayout::Tile> tiles = loadSavedTiles(nullptr);
	HomeLayout::ensureNowPlaying(tiles);

	for (const HomeLayout::Tile& tile : tiles)
		if (tile.sameShortcut(game->getSystemName(), game->getPath()))
		{
			window->displayNotificationMessage(_("ALREADY PINNED TO HOME"));
			return;
		}

	HomeLayout::Tile tile;
	tile.kind = HomeLayout::Kind::Shortcut;
	tile.system = game->getSystemName();
	tile.path = game->getPath();
	tiles.push_back(tile);

	HomeLayout::save(HomeLayout::tilesDir(), tiles);
	invalidate(true);

	window->displayNotificationMessage(_("PINNED TO HOME"));
}

static bool sTilesStale = false;
static bool sArtStale = false;

void HomeView::invalidate(bool tilesChanged)
{
	if (tilesChanged)
		sTilesStale = true;
	else
		sArtStale = true;
}

void HomeView::applyStale()
{
	// (not while a tile is being moved or resized: it would lose what is in the air)
	if (mTileMode != TileMode::None || (!sTilesStale && !sArtStale))
		return;

	const bool tiles = sTilesStale;
	sTilesStale = sArtStale = false;

	if (tiles)
		reload();
	else
		relayoutTiles();
}

void HomeView::unpinShortcut(FileData* game)
{
	std::vector<HomeLayout::Tile> tiles = loadSavedTiles(nullptr);
	HomeLayout::ensureNowPlaying(tiles);

	const size_t before = tiles.size();
	tiles.erase(std::remove_if(tiles.begin(), tiles.end(), [game](const HomeLayout::Tile& tile)
	{
		return tile.sameShortcut(game->getSystemName(), game->getPath());
	}), tiles.end());

	if (tiles.size() != before)
	{
		HomeLayout::save(HomeLayout::tilesDir(), tiles);
		invalidate(true);
	}
}

// ---------------------------------------------------------------------------------------------
// editing with a finger or the mouse

// Where the button + is: at the end of the row of the title
Renderer::Rect HomeView::plusRect() const
{
	const int size = (int)editRowHeight();
	const Renderer::Rect view = viewport();
	return Renderer::Rect(view.x + view.w - size, (int)UiMetrics::titleTop(), size, size);
}

// The area of the dashboard (empty cells too)
bool HomeView::inPanelAt(int x, int y) const
{
	const Renderer::Rect view = viewport();
	return x >= view.x && x < view.x + view.w && y >= view.y && y < view.y + view.h;
}

void HomeView::beginEdit(int selected)
{
	if (mTileMode != TileMode::None)
		return;

	HomeLayout::fix(mTiles);
	LOG(LogInfo) << "Home: editing the tiles (selected " << selected << ")";
	mTileMode = TileMode::Edit;
	mDockFocus = false;
	mLastTouched = selected >= 0 ? selected : mTileSelected; // (nothing touched yet: the one the cursor was on)
	mTileSelected = selected;
	mLiftTile = mDragTile = mHandle = -1;
	mPadGrab = false;
	mPadHandle = -1;
	updateEditHint();
	ViewController::get()->updateHelpPrompts();
	Sound::navigation(Sound::Nav::Scroll);
}

// The editing goes to a tile (it begins there if it had not)
void HomeView::editTile(int tile)
{
	mDockFocus = false;
	if (mTileMode == TileMode::None)
		beginEdit(tile);
	touchTile(tile);
}

// A tile was touched: it is the one the cursor is on (and the one the editing leaves it on)
void HomeView::touchTile(int tile)
{
	if (tile < 0 || tile >= (int)mCells.size())
		return;

	mPadGrab = false;
	mPadHandle = -1;
	mTileSelected = tile;
	mLastTouched = tile;
	mCursorCol = mCells[tile].col;
	mCursorRow = mCells[tile].row;
	mSelectFlash = 1.0f;
	ViewController::get()->updateHelpPrompts();
}

void HomeView::endEdit()
{
	if (mTileMode != TileMode::Edit)
		return;

	mTileMode = TileMode::None;
	mLiftTile = mDragTile = mHandle = -1;
	mPadGrab = false;
	mPadHandle = -1;

	// the cursor stays on the tile that was touched last, or on the first one if none was
	const int target = mLastTouched >= 0 && mLastTouched < (int)mCells.size() ? mLastTouched : mCells.empty() ? -1 : 0;
	if (target >= 0)
	{
		mTileSelected = target;
		mCursorCol = mCells[target].col;
		mCursorRow = mCells[target].row;
	}
	mLastTouched = -1;
	saveTiles();
	updateEditHint();
	clampScroll();
	ViewController::get()->updateHelpPrompts();
}

// A tap while the tiles are edited
void HomeView::editTap(int x, int y)
{
	// a color of the palette
	const int swatch = swatchAt(x, y);
	if (swatch >= 0)
	{
		setTileColor(swatch);
		return;
	}

	const Renderer::Rect plus = plusRect();
	if (x >= plus.x && x < plus.x + plus.w && y >= plus.y && y < plus.y + plus.h)
	{
		openWidgetPicker();
		return;
	}

	const int tile = tileAt(x, y);
	if (tile >= 0 && tile == mTileSelected)
	{
		// the tile that is being edited: its picture
		openArtworkPicker();
		return;
	}

	if (tile >= 0)
	{
		// the handles go to this one, and the others step back
		touchTile(tile);
		Sound::navigation(Sound::Nav::Scroll);
		return;
	}

	// an empty place: the editing ends
	if (inPanelAt(x, y))
	{
		endEdit();
		return;
	}
}

// A tile that was held and then moves: from here it follows the finger
void HomeView::beginTileDrag(int x, int y)
{
	const int tile = mLiftTile;
	mLiftTile = -1;
	if (tile < 0 || tile >= (int)mTiles.size() || tile >= (int)mCells.size())
		return;

	if (mTileMode == TileMode::None)
		beginEdit(tile);
	else
		HomeLayout::fix(mTiles);

	touchTile(tile);
	mDragBase = mTiles;
	mDragOverTrash = false;
	mDragDropValid = true;
	mDragTile = tile;
	mDragX = x;
	mDragY = y;
	mDragCol = mCells[tile].col;
	mDragRow = mCells[tile].row;
	mPointer.dragging = true; // (what follows is not a tap)

	// where the tile is now on the screen: the finger holds it from there
	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const HomeLayout::Cell& place = mCells[tile];
	const TileAnim shown = tile < (int)mTileAnim.size() ? mTileAnim[tile] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
	mDragOffX = x - (view.x + shown.col * cell - mShownScroll);
	mDragOffY = y - (view.y + shown.row * cell);
}

// The place under the tile that is dragged: the others make room for it
void HomeView::updateTileDrag()
{
	if (mDragTile < 0 || mDragTile >= (int)mCells.size())
		return;

	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const HomeLayout::Cell slot = mCells[mDragTile];

	// pulled over the bin: the others stay as they are, the tile goes if it is let go there
	const bool overTrash = (mDragX - mDragOffX) + slot.w * cell / 2 < trashEdge();
	if (overTrash != mDragOverTrash)
	{
		mDragOverTrash = overTrash;
		Sound::navigation(Sound::Nav::Scroll);
	}
	if (overTrash)
	{
		mDragDropValid = false;
		return;
	}

	const float fcol = (mDragX - mDragOffX - view.x + mShownScroll) / cell;
	const float frow = (mDragY - mDragOffY - view.y) / cell;
	const int col = std::min(std::max((int)std::lround(fcol), 0), HomeLayout::MAX_COLUMNS - slot.w);
	const int row = std::min(std::max((int)std::lround(frow), 0), HomeLayout::ROWS - slot.h);

	if (col == mDragCol && row == mDragRow)
	{
		mDragDropValid = true;
		return;
	}

	// Every step is worked out from the original layout; an invalid release cancels its preview.
	if (!moveTileTo(mDragTile, col, row, mDragBase))
	{
		mDragDropValid = false;
		return;
	}

	mDragCol = col;
	mDragRow = row;
	mDragDropValid = true;
	Sound::navigation(Sound::Nav::Scroll);
}

// The zone of the bin: the margin at the left of the dashboard and a little more
float HomeView::trashEdge() const
{
	return std::max(0.0f, (float)viewport().x) + cellSize() * 0.35f;
}

void HomeView::endTileDrag()
{
	const int tile = mDragTile;
	const bool trash = mDragOverTrash;
	const bool validDrop = mDragDropValid;
	const std::vector<HomeLayout::Tile> originalTiles = mDragBase;
	mDragTile = -1;
	mDragOverTrash = false;
	mDragBase.clear();

	// A drag is only committed on a tile drop. The trash gesture removes the tile, not the
	// rearrangement previews made while crossing other tiles.
	if (trash && tile >= 0 && tile < (int)mTiles.size())
	{
		mTiles = originalTiles;
		applyTiles();
		if (mTiles[tile].kind != HomeLayout::Kind::NowPlaying)
		{
			mTileSelected = tile;
			removeSelectedTile();
			return;
		}

		mWindow->displayNotificationMessage(_("THIS TILE CANNOT BE REMOVED"));
	}
	else if (!trash && !validDrop && tile >= 0)
	{
		mTiles = originalTiles;
		applyTiles();
	}

	// it glides from where the finger left it to its place
	if (tile >= 0 && tile < (int)mTileAnim.size())
	{
		const float cell = cellSize();
		const Renderer::Rect view = viewport();
		mTileAnim[tile].col = (mDragX - mDragOffX - view.x + mShownScroll) / cell;
		mTileAnim[tile].row = (mDragY - mDragOffY - view.y) / cell;
	}

	saveTiles();
	ensureVisible();
}

// The handle of the selected tile that is under (x, y): 0 left, 1 right, 2 top, 3 bottom; -1 if none
int HomeView::handleAt(int x, int y) const
{
	if (mTileMode != TileMode::Edit || mDragTile >= 0 || mTileSelected < 0 || mTileSelected >= (int)mCells.size())
		return -1;

	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const HomeLayout::Cell& c = mCells[mTileSelected];
	const float left = view.x + c.col * cell - mShownScroll, top = view.y + c.row * cell;
	const float right = left + c.w * cell, bottom = top + c.h * cell;
	const float centers[4][2] = { { left, top + (bottom - top) / 2 }, { right, top + (bottom - top) / 2 }, { left + (right - left) / 2, top }, { left + (right - left) / 2, bottom } };

	// (a finger is thick: the target is wider than the handle that is drawn)
	const float reach = std::max(cell * 0.2f, 26.0f);
	int best = -1;
	float bestDistance = reach;
	for (int i = 0; i < 4; i++)
	{
		const float distance = std::hypot(x - centers[i][0], y - centers[i][1]);
		if (distance <= bestDistance)
		{
			bestDistance = distance;
			best = i;
		}
	}

	return best;
}

// The size and the place of a tile, if that is allowed (the same limits as with the buttons: it does not go over another tile)
bool HomeView::tryRect(int index, int col, int row, int w, int h)
{
	if (index < 0 || index >= (int)mTiles.size())
		return false;

	const HomeLayout::Tile before = mTiles[index];
	HomeLayout::Tile& tile = mTiles[index];
	tile.col = col;
	tile.row = row;
	tile.w = w;
	tile.h = h;
	HomeLayout::clampSize(tile);

	bool valid = tile.w == w && tile.h == h && col >= 0 && row >= 0 && col + w <= HomeLayout::MAX_COLUMNS && row + h <= HomeLayout::ROWS;

	if (valid && tile.kind == HomeLayout::Kind::NowPlaying && !HomeLayout::validShape(tile))
		valid = false;

	if (valid)
	{
		const std::vector<HomeLayout::Cell> cells = HomeLayout::place(mTiles);
		for (size_t i = 0; i < mTiles.size() && valid; i++)
		{
			// every tile is where it was; the one that changes is where and as big as it was asked
			valid = cells[i].col == mTiles[i].col && cells[i].row == mTiles[i].row;
			if (valid && (int)i == index)
				valid = cells[i].w == mTiles[i].w && cells[i].h == mTiles[i].h;
		}
	}

	if (!valid)
	{
		tile = before;
		return false;
	}

	applyTiles();
	return true;
}

// A handle is pulled: its side goes to the line of the grid that is nearest to the finger, as far as it is allowed
void HomeView::updateHandleDrag(int x, int y)
{
	if (mHandle < 0 || mTileSelected < 0 || mTileSelected >= (int)mTiles.size())
		return;

	const float cell = cellSize();
	const Renderer::Rect view = viewport();
	const int gx = (int)std::lround((x - view.x + mShownScroll) / cell);
	const int gy = (int)std::lround((y - view.y) / cell);
	const int index = mTileSelected;
	const HomeLayout::Tile now = mTiles[index];

	// the wanted value is tried first, then the ones between it and the one the tile has
	auto walk = [&](int wanted, int current, const std::function<bool(int)>& attempt)
	{
		for (int value = wanted; value != current; value += value < current ? 1 : -1)
			if (attempt(value))
				return;
	};

	switch (mHandle)
	{
	case 0: // left: the right side stays
		walk(gx, now.col, [&](int col) { return tryRect(index, col, now.row, now.col + now.w - col, now.h); });
		break;
	case 1: // right
		walk(gx - now.col, now.w, [&](int w) { return tryRect(index, now.col, now.row, w, now.h); });
		break;
	case 2: // top
		walk(gy, now.row, [&](int row) { return tryRect(index, now.col, row, now.w, now.row + now.h - row); });
		break;
	case 3: // bottom
		walk(gy - now.row, now.h, [&](int h) { return tryRect(index, now.col, now.row, now.w, h); });
		break;
	}
}

