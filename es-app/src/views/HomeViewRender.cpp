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
	hand(local.tm_sec * PI / 30, radius * 0.85f, std::max(1.0f, radius * 0.02f), withAlpha(color, 0x90));

	Renderer::setMatrix(trans);
	Renderer::drawRect(cx - radius * 0.04f, cy - radius * 0.04f, radius * 0.08f, radius * 0.08f, color);
}

// What the tile of a game or an app shows: the picture covers it, cropped; up on the left, in a dark tag that is a part of
// the tile, what it is; at the bottom, if it has it, the name in a band like the tag (it moves when it does not fit)
void HomeView::renderRunning(const Transform4x4f& tileTrans, TileView& view, float x, float y, float w, float h, unsigned int textColor, bool name, float radius)
{
	float cell = cellSize();
	float inset = cell * 0.03f;
	float edge = cell * 0.06f;

	if (view.initial)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(view.initial->getPosition().x(), view.initial->getPosition().y(), view.initial->getSize().x(), view.initial->getSize().y(), faintText(0x18), radius);
		view.initial->setColor(textColor);
		view.initial->render(tileTrans);
	}
	else
		view.icon->render(tileTrans);

	const float titleH = view.label->getSize().y();
	const float titleY = h - inset - edge * 0.5f - titleH;
	if (view.mark || name)
	{
		Renderer::setMatrix(tileTrans);
		Renderer::enableRoundCornerStencil(inset, inset, w - 2 * inset, h - 2 * inset, radius); // (both are cut by the tile's corners)
		const unsigned int dark = withAlpha(Palette::NIGHT, 0xF0);
		if (name)
			Renderer::drawRect(inset, titleY - edge * 0.5f, w - 2 * inset, h - inset - titleY + edge * 0.5f, dark, dark);
		if (view.mark)
		{
			const GuiComponent* last = view.small ? (GuiComponent*)view.small.get() : view.mark.get();
			drawTag(inset, inset, last->getPosition().x() + last->getSize().x() + edge - inset, edge + last->getSize().y(), dark, radius);
		}
		Renderer::disableStencil();
	}

	// the edge of the tile goes over what it shows (a picture, an icon), never under it, and under the words
	Renderer::setMatrix(tileTrans); // (a picture leaves its own)
	drawEdge(inset, inset, w - 2 * inset, h - 2 * inset, radius);

	if (view.mark)
		view.mark->render(tileTrans);
	if (view.small)
		view.small->render(tileTrans);

	if (!name)
		return;

	// the name: still if it fits; if not, it waits, moves until its end is seen, waits and starts again
	float availW = w - 2 * (inset + edge);
	float textW = view.label->getSize().x() - 4;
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
	view.label->setColor(0xFFFFFFFF);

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

// The color of each widget while none is chosen for it: one of the palette, as those that can be chosen
unsigned int widgetColor(HomeLayout::Kind kind)
{
	const auto darkOf = [](const char* id) -> unsigned int
	{
		const ImagoColor* c = imagoColor(id);
		return c != nullptr ? c->dark : 0;
	};

	switch (kind)
	{
	case HomeLayout::Kind::RandomGame: return darkOf("vivid-orange");
	case HomeLayout::Kind::DigitalClock:
	case HomeLayout::Kind::AnalogClock: return darkOf("electric-violet");
	case HomeLayout::Kind::Date: return darkOf("neon-magenta");
	case HomeLayout::Kind::Continue: return darkOf("aquamarine");
	case HomeLayout::Kind::AndroidWidget: return darkOf("slate-gray");
	default: return 0;
	}
}

void HomeView::renderTile(const Transform4x4f& trans, const std::shared_ptr<ThemeData::ThemeMenu>& theme, int index, float x, float y, float w, float h, float scaleX, float scaleY)
{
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
	// (a clear widget has no fill: only its edge is seen, over the wallpaper)
	if (!tileIsClear(tile))
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, widget != 0 ? widget : faintText(lightScheme() ? 0x1C : 0x14), radius);

	// (the tiles that show a picture have it over what they show: see renderRunning)
	const bool showsRunning = !view.idle && (tile.kind == HomeLayout::Kind::RandomGame || tile.kind == HomeLayout::Kind::Shortcut || tile.kind == HomeLayout::Kind::Continue);
	if (!showsRunning)
		drawEdge(inset, inset, w - 2 * inset, h - 2 * inset, radius);

	// (the text and the glyphs of a widget are white or black, never in between: whichever reads better over its color;
	// over a clear one, whichever reads better over the wallpaper)
	unsigned int textColor = theme->Text.color;
	if (widget != 0)
		textColor = ThemeData::ThemeMenu::luminance(widget) > 0.588f ? 0x000000FF : 0xFFFFFFFF;
	else if (tileIsClear(tile))
		textColor = lightBackground() ? 0x000000FF : 0xFFFFFFFF;

	switch (tile.kind)
	{
	case HomeLayout::Kind::RandomGame:
	case HomeLayout::Kind::Shortcut:
	case HomeLayout::Kind::Continue:
		if (view.idle)
		{
			// the icon and what it says, in the same color
			view.icon->setColorShift(textColor);
			view.icon->render(tileTrans);
			view.label->setColor(textColor);
			view.label->render(tileTrans);
		}
		else // (only the random game has its name on the tile: the ones of the shortcuts are at the foot of the screen)
			renderRunning(tileTrans, view, x, y, w, h, textColor, tile.kind == HomeLayout::Kind::RandomGame, radius);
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
		drawOutline(inset, inset, w - 2 * inset, h - 2 * inset, strong ? cursorColor() : faintText(0x60), uiLine(), radius);
	}

	// a tile that was just chosen (touched) lights up and fades
	if (selected && editing && mSelectFlash > 0.0f)
	{
		Renderer::setMatrix(tileTrans);
		drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, withAlpha(0xFFFFFFFF, (unsigned int)(mSelectFlash * 0x60)), radius);
	}
}

void HomeView::renderDashboard(const Transform4x4f& trans, const std::shared_ptr<ThemeData::ThemeMenu>& theme)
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
				drawPanel(inset, inset, w - 2 * inset, h - 2 * inset, faintText(lightScheme() ? 0x18 : 0x20), uiRadius());
			}
			continue;
		}

		renderTile(trans, theme, i, x, y, w, h, scaleX, scaleY);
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

		// (it only grows)
		renderTile(trans, theme, floating, x, y, w, h, lift, lift);
	}

	renderEditing(trans, theme);

	// the cursor on an empty cell: the same outline as on a tile, over a faint cell
	if (mTileSelected < 0 && !mDockFocus)
	{
		float inset = cell * 0.03f;
		float x = view.x + mCursorCol * cell - scroll;
		float y = view.y + mCursorRow * cell;

		Transform4x4f cellTrans = trans;
		cellTrans.translate(Vector3f(x, y, 0));
		Renderer::setMatrix(cellTrans);
		drawPanel(inset, inset, cell - 2 * inset, cell - 2 * inset, faintText(lightScheme() ? 0x0C : 0x0A), uiRadius());
		drawOutline(inset, inset, cell - 2 * inset, cell - 2 * inset, cursorColor(), uiLine(), uiRadius());
	}

	Renderer::popClipRect();

	if (mTiles.empty())
		mEmpty->render(trans);
}

// What is drawn over the tiles while they are edited: the handles of the selected one, and the button +
void HomeView::renderEditing(const Transform4x4f& trans, const std::shared_ptr<ThemeData::ThemeMenu>& theme)
{
	if (mTileMode != TileMode::Edit)
		return;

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
	applyStale();
	stepSlides();

	Transform4x4f trans = parentTrans * getTransform();

	// the wallpaper chosen for Home (by default, a composition of the colors of the menu)
	mWallpaper->render(trans);
	Renderer::setMatrix(trans);
	drawEdgeFades(mSize.x(), mSize.y(), lightBackground());

	const auto theme = ThemeData::getMenuTheme();
	renderDashboard(trans, theme);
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
	Renderer::Vertex strip[2 * (steps + 1)];
	for (int i = 0; i <= steps; i++)
	{
		const float t = (float)i / steps;
		const unsigned int c = Renderer::convertColor((unsigned int)(strongest * (1.0f - t) * (1.0f - t) * 255.0f));
		strip[i * 2] = Renderer::Vertex(Vector2f(t * reach, 0.0f), Vector2f(0, 0), c);
		strip[i * 2 + 1] = Renderer::Vertex(Vector2f(t * reach, mSize.y()), Vector2f(0, 0), c);
	}

	Renderer::setMatrix(trans);
	Renderer::bindTexture(0);
	Renderer::drawTriangleStrips(strip, (unsigned int)(2 * (steps + 1)));

	if (!mTrashIcon)
	{
		mTrashIcon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
		mTrashIcon->setOrigin(0.5f, 0.5f);
		mTrashIcon->setImage(":/icons/delete-bin-fill.svg");
	}

	const float side = cell * (mDragOverTrash ? 0.5f : 0.4f);
	mTrashIcon->setResize(side, side);
	mTrashIcon->setPosition(std::max(side * 0.7f, edge * 0.5f), mSize.y() / 2);
	mTrashIcon->setColorShift(mDragOverTrash ? 0xFF5A4FFF : 0xFFFFFFE0);
	mTrashIcon->render(trans);
}

// The colors of a button of the dock: the one of its circle and the one of its icon. Each has its own of the palette, in the same
// tone as the tiles, and DockStyle says where it goes ("circle-icon"; empty: "dark-color", or "light-color" in a light theme).
// The first one is the icon of what is open: yellow, the one the program already has (the star of the favorites, tools/colors.yml)
static std::pair<unsigned int, unsigned int> dockColors(int dock, const std::string& style)
{
	static const char* const colors[] = { "sun-yellow", "royal-blue", "spring-green", "neon-magenta", "electric-violet", "vivid-orange", "vivid-red" };
	const ImagoColor* color = imagoColor(colors[dock % 7]);
	const ImagoColor* gray = imagoColor("slate-gray");

	if (style == "light-color")
		return { Palette::DISC.light, color != nullptr ? color->ink(true) : Palette::DISC.dark };
	if (style == "light-gray")
		return { Palette::DISC.light, gray != nullptr ? gray->ink(true) : Palette::DISC.dark };
	if (style == "dark-white")
		return { Palette::DISC.dark, 0xFFFFFFFF };
	if (style == "dark-color")
		return { Palette::DISC.dark, color != nullptr ? color->ink(false) : 0xFFFFFFFF };

	return { color != nullptr ? color->dark : Palette::DISC.dark, 0xFFFFFFFF };
}

void HomeView::renderDock(const Transform4x4f& trans)
{
	auto theme = ThemeData::getMenuTheme();
	Renderer::Rect dock = dockRect();
	float cell = (float)dock.w / dockCount();

	// the icons float over the wallpaper, each in a circle of its own
	const float diameter = dock.h * 0.92f;

	// the pulse of the ring (the same as the other cursors)
	const unsigned int shade = (unsigned int)(255.0f * cursorPulse());

	std::string style = Settings::getInstance()->getString("DockStyle");
	if (style.empty())
		style = lightScheme() ? "light-color" : "dark-color";

	// (the icon of what is open leads the dock only while there is one: without it the others shift to its place)
	for (int i = firstDock(); i < DOCK_COUNT; i++)
	{
		// the one under the cursor grows and goes up a little
		const float t = mDockRise[i];
		const float rise = t * t * (3.0f - 2.0f * t);
		const float cx = dock.x + (dockSlot(i) + 0.5f) * cell;
		const float cy = dock.y + dock.h / 2.0f - rise * dock.h * 0.04f;

		// all the circle is drawn around its center, in one of its two sizes; on its way it is the big one, smaller
		const int variant = rise > 0.0f ? 1 : 0;
		const float d = (float)std::round(variant == 1 ? diameter * DOCK_LIFT : diameter);
		Transform4x4f circle = trans;
		circle.translate(Vector3f(cx, cy, 0.0f));
		if (variant == 1)
			circle.scale(1.0f - (1.0f - rise) * (1.0f - 1.0f / DOCK_LIFT));

		Renderer::setMatrix(circle);
		// the circle is lighter under the mouse (or darker, if it is a light one), and more when it is pressed
		const auto colors = dockColors(i, style);
		const unsigned int fill = colors.first == Palette::DISC.light ? Renderer::mixColors(colors.first, 0x000000FF, 0.2f * mDockLight[i]) : lighter(colors.first, 0.4f * mDockLight[i]);
		drawCard(-d / 2, -d / 2, d, d, fill, d / 2);

		// the outline every cursor has
		if (variant == 1)
		{
			mDockRing->setColorShift((shade << 24) | (shade << 16) | (shade << 8) | (unsigned int)(255.0f * rise));
			mDockRing->render(circle);
		}

		mDockIcon[i]->setPosition(cx, cy);
		mDockIcon[i]->setColorShift(colors.second);
		mDockIcon[i]->render(trans);
	}

	if (mDockHint >= firstDock() && mDockHintMs > DOCK_HINT_MS)
		renderDockHint(trans);
}

void HomeView::renderDockHint(const Transform4x4f& trans)
{
	const std::string names[DOCK_COUNT] = { _("NOW PLAYING"), _("APPS"), _("LIBRARY"),
#ifdef __ANDROID__
		_("GALLERY"), // (the one of the system)
#else
		_("SCREENSHOTS"),
#endif
		_("STATISTICS"), _("SETTINGS"), GuiMenu::offersPower() ? _("POWER MENU") : _("QUIT") };

	const auto theme = ThemeData::getMenuTheme();
	const auto font = mDockHintText->getFont();
	const Renderer::Rect dock = dockRect();
	const float opacity = std::min(1.0f, (float)(mDockHintMs - DOCK_HINT_MS) / 140.0f);
	const auto faded = [opacity](unsigned int color) { return (color & 0xFFFFFF00) | (unsigned int)(255.0f * opacity); };

	const float w = std::ceil(font->sizeText(names[mDockHint]).x()) + dock.h * 0.5f;
	const float h = std::round(dock.h * 0.56f);
	const float cx = dock.x + (dockSlot(mDockHint) + 0.5f) * dock.w / dockCount();
	const float x = std::round(std::max(0.0f, std::min(cx - w / 2, mSize.x() - w)));
	const float y = std::round(dock.y - dock.h * 0.28f - h);
	const unsigned int color = faded(theme->getPageColor());

	Renderer::setMatrix(trans);
	// (its edge is fainter than the one of the panels, and a color of its own, not see-through: the one of the tip is not over the fill)
	const unsigned int edge = faded(Renderer::mixColors(theme->getPageColor(), theme->Text.color, 0.12f));
	drawPanel(x, y, w, h, color, h * 0.3f);
	drawEdge(x, y, w, h, h * 0.3f, edge);

	// the tip twice: in the color of the edge a little lower, which is its edge, and then its fill, which also takes
	// away the edge of the bubble between the two
	const float tip = y + h - 2.0f * edgeLine();
	for (const auto& layer : { std::make_pair(tip + 1.4f * edgeLine(), edge), std::make_pair(tip, color) })
	{
		mDockHintTip->setPosition(cx, layer.first);
		mDockHintTip->setColorShift(layer.second);
		mDockHintTip->render(trans);
	}

	mDockHintText->setText(names[mDockHint]);
	mDockHintText->setColor(faded(theme->Group.color)); // (as the titles of the subsections of the menus)
	mDockHintText->setPosition(x, y);
	mDockHintText->setSize(w, h);
	mDockHintText->render(trans);
}

