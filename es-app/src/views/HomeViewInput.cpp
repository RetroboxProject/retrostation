#include "views/HomeViewShared.h"

// ---------------------------------------------------------------------------------------------
// input

bool HomeView::input(InputConfig* config, Input input)
{
	// choosing the color of the background: A keeps it, B puts the previous one back, the rest goes through the strip
	if (mColorMode)
	{
		const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
		const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;

		if (input.value == 0)
		{
			if (dx != 0 || dy != 0)
				mHeld.release();
			return false;
		}

		if (dx != 0 || dy != 0)
		{
			mHeld.press(dx, dy);
			stepDirection(dx, dy);
			return true;
		}

		mHeld.release();
		if (config->isMappedTo(BUTTON_OK, input))
			endColorMode(true);
		else if (config->isMappedTo(BUTTON_BACK, input))
			endColorMode(false);
		else if (config->isMappedTo("y", input))
			cycleTileColor(1);
		else if (config->isMappedTo("x", input))
			cycleTileColor(-1);

		return true;
	}

	// in the dock A is only one thing: there is no need to wait until it is let go
	if (mDockFocus && input.value != 0 && config->isMappedTo(BUTTON_OK, input))
	{
		activateDock(mDock);
		return true;
	}

	// A is short (launch, or the info) or long (the tile is edited, from update())
	if (mTileMode == TileMode::None && !mDockFocus && mOKButton.isShortPressed(config, input))
	{
		activate(mTileSelected);
		return true;
	}

	// the directions repeat while they are held, as in the game lists
	const int dx = config->isMappedLike("right", input) ? 1 : config->isMappedLike("left", input) ? -1 : 0;
	const int dy = config->isMappedLike("down", input) ? 1 : config->isMappedLike("up", input) ? -1 : 0;

	if (input.value == 0)
	{
		// (the release of a hat or an axis matches every direction of it, not only the one that was pressed: any
		// release of a direction ends the repeat, or a light tap could leave it running)
		if (dx != 0 || dy != 0)
			mHeld.release();

		return false;
	}

	if (dx != 0 || dy != 0)
	{
		mHeld.press(dx, dy);
		stepDirection(dx, dy);
		return true;
	}

	// anything else that is pressed ends the repeat
	mHeld.release();

	if (mTileMode == TileMode::Edit)
		return tileModeInput(config, input);

	// Y asks the widget of the random game for another suggestion
	if (config->isMappedTo("y", input) && input.value != 0)
	{
		rollRandomGame(true);
		return true;
	}

	if (config->isMappedTo(BUTTON_OK, input))
		return true;

	// B leaves the dock for the content
	if (mDockFocus && config->isMappedTo(BUTTON_BACK, input))
	{
		mDockFocus = false;
		return true;
	}


	return false;
}

std::vector<HelpPrompt> HomeView::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;

	if (mColorMode)
	{
		prompts.push_back(HelpPrompt("left/right", _("COLOR")));
		prompts.push_back(HelpPrompt(BUTTON_OK, _("ACCEPT")));
		prompts.push_back(HelpPrompt(BUTTON_BACK, _("CANCEL")));
		return prompts;
	}

	prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));

	if (mTileMode == TileMode::Edit)
	{
		prompts.clear();
		if (mPadGrab || mPadHandle >= 0)
		{
			prompts.push_back(HelpPrompt("up/down/left/right", mPadGrab ? _("MOVE") : _("RESIZE")));
			prompts.push_back(HelpPrompt(BUTTON_OK, _("DONE")));
		}
		else
		{
			prompts.push_back(HelpPrompt("up/down/left/right", _("CHOOSE")));
			prompts.push_back(HelpPrompt(BUTTON_OK, mTileSelected < 0 ? _("ADD") : _("MOVE")));
			if (mTileSelected >= 0)
			{
				prompts.push_back(HelpPrompt("l", _("SIDE")));
				prompts.push_back(HelpPrompt("r", _("SIDE")));
				if (tileHasPictures(mTileSelected))
					prompts.push_back(HelpPrompt(BUTTON_OPTIONS, _("PICTURE")));
				prompts.push_back(HelpPrompt("x", _("REMOVE")));
			}
			if (paletteAvailable())
				prompts.push_back(HelpPrompt("y", _("COLOR")));
			prompts.push_back(HelpPrompt(BUTTON_BACK, _("DONE")));
		}
		return prompts;
	}

	{
		const bool freeCell = !mDockFocus && mTileSelected < 0;
		prompts.push_back(HelpPrompt(BUTTON_OK, mDockFocus ? _("SELECT") : freeCell ? _("ADD") : (ViewController::pressShowsInfo() ? _("INFO") : _("LAUNCH"))));
		if (!mDockFocus && !freeCell)
			prompts.push_back(HelpPrompt(BUTTON_OK, _("EDIT (HOLD)")));
	}

	return prompts;
}

// ---------------------------------------------------------------------------------------------
// touch and mouse

// Puts the cursor on the empty cell at a point of the screen, if there is one in reach of the cursor
bool HomeView::freeCellAt(int x, int y)
{
	Renderer::Rect view = viewport();
	if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return false;

	float cell = cellSize();
	int col = (int)((x - view.x + mScroll) / cell);
	int row = (int)((y - view.y) / cell);

	if (row >= HomeLayout::ROWS || col > lastCursorColumn() || tileAtCell(col, row) >= 0)
		return false;

	mCursorCol = col;
	mCursorRow = row;
	mTileSelected = -1;
	return true;
}

int HomeView::tileAt(int x, int y) const
{
	Renderer::Rect view = viewport();
	if (x < view.x || x >= view.x + view.w || y < view.y || y >= view.y + view.h)
		return -1;

	float cell = cellSize();
	float cx = (x - view.x + mScroll) / cell;
	float cy = (y - view.y) / cell;

	for (int i = 0; i < (int)mCells.size(); i++)
		if (cx >= mCells[i].col && cx < mCells[i].col + mCells[i].w && cy >= mCells[i].row && cy < mCells[i].row + mCells[i].h)
			return i;

	return -1;
}

bool HomeView::onMouseClick(int button, bool pressed, int x, int y)
{
	if (button != 1)
		return false;

	// choosing the color of the background: a touch is a tap when it is let go
	if (mColorMode)
	{
		// (the end of a touch that began over the menus that closed to get here is not a tap)
		if (pressed)
			mColorPressed = true;
		else if (mColorPressed)
		{
			mColorPressed = false;
			colorTap(x, y);
		}

		return true;
	}

	if (pressed)
	{
		mPointer.press(x, y);
		mPressMs = 0;
		mLiftTile = mDragTile = mHandle = -1;
		mWidgetTouch = -1;
		mWidgetGrab = false;
		mBarDrag = mScrollbar.touches(x, y);
		mDockPressed = mBarDrag ? -1 : dockAt(x, y);
		if (mBarDrag)
		{
			mPointer.dragging = true;
			scrollbarTo(x);
		}

		// a handle of the tile that is selected: a press that travels pulls it, it is not a scroll. One that does not is a tap
		// on what is there (what a handle takes is larger than what is drawn, and it goes over the tiles around)
		if (!mBarDrag)
			mHandle = handleAt(x, y);

		// a press on a widget of Android is for it from the first moment (a button is seen pressed, a list takes the finger);
		// it stops being for it if the finger goes sideways (it is the dashboard that scrolls) or stays (the tile is lifted)
		if (!mBarDrag && mDockPressed < 0 && mHandle < 0 && mTileMode == TileMode::None)
		{
			const int tile = tileAt(x, y);
			if (tile >= 0 && mTiles[tile].kind == HomeLayout::Kind::AndroidWidget)
			{
				mWidgetTouch = tile;
				sendWidgetTouch(tile, 0, x, y);
			}
		}

		mWindow->setMouseCapture(this);
		return true;
	}

	if (!mPointer.pressed)
		return false;

	// the end of a touch that a widget of Android was having
	const int widgetTile = mWidgetTouch;
	const bool widgetGrabbed = mWidgetGrab;
	mWidgetTouch = -1;
	mWidgetGrab = false;
	if (widgetTile >= 0)
		sendWidgetTouch(widgetTile, 1, x, y);

	mWindow->releaseMouseCapture();
	mBarDrag = false;
	mDockPressed = -1;

	const bool wasHandle = mHandle >= 0;
	const bool wasDrag = mDragTile >= 0;
	const int wasLifted = mLiftTile;
	mHandle = -1;
	mLiftTile = -1;

	const bool tap = mPointer.release();

	// a gesture that the widget took (a list that was moved) is not a tap on anything
	if (widgetGrabbed)
		return true;

	if (wasHandle && !tap)
	{
		saveTiles();
		return true;
	}

	if (wasDrag)
	{
		mDragX = x;
		mDragY = y;
		updateTileDrag();
		endTileDrag();
		return true;
	}

	// held and let go: this is the tile that is edited now (if they were being edited already, it is only a slow tap)
	if (wasLifted >= 0 && wasLifted < (int)mTiles.size() && mTileMode == TileMode::None)
	{
		editTile(wasLifted);
		return true;
	}

	if (tap && mTileMode == TileMode::Edit)
		editTap(x, y);
	else if (tap)
	{
		int dock = dockAt(x, y);
		if (dock >= 0)
		{
			mDock = dock;
			mDockFocus = true; // (there is one cursor: it goes where the touch was)
			mDockHover = -1;
			activateDock(dock);
		}
		else
		{
			int tile = tileAt(x, y);
			if (tile >= 0)
			{
				mDockFocus = false;
				mTileSelected = tile;
				mLastTouched = tile;
				if (mTiles[tile].kind == HomeLayout::Kind::AndroidWidget)
				{
					// (it had the touch already: see the press)
					if (widgetTile != tile)
					{
						const Renderer::Rect view = viewport();
						touchWidget(tile, x - view.x + mScroll - mCells[tile].col * cellSize(), y - view.y - mCells[tile].row * cellSize());
					}
				}
				else
					activate(tile);
			}
			else if (freeCellAt(x, y))
			{
				// (an empty place is held to edit the tiles: a tap only puts the cursor there)
				mDockFocus = false;
			}
		}
	}

	return true;
}

void HomeView::onMouseLeave()
{
	GuiComponent::onMouseLeave();
	mDockHover = -1;
}

void HomeView::onMouseMove(int x, int y)
{
	if (mColorMode)
		return;

	mDockHover = dockAt(x, y);
	mHandleHover = mPointer.pressed ? -1 : handleAt(x, y);

	if (!mPointer.pressed)
		return;

	if (mHandle >= 0)
	{
		if (!mPointer.dragging && std::hypot((float)(x - mPointer.pressX), (float)(y - mPointer.pressY)) > Renderer::getTouchSlop())
		{
			HomeLayout::fix(mTiles);
			mPointer.dragging = true;
		}

		if (mPointer.dragging)
			updateHandleDrag(x, y);
		return;
	}

	if (mDragTile >= 0)
	{
		mDragX = x;
		mDragY = y;
		updateTileDrag();
		return;
	}

	// a tile that is held (lifted) and then moves is dragged; as long as it stays, the dashboard does not scroll
	if (mLiftTile >= 0)
	{
		if (std::hypot((float)(x - mPointer.pressX), (float)(y - mPointer.pressY)) > Renderer::getTouchSlop())
			beginTileDrag(x, y);

		return;
	}

	// a finger on a widget of Android: up and down is for the widget (it scrolls what it has), sideways is for the dashboard
	if (mWidgetTouch >= 0)
	{
		if (!mWidgetGrab)
		{
			const float dx = (float)(x - mPointer.pressX), dy = (float)(y - mPointer.pressY);
			if (std::hypot(dx, dy) > Renderer::getTouchSlop())
			{
				if (std::fabs(dy) > std::fabs(dx))
				{
					mWidgetGrab = true;
					mPointer.dragging = true; // (not a tap, and not a press that lifts the tile)
				}
				else
				{
					sendWidgetTouch(mWidgetTouch, 3, x, y);
					mWidgetTouch = -1;
				}
			}
		}

		if (mWidgetGrab)
		{
			sendWidgetTouch(mWidgetTouch, 2, x, y);
			return;
		}
	}

	// a press that slides off its icon is not a tap on it any more
	if (mDockPressed >= 0 && mDockPressed != mDockHover)
		mDockPressed = -1;

	if (mBarDrag)
	{
		scrollbarTo(x);
		return;
	}

	// the dashboard scrolls sideways; a press that travels is a scroll, not a tap
	if (mPointer.drag(x, y, true, mScroll, maxScroll()))
		mShownScroll = mScroll; // (it goes with the finger)
}

bool HomeView::onMouseWheel(int delta)
{
	if (mColorMode)
		return true;

	mScroll -= delta * cellSize() * 0.5f;
	clampScroll();
	return true;
}

