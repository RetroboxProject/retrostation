#include "views/HomeViewShared.h"

// ---------------------------------------------------------------------------------------------
// the colors of a widget

// The strip of a widget has its own color, then none (clear: only the volume over the wallpaper) and then the palette; the one of
// the wallpaper has the color of the menu and then the palette (and the check)
static const int WALLPAPER_EXTRA = 1;
static const int TILE_EXTRA = 2;
static const char* const CLEAR_COLOR = "transparent";

// Only a widget has a color to choose (not the shortcut of a game or an app), while the tiles are edited
bool HomeView::paletteAvailable() const
{
	return mColorMode || mTileMode == TileMode::Edit && mTileSelected >= 0 && mTileSelected < (int)mTiles.size() && mTiles[mTileSelected].kind != HomeLayout::Kind::Shortcut;
}

float HomeView::dockTravel() const
{
	return mSize.y() - (float)dockRect().y + 4.0f;
}

// Where the squircle of a color is: a row where the dock is (smaller if the screen is narrow)
// The squircles of the strip: the own color, the ones of the palette and, for the background, the check that keeps the choice
int HomeView::swatchTotal() const
{
	int count = 0;
	imagoColors(count);
	return count + (mColorMode ? WALLPAPER_EXTRA + 1 : TILE_EXTRA);
}

Renderer::Rect HomeView::swatchRect(int index) const
{
	const int count = swatchTotal();

	const Renderer::Rect dock = dockRect();
	const float size = std::min((float)dock.h * 0.92f, mSize.x() * 0.94f / (count * 1.18f));
	const float gap = size * 0.18f;
	const float total = count * size + (count - 1) * gap;
	const float x = (mSize.x() - total) / 2.0f + index * (size + gap);
	return Renderer::Rect((int)x, (int)(dock.y + (dock.h - size) / 2.0f), (int)size, (int)size);
}

int HomeView::swatchAt(int x, int y) const
{
	if (!paletteAvailable() || mPaletteSlide < 1.0f)
		return -1;

	for (int i = 0; i < swatchTotal(); i++)
	{
		const Renderer::Rect r = swatchRect(i);
		const int pad = (int)(r.w * 0.09f); // (the gap is part of the target)
		if (x >= r.x - pad && x < r.x + r.w + pad && y >= r.y - pad && y < r.y + r.h + pad)
			return i;
	}

	return -1;
}

// The place of the color of the selected tile in the palette: 0 is its own
int HomeView::tileColorIndex() const
{
	if (!paletteAvailable() || mTiles[mTileSelected].color.empty())
		return 0;

	if (mTiles[mTileSelected].color == CLEAR_COLOR)
		return 1;

	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	for (int i = 0; i < count; i++)
		if (mTiles[mTileSelected].color == colors[i].id)
			return i + TILE_EXTRA;

	return 0;
}

// The place in the strip of the color of the background (0 is the one of the menu)
static int wallpaperColorIndex()
{
	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	const std::string id = Settings::getInstance()->getString("WallpaperColor");
	for (int i = 0; i < count; i++)
		if (id == colors[i].id)
			return i + WALLPAPER_EXTRA;

	return 0;
}

int HomeView::currentColorIndex() const
{
	return mColorMode ? wallpaperColorIndex() : tileColorIndex();
}

void HomeView::setTileColor(int index)
{
	if (!paletteAvailable())
		return;

	int count = 0;
	const ImagoColor* colors = imagoColors(count);

	if (mColorMode)
	{
		// the check is the last one
		if (index == count + WALLPAPER_EXTRA)
		{
			endColorMode(true);
			return;
		}

		if (index < 0 || index > count + WALLPAPER_EXTRA)
			return;

		const std::string id = index < WALLPAPER_EXTRA ? "menu" : colors[index - WALLPAPER_EXTRA].id;
		Settings::getInstance()->setString("WallpaperColor", id);
		mWallpaper->setColorId(id);
		Sound::navigation(Sound::Nav::Scroll);
		return;
	}

	if (index < 0 || index >= count + TILE_EXTRA)
		return;

	mTiles[mTileSelected].color = index == 0 ? "" : index == 1 ? CLEAR_COLOR : colors[index - TILE_EXTRA].id;
	mSelectFlash = 1.0f;
	saveTiles();
	Sound::navigation(Sound::Nav::Scroll);
}

// The next (or the previous) color, from the pad
void HomeView::cycleTileColor(int step)
{
	int count = 0;
	imagoColors(count);
	count += mColorMode ? WALLPAPER_EXTRA : TILE_EXTRA;
	setTileColor((currentColorIndex() + step + count) % count);
}

void HomeView::renderPalette(const Transform4x4f& trans)
{
	if (mPaletteSlide <= 0.0f)
		return;

	const float s = mPaletteSlide;
	Transform4x4f up = trans;
	up.translate(Vector3f(0.0f, (1.0f - s * s * (3.0f - 2.0f * s)) * dockTravel(), 0.0f));
	Renderer::setMatrix(up);

	auto theme = ThemeData::getMenuTheme();
	int count = 0;
	const ImagoColor* colors = imagoColors(count);
	const int chosen = mColorMode ? wallpaperColorIndex() : mTileSelected >= 0 && mTileSelected < (int)mTiles.size() ? tileColorIndex() : -1;
	const HomeLayout::Kind kind = mTileSelected >= 0 && mTileSelected < (int)mTiles.size() ? mTiles[mTileSelected].kind : HomeLayout::Kind::DigitalClock;

	const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const float keep = 1.0f - 0.38f * (0.5f + 0.5f * (float)std::sin(seconds * 2.0 * M_PI / 1.1));

	for (int i = 0; i < swatchTotal(); i++)
	{
		Renderer::Rect r = swatchRect(i);
		const bool on = i == chosen;
		const float grow = on ? r.w * 0.06f : 0.0f;
		const float x = r.x - grow, y = r.y - grow, w = r.w + 2 * grow, h = r.h + 2 * grow;
		const float radius = w * 0.34f; // (a squircle: very round corners)
		const int extra = mColorMode ? WALLPAPER_EXTRA : TILE_EXTRA;
		const bool check = mColorMode && i == count + WALLPAPER_EXTRA;
		const bool clear = !mColorMode && i == 1; // (none: a glass that shows the wallpaper)
		unsigned int color = i < extra ? (mColorMode ? (menuPanelColor() | 0xFF) : clear ? 0xFFFFFF38 : (widgetColor(kind) != 0 ? widgetColor(kind) : 0x2A2F3AFF)) : check ? menuSelectionColor() : colors[i - extra].dark;

		// (the background goes from the light stop of its color to the dark one: the squircle shows the middle)
		if (mColorMode && !check && i >= extra)
		{
			const ImagoColor& c = colors[i - extra];
			unsigned int mixed = 0;
			for (int shift = 24; shift >= 8; shift -= 8)
				mixed |= ((((c.light >> shift) & 0xFF) + ((c.dark >> shift) & 0xFF)) / 2) << shift;
			color = mixed | 0xFF;
		}

		Renderer::setMatrix(up);
		drawShadow(x, y, w, h, radius, w * 0.22f, 0.35f);
		drawPanel(x, y, w, h, clear ? 0xEEEEEEFF : color, radius);

		// the clear one: the checkerboard that means "nothing" (inside the corners, so that it does not poke out of them)
		if (clear)
		{
			const int cells = 4;
			const float inner = w * 0.72f, cell = inner / cells;
			const float ox = x + (w - inner) / 2, oy = y + (h - inner) / 2;
			const unsigned int grey = Renderer::convertColor(0xB8B8B8FF);
			Renderer::bindTexture(0);
			for (int row = 0; row < cells; row++)
				for (int col = 0; col < cells; col++)
					if ((row + col) % 2 == 1)
					{
						const float cx = ox + col * cell, cy = oy + row * cell;
						Renderer::Vertex quad[4] = {
							Renderer::Vertex(Vector2f(cx, cy), Vector2f(0, 0), grey), Renderer::Vertex(Vector2f(cx, cy + cell), Vector2f(0, 0), grey),
							Renderer::Vertex(Vector2f(cx + cell, cy), Vector2f(0, 0), grey), Renderer::Vertex(Vector2f(cx + cell, cy + cell), Vector2f(0, 0), grey) };
						Renderer::drawTriangleStrips(quad, 4);
					}
		}

		drawVolume(mWindow, up, x, y, w, h, radius);

		// the one that is chosen has the outline of every cursor, which pulses
		if (on)
		{
			const unsigned int shade = (unsigned int)(255.0f * keep);
			drawOutline(x - 3, y - 3, w + 6, h + 6, (shade << 24) | (shade << 16) | (shade << 8) | 0xFF, uiLine(), radius + 3);
		}

		// the check: two strokes
		if (check)
		{
			const auto stroke = [&](float x1, float y1, float x2, float y2)
			{
				const float t = std::max(3.0f, w * 0.07f);
				float dx = x2 - x1, dy = y2 - y1;
				const float len = std::sqrt(dx * dx + dy * dy);
				const float nx = -dy / len * t / 2, ny = dx / len * t / 2;
				const unsigned int c = Renderer::convertColor(0xFFFFFFFF);
				Renderer::Vertex quad[4] = {
					Renderer::Vertex(Vector2f(x1 + nx, y1 + ny), Vector2f(0, 0), c), Renderer::Vertex(Vector2f(x1 - nx, y1 - ny), Vector2f(0, 0), c),
					Renderer::Vertex(Vector2f(x2 + nx, y2 + ny), Vector2f(0, 0), c), Renderer::Vertex(Vector2f(x2 - nx, y2 - ny), Vector2f(0, 0), c) };
				Renderer::bindTexture(0);
				Renderer::drawTriangleStrips(quad, 4);
			};
			stroke(x + w * 0.27f, y + h * 0.53f, x + w * 0.44f, y + h * 0.70f);
			stroke(x + w * 0.44f, y + h * 0.70f, x + w * 0.74f, y + h * 0.32f);
		}

		// the own color is marked with a dot: it is what the widget has when it is not given one
		if (i == 0)
			drawPanel(x + w * 0.4f, y + h * 0.4f, w * 0.2f, h * 0.2f, 0xFFFFFFC0, w * 0.1f);
	}
	(void) theme;
}

void HomeView::beginColorMode()
{
	if (mTileMode == TileMode::Edit)
		endEdit();

	mColorBackup = Settings::getInstance()->getString("WallpaperColor");
	mColorMode = true;
	mColorPressed = false;
	mDockFocus = false;
	ViewController::get()->updateHelpPrompts();
}

void HomeView::endColorMode(bool accept)
{
	if (!mColorMode)
		return;

	mColorMode = false;
	if (accept)
		Settings::getInstance()->saveFile();
	else
	{
		Settings::getInstance()->setString("WallpaperColor", mColorBackup);
		mWallpaper->setColorId(mColorBackup);
	}

	ViewController::get()->updateHelpPrompts();
}

// A touch while the color is chosen: a color or the check, and anywhere else puts the color back
void HomeView::colorTap(int x, int y)
{
	if (mPaletteSlide < 1.0f)
		return;

	const int swatch = swatchAt(x, y);
	if (swatch >= 0)
		setTileColor(swatch);
	else
		endColorMode(false);
}

