#include "views/HomeViewShared.h"

// ---------------------------------------------------------------------------------------------
// drawing

void HomeView::renderAnalogClock(const Transform4x4f& trans, float cx, float cy, float radius, unsigned int color)
{
	const struct tm& local = mLocal;

	auto rotated = [&](float angle)
	{
		Transform4x4f t = trans;
		t.translate(Vector3f(cx, cy, 0));
		t.rotateZ(angle);
		Renderer::setMatrix(t);
	};

	// the hours
	for (int i = 0; i < 12; i++)
	{
		bool quarter = i % 3 == 0;
		float length = radius * (quarter ? 0.14f : 0.07f);
		float thick = std::max(1.5f, radius * (quarter ? 0.045f : 0.03f));
		rotated(i * PI / 6);
		Renderer::drawRect(-thick / 2, -radius, thick, length, color);
	}

	float minute = local.tm_min + local.tm_sec / 60.0f;
	float hour = (local.tm_hour % 12) + minute / 60.0f;

	auto hand = [&](float angle, float length, float thick, unsigned int handColor)
	{
		rotated(angle);
		Renderer::drawRect(-thick / 2, -length, thick, length + thick * 2, handColor);
	};

	hand(hour * PI / 6, radius * 0.5f, std::max(2.0f, radius * 0.07f), color);
	hand(minute * PI / 30, radius * 0.75f, std::max(1.5f, radius * 0.05f), color);
	hand(local.tm_sec * PI / 30, radius * 0.85f, std::max(1.0f, radius * 0.02f), (color & 0xFFFFFF00) | 0x90);

	Renderer::setMatrix(trans);
	Renderer::drawRect(cx - radius * 0.04f, cy - radius * 0.04f, radius * 0.08f, radius * 0.08f, color);
}

// What the tile of the running game or app shows: the picture covers it, cropped (with a light fade to
// dark above and below when it has words); up on the left what it is, down on the left the name (it moves
// when it does not fit)
void HomeView::renderRunning(const Transform4x4f& tileTrans, TileView& view, float x, float y, float w, float h, unsigned int textColor, bool labels, float radius)
{
	float cell = cellSize();
	float inset = cell * 0.03f;
	float edge = cell * 0.06f;
	bool picture = view.cover && !view.initial && view.icon->hasImage();

	// over a picture, white (the edges are darkened); else the color of the tile's text
	const unsigned int ink = picture ? 0xFFFFFFFF : textColor;

	if (picture)
	{
		float x0 = inset, y0 = inset, iw = w - 2 * inset, ih = h - 2 * inset;

		// the picture and the shading of its edges stay inside the rounded tile
		Renderer::setMatrix(tileTrans);
		std::vector<Renderer::Vertex> shape = Renderer::createRoundRect(x0, y0, iw, ih, radius);
		Renderer::setStencil(shape.data(), shape.size());

		view.icon->render(tileTrans);

		float fade = std::min(w, h) * 0.12f;
		const unsigned int dark = 0x00000060, none = 0x00000000;

		// only the tile that has words over its picture is shaded (above and below, where they are): the
		// cursor already marks the edges of the others
		if (labels)
		{
			Renderer::setMatrix(tileTrans);
			Renderer::drawRect(x0, y0, iw, fade, dark, none, true);
			Renderer::drawRect(x0, y0 + ih - fade, iw, fade, none, dark, true);
		}

		Renderer::disableStencil();
	}
	else if (view.initial)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(view.initial->getPosition().x(), view.initial->getPosition().y(), view.initial->getSize().x(), view.initial->getSize().y(), faint(0x18), radius);
		view.initial->setColor(ink);
		view.initial->render(tileTrans);
	}
	else if (!labels && view.icon->hasImage())
	{
		// the icon of a shortcut fills the tile: a whole square (as the ones of SteamGridDB) follows its corners
		float x0 = inset, y0 = inset, iw = w - 2 * inset, ih = h - 2 * inset;
		Renderer::setMatrix(tileTrans);
		std::vector<Renderer::Vertex> shape = Renderer::createRoundRect(x0, y0, iw, ih, radius);
		Renderer::setStencil(shape.data(), shape.size());
		view.icon->render(tileTrans);
		Renderer::disableStencil();
	}
	else
		view.icon->render(tileTrans);

	// the light and shade of the tile go over what it shows (a picture, an icon), never under it, and under the words
	drawVolume(mWindow, tileTrans, inset, inset, w - 2 * inset, h - 2 * inset, radius);

	if (!labels)
		return;

	// what it is: only as wide as the tile
	view.small->setColor(ink);
	Renderer::pushClipRect(Renderer::Rect((int)(tileTrans.translation().x() + inset + edge), (int)tileTrans.translation().y(), (int)std::max(1.0f, w - 2 * (inset + edge)), (int)h));
	view.small->render(tileTrans);
	Renderer::popClipRect();

	// the name: still if it fits; if not, it waits, moves until its end is seen, waits and starts again
	float availW = w - 2 * (inset + edge);
	float textW = view.label->getSize().x() - 4;
	float titleH = view.label->getSize().y();
	float titleY = h - inset - edge * 0.6f - titleH;
	float offset = 0;

	if (textW > availW)
	{
		const float pause = 1500.0f;
		float distance = textW - availW + edge;
		float speed = std::max(30.0f, cell * 0.5f) / 1000.0f; // px per ms
		float travel = distance / speed;
		float t = std::fmod(mMarqueeMs, pause + travel + pause);
		offset = t <= pause ? 0 : std::min(distance, (t - pause) * speed);
	}

	view.label->setPosition(inset + edge - offset, titleY);
	view.label->setColor(ink);

	Renderer::pushClipRect(Renderer::Rect((int)(tileTrans.translation().x() + inset + edge), (int)(tileTrans.translation().y() + titleY), (int)availW, (int)titleH));
	view.label->render(tileTrans);
	Renderer::popClipRect();
}

// The background of a tile that is not a shortcut: the one it was given from the palette, or its own
bool tileIsClear(const HomeLayout::Tile& tile)
{
	return tile.kind != HomeLayout::Kind::Shortcut && tile.color == "transparent";
}

unsigned int tileColor(const HomeLayout::Tile& tile)
{
	if (tileIsClear(tile))
		return 0;

	if (tile.kind != HomeLayout::Kind::Shortcut && !tile.color.empty())
		if (const ImagoColor* chosen = imagoColor(tile.color))
			return chosen->dark;

	return widgetColor(tile.kind);
}

// The solid color of each widget, taken from the color sets of imago (deep blue, GameCube purple, pink, aqua green)
unsigned int widgetColor(HomeLayout::Kind kind)
{
	switch (kind)
	{
	case HomeLayout::Kind::NowPlaying: return 0x0C3C9AFF;
	case HomeLayout::Kind::DigitalClock:
	case HomeLayout::Kind::AnalogClock: return 0x4B36A8FF;
	case HomeLayout::Kind::Date: return 0xB0346FFF;
	case HomeLayout::Kind::Continue: return 0x0A8F82FF;
	case HomeLayout::Kind::AndroidWidget: return 0x2A2F3AFF;
	default: return 0;
	}
}

void HomeView::renderTile(const Transform4x4f& trans, int index, float x, float y, float w, float h, float scaleX, float scaleY)
{
	auto theme = ThemeData::getMenuTheme();
	const HomeLayout::Tile& tile = mTiles[index];
	TileView& view = mTileViews[index];
	bool selected = index == mTileSelected;
	float inset = cellSize() * 0.03f;
	float radius = uiRadius(); // the corners: a little rounded

	Transform4x4f tileTrans = trans;
	tileTrans.translate(Vector3f(x, y, 0));
	if (scaleX != 1.0f || scaleY != 1.0f)
		tileTrans.scale(Vector3f(scaleX, scaleY, 1.0f));
	Renderer::setMatrix(tileTrans);

	bool marked = selected && !mDockFocus;
	// the widgets are solid colors, from the sets of the imago theme; the shortcuts are a faint panel
	const unsigned int widget = tileColor(tile);
	// (a clear widget has no fill: only its volume is seen, over the wallpaper)
	if (!tileIsClear(tile))
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, widget != 0 ? widget : faint(lightScheme() ? 0x1C : 0x14), radius);

	// (the tiles that show a picture have it over what they show: see renderRunning)
	const bool showsRunning = (tile.kind == HomeLayout::Kind::NowPlaying && GameSession::isActive() && view.small) ||
		((tile.kind == HomeLayout::Kind::Shortcut || tile.kind == HomeLayout::Kind::Continue) && view.small && view.label && view.icon);
	if (!showsRunning)
		drawVolume(mWindow, tileTrans, inset, inset, w - 2 * inset, h - 2 * inset, radius);

	// (the text and the glyphs of a widget are white or black, never in between: whichever reads better over its color;
	// over a clear one, whichever reads better over the scheme of the wallpaper)
	unsigned int textColor = theme->Text.color;
	if (widget != 0)
	{
		const float luma = 0.299f * ((widget >> 24) & 0xFF) + 0.587f * ((widget >> 16) & 0xFF) + 0.114f * ((widget >> 8) & 0xFF);
		textColor = luma > 150.0f ? 0x000000FF : 0xFFFFFFFF;
	}
	else if (tileIsClear(tile))
		textColor = lightScheme() ? 0x000000FF : 0xFFFFFFFF;

	switch (tile.kind)
	{
	case HomeLayout::Kind::NowPlaying:
		// (the views are built for what was running at the time: a game that starts or ends between the
		// building and this has the tile drawn as it was built, until it is built again)
		if (GameSession::isActive() && view.small)
		{
			renderRunning(tileTrans, view, x, y, w, h, textColor, true, radius);
			break;
		}
		// nothing running: as a shortcut
		view.icon->render(tileTrans);
		view.label->setColor(textColor);
		view.label->render(tileTrans);
		break;

	case HomeLayout::Kind::Shortcut:
	case HomeLayout::Kind::Continue:
		// as the tile of what is running, but without words: they are at the foot of the screen
		if (view.small && view.label && view.icon)
			renderRunning(tileTrans, view, x, y, w, h, textColor, false, radius);
		else if (view.icon && view.label)
		{
			// (nothing played yet)
			view.icon->render(tileTrans);
			view.label->setColor(textColor);
			view.label->render(tileTrans);
		}
		break;

	case HomeLayout::Kind::AnalogClock:
		renderAnalogClock(tileTrans, w / 2, h / 2, std::min(w, h) * 0.38f, textColor);
		break;

	case HomeLayout::Kind::AndroidWidget:
		// (the picture of the widget, made by Android: see updateWidgets)
		if (view.icon)
			view.icon->render(tileTrans);
		break;

	default:
		if (view.big && view.small)
		{
			view.big->setColor(textColor);
			view.small->setColor(textColor);
			view.big->render(tileTrans);
			view.small->render(tileTrans);
		}
		break;
	}

	// while a tile is being moved or resized, the others step back
	const bool editing = mTileMode != TileMode::None;
	if (editing && !selected)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, 0x00000068, radius);
	}

	// the cursor: an outline, in the color of the text, over the tile; while editing every tile is outlined, faintly
	if (marked || editing)
	{
		bool strong = marked || (editing && selected);
		Renderer::setMatrix(tileTrans);
		drawOutline(inset, inset, w - 2 * inset, h - 2 * inset, strong ? theme->Text.color : faint(0x60), uiLine(), radius);
	}

	// a tile that was just chosen (touched) lights up and fades
	if (selected && editing && mSelectFlash > 0.0f)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, withAlpha(0xFFFFFFFF, (unsigned int)(mSelectFlash * 0x60)), radius);
	}
}

void HomeView::renderDashboard(const Transform4x4f& trans)
{
	Renderer::Rect view = viewport();
	float cell = cellSize();
	const float scroll = mShownScroll;

	// the tiles are shown over the whole width of the screen: they begin at the margin and glide under the edges. The
	// outline of the cursor is drawn outside of the tile, so the top and the bottom have room for it
	const int room = (int)std::ceil(std::max(10.0f, cell * 0.08f));
	Renderer::pushClipRect(Renderer::Rect((int)trans.translation().x(), view.y + (int)trans.translation().y() - room, (int)mSize.x(), view.h + 2 * room));

	// the tile that is lifted or dragged is drawn last, over the others
	const int floating = mDragTile >= 0 ? mDragTile : mLiftTile;

	for (int i = 0; i < (int)mTiles.size() && i < (int)mCells.size() && i < (int)mTileViews.size(); i++)
	{
		const HomeLayout::Cell& place = mCells[i];

		// where it is now, on its way to its place, and how much of its size it has (it is drawn whole, scaled)
		const TileAnim shown = i < (int)mTileAnim.size() ? mTileAnim[i] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
		float x = view.x + shown.col * cell - scroll;
		float y = view.y + shown.row * cell;
		float w = place.w * cell, h = place.h * cell;
		float scaleX = place.w > 0 ? shown.w / place.w : 1.0f, scaleY = place.h > 0 ? shown.h / place.h : 1.0f;

		if (x + w * std::max(1.0f, scaleX) < 0.0f || x > mSize.x())
			continue;

		if (i == floating)
		{
			// the place it would take if it were dropped
			if (mDragTile >= 0)
			{
				Transform4x4f slotTrans = trans;
				slotTrans.translate(Vector3f(x, y, 0));
				Renderer::setMatrix(slotTrans);
				const float inset = cell * 0.03f;
				drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, faint(lightScheme() ? 0x18 : 0x20), uiRadius());
			}
			continue;
		}

		renderTile(trans, i, x, y, w, h, scaleX, scaleY);
	}

	if (floating >= 0 && floating < (int)mTiles.size() && floating < (int)mCells.size() && floating < (int)mTileViews.size())
	{
		const HomeLayout::Cell& place = mCells[floating];
		const TileAnim shown = floating < (int)mTileAnim.size() ? mTileAnim[floating] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
		const float w = place.w * cell, h = place.h * cell;
		const float lift = 1.05f;
		float x = mDragTile >= 0 ? mDragX - mDragOffX : view.x + shown.col * cell - scroll;
		float y = mDragTile >= 0 ? mDragY - mDragOffY : view.y + shown.row * cell;

		// (it grows around its center)
		x -= w * (lift - 1.0f) / 2.0f;
		y -= h * (lift - 1.0f) / 2.0f;

		Renderer::setMatrix(trans);
		drawShadow(x, y, w * lift, h * lift, uiRadius(), cell * 0.25f, 0.35f);
		renderTile(trans, floating, x, y, w, h, lift, lift);
	}

	renderEditing(trans);

	// the cursor on an empty cell: the same outline as on a tile, over a faint cell
	if (mTileSelected < 0 && !mDockFocus)
	{
		auto theme = ThemeData::getMenuTheme();
		float inset = cell * 0.03f;
		float x = view.x + mCursorCol * cell - scroll;
		float y = view.y + mCursorRow * cell;

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);
		drawPanel(inset, inset, cell - 2 * inset, cell - 2 * inset, faint(lightScheme() ? 0x0C : 0x0A), uiRadius());
		drawOutline(inset, inset, cell - 2 * inset, cell - 2 * inset, theme->Text.color, uiLine(), uiRadius());
	}

	Renderer::popClipRect();

	if (mTiles.empty())
	{
		mEmpty->setText(_("NO TILES: PRESS SELECT TO ADD SOME"));
		mEmpty->render(trans);
	}
}

// What is drawn over the tiles while they are edited: the handles of the selected one, and the button +
void HomeView::renderEditing(const Transform4x4f& trans)
{
	if (mTileMode != TileMode::Edit)
		return;

	auto theme = ThemeData::getMenuTheme();
	const float cell = cellSize();
	const Renderer::Rect view = viewport();

	if (mTileSelected >= 0 && mTileSelected < (int)mCells.size() && mDragTile < 0 && !mPadGrab)
	{
		const HomeLayout::Cell& place = mCells[mTileSelected];
		const TileAnim shown = mTileSelected < (int)mTileAnim.size() ? mTileAnim[mTileSelected] : TileAnim{ (float)place.col, (float)place.row, (float)place.w, (float)place.h };
		const float inset = cell * 0.03f;
		const float left = view.x + shown.col * cell - mShownScroll + inset, top = view.y + shown.row * cell + inset;
		const float right = view.x + (shown.col + shown.w) * cell - mShownScroll - inset, bottom = view.y + (shown.row + shown.h) * cell - inset;
		const float centers[4][2] = { { left, (top + bottom) / 2 }, { right, (top + bottom) / 2 }, { (left + right) / 2, top }, { (left + right) / 2, bottom } };
		const float radius = std::max(11.0f, cell * 0.095f);
		const unsigned int accent = menuSelectionColor();

		Renderer::setMatrix(trans);
		for (int i = 0; i < 4; i++)
		{
			// under the mouse a handle grows a little; pulled, it grows more, changes color and has a halo
			const bool pulled = i == mHandle || i == mPadHandle;
			const float r = pulled ? radius * 1.45f : i == mHandleHover ? radius * 1.2f : radius;

			if (pulled)
				drawPanel(centers[i][0] - r * 1.7f, centers[i][1] - r * 1.7f, 3.4f * r, 3.4f * r, withAlpha(accent, 0x50), r * 1.7f);

			drawPanel(centers[i][0] - r - 3, centers[i][1] - r - 3, 2 * (r + 3), 2 * (r + 3), 0x000000B0, r + 3);
			drawPanel(centers[i][0] - r, centers[i][1] - r, 2 * r, 2 * r, pulled ? accent : theme->Text.color, r);
		}
	}

	// the button +: the list of widgets that can be added
	const Renderer::Rect plus = plusRect();
	const float margin = plus.w * 0.12f;
	const float arm = plus.w * 0.3f, thick = std::max(2.0f, plus.w * 0.08f);
	const float cx = plus.x + plus.w / 2.0f, cy = plus.y + plus.h / 2.0f;
	Renderer::setMatrix(trans);
	drawPanel(plus.x + margin, plus.y + margin, plus.w - 2 * margin, plus.h - 2 * margin, withAlpha(theme->Text.color, 0x30), (plus.w - 2 * margin) / 2.0f);
	Renderer::drawRect(cx - arm, cy - thick / 2.0f, 2 * arm, thick, theme->Text.color);
	Renderer::drawRect(cx - thick / 2.0f, cy - arm, thick, 2 * arm, theme->Text.color);

	mEditHint->setColor(withAlpha(theme->Text.color, 0xB0));
	mEditHint->render(trans);
}

void HomeView::render(const Transform4x4f& parentTrans)
{
	stepSlides();

	Transform4x4f trans = parentTrans * getTransform();
	Renderer::setMatrix(trans);
	Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), 0x101010FF);

	// the wallpaper chosen for Home (by default, a composition of the colors of the menu)
	mWallpaper->render(trans);
	Renderer::setMatrix(trans);
	drawEdgeFades(mSize.x(), mSize.y());

	renderDashboard(trans);
	renderScrollbar(trans);
	renderTrash(trans);
	if (mDockSlide < 1.0f)
	{
		const float s = 1.0f - mDockSlide;
		Transform4x4f down = trans;
		down.translate(Vector3f(0.0f, (1.0f - s * s * (3.0f - 2.0f * s)) * dockTravel(), 0.0f));
		renderDock(down);
	}
	renderPalette(trans);
	renderInfo(trans);
}

// While the tiles are edited: the left of the screen fades to black (whatever the theme) with a bin, where a tile is dragged to remove it
void HomeView::renderTrash(const Transform4x4f& trans)
{
	if (mTileMode != TileMode::Edit || mColorMode)
		return;

	const float cell = cellSize();
	const float edge = trashEdge();
	const float reach = edge + cell * 0.9f;
	const float strongest = mDragOverTrash ? 0.92f : mDragTile >= 0 ? 0.8f : 0.62f;

	// a soft ramp that eases out (like the ones at the top and the bottom of the screen): columns of vertices, black, that go from
	// the most opaque at the edge of the screen to nothing
	const int steps = 12;
	std::vector<Renderer::Vertex> strip;
	strip.reserve(2 * (steps + 1));
	for (int i = 0; i <= steps; i++)
	{
		const float t = (float)i / steps;
		const unsigned int c = Renderer::convertColor((unsigned int)(strongest * (1.0f - t) * (1.0f - t) * 255.0f));
		strip.push_back(Renderer::Vertex(Vector2f(t * reach, 0.0f), Vector2f(0, 0), c));
		strip.push_back(Renderer::Vertex(Vector2f(t * reach, mSize.y()), Vector2f(0, 0), c));
	}

	Renderer::setMatrix(trans);
	Renderer::bindTexture(0);
	Renderer::drawTriangleStrips(strip.data(), (unsigned int)strip.size());

	if (!mTrashIcon)
	{
		mTrashIcon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		mTrashIcon->setOrigin(0.5f, 0.5f);
		mTrashIcon->setImage(":/dock/trash.svg");
	}

	const float side = cell * (mDragOverTrash ? 0.5f : 0.4f);
	mTrashIcon->setResize(side, side);
	mTrashIcon->setPosition(std::max(side * 0.7f, edge * 0.5f), mSize.y() / 2);
	mTrashIcon->setColorShift(mDragOverTrash ? 0xFF5A4FFF : 0xFFFFFFE0);
	mTrashIcon->render(trans);
}

// The color of each circle of the dock, from the same sets as the widgets (deep blue, aqua green, pink, GameCube purple; the settings in orange and the power in red)
static unsigned int dockIconColor(int dock)
{
	static const unsigned int colors[] = { 0x0C3C9AFF, 0x0A8F82FF, 0xB0346FFF, 0x4B36A8FF, 0xE07A10FF, 0xC62828FF };
	return colors[dock % 6];
}

void HomeView::renderDock(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect dock = dockRect();
	float cell = (float)dock.w / DOCK_COUNT;

	// the icons float over the wallpaper, each in a circle of its own with a soft shadow (all of it pictures with smooth edges)
	const float diameter = dock.h * 0.92f;

	// how dark a shadow is under a light scheme, and the pulse of the ring (the same as the other cursors)
	const float shadowFactor = lightScheme() ? 0.4f : 1.0f;
	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const float keep = 1.0f - 0.38f * (0.5f + 0.5f * (float)std::sin(seconds * 2.0 * M_PI / 1.1));
	const unsigned int shade = (unsigned int)(255.0f * keep);

	for (int i = 0; i < DOCK_COUNT; i++)
	{
		// a press on an icon shows the cursor of the keyboard and the pad, as if it was chosen with them
		bool selected = (mDockFocus && i == mDock) || i == mDockPressed;
		const float light = mDockLight[i];

		// the one under the cursor rises a little
		const bool raised = selected;
		float cx = dock.x + (i + 0.5f) * cell;
		float cy = dock.y + dock.h / 2.0f - (raised ? dock.h * 0.04f : 0.0f);
		(void) diameter;

		const int variant = raised ? 1 : 0;
		const unsigned int fade = (unsigned int)(255.0f * std::min(1.0f, (selected ? 1.5f : 1.0f) * shadowFactor * 0.12f));

		mDockShadow[variant]->setPosition(cx, cy);
		mDockShadow[variant]->setColorShift(0xFFFFFF00 | fade);
		mDockShadow[variant]->render(trans);

		// the circle is lighter under the mouse, and more when it is pressed
		unsigned int tint = dockIconColor(i);
		for (int shift = 24; shift >= 8; shift -= 8)
		{
			const float channel = (float)((tint >> shift) & 0xFF);
			tint = (tint & ~(0xFFu << shift)) | ((unsigned int)(channel + (255.0f - channel) * 0.4f * light) << shift);
		}

		mDockDisc[variant]->setPosition(cx, cy);
		mDockDisc[variant]->setColorShift(tint);
		mDockDisc[variant]->render(trans);

		// light and shade over the circle
		{
			const float d = (float)std::round(variant == 1 ? diameter * 1.1f : diameter);
			drawVolume(mWindow, trans, cx - d / 2, cy - d / 2, d, d, d / 2);
		}

		// the outline every cursor has
		if (selected)
		{
			mDockRing->setPosition(cx, cy);
			mDockRing->setColorShift((shade << 24) | (shade << 16) | (shade << 8) | 0xFF);
			mDockRing->render(trans);
		}

		mDockIcon[i]->setPosition(cx, cy);
		mDockIcon[i]->setColorShift(0xFFFFFFFF);
		mDockIcon[i]->render(trans);
	}
}

