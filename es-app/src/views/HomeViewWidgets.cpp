#include "views/HomeViewShared.h"

// ---------------------------------------------------------------------------------------------
// widgets of Android: the widget is made and kept by Android (see WidgetHost.kt); here only its picture is drawn

#ifdef __ANDROID__

// The widgets of the installed apps. The size of the tile is the one Android gives a widget by the minimum it asks for: a
// cell is 70 dp less 30 dp of margin, the way launchers do it
void HomeView::openAndroidWidgetPicker(GuiSettings* picker, GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("WIDGETS OF ANDROID"));

	const std::vector<AndroidBridge::WidgetProvider> providers = AndroidBridge::widgetProviders();
	for (const AndroidBridge::WidgetProvider& provider : providers)
	{
		auto cellsFor = [](int dp) { return std::max(1, std::min(HomeLayout::MAX_SIZE, (dp + 30 + 69) / 70)); };
		const int w = cellsFor(provider.minWidth);
		const int h = std::min(cellsFor(provider.minHeight), std::min(HomeLayout::MAX_SIZE, HomeLayout::ROWS));
		const std::string component = provider.component;

		s->addEntry(provider.label + "  " + std::to_string(w) + "x" + std::to_string(h), false, [this, s, picker, parent, component, w, h]
		{
			// (closing the picker destroys this very lambda: what it needs afterwards is copied first)
			HomeView* self = this;
			GuiSettings* first = picker;
			GuiSettings* under = parent;
			s->close();
			if (first != nullptr)
				first->close();
			if (under != nullptr)
				under->close();
			self->beginAndroidWidget(component, w, h);
		});
	}

	if (providers.empty())
		s->addEntry(_("NO WIDGETS"), false, [s] { s->close(); });

	mWindow->pushGui(s);
}

// Asks the system to add it (it may ask the user, and set it up): updateWidgets takes the answer
void HomeView::beginAndroidWidget(const std::string& provider, int w, int h)
{
	if (mWidgetAdding)
		return;

	mWidgetPending = HomeLayout::Tile();
	mWidgetPending.kind = HomeLayout::Kind::AndroidWidget;
	mWidgetPending.provider = provider;
	mWidgetPending.w = w;
	mWidgetPending.h = h;

	AndroidBridge::widgetAddReset();
	if (AndroidBridge::widgetAddStart(provider))
		mWidgetAdding = true;
	else
		mWindow->displayNotificationMessage(_("THE WIDGET CANNOT BE ADDED"));
}

namespace
{
	// The last picture of each widget (by its id): the views of the tiles are made again many times (the size of the screen, the
	// start, a tile that moves) and a new one has nothing to show until Android is asked
	struct Picture
	{
		int w = 0, h = 0, version = 0;
		std::shared_ptr<TextureResource> texture;
	};

	std::map<int, Picture> sPictures;

	const int FADE_MS = 200;
}

void HomeView::restoreWidgetPicture(int index)
{
	const auto found = sPictures.find(mTiles[index].widgetId);
	if (found == sPictures.end())
		return;

	const float cell = cellSize();
	const float inset = cell * 0.03f;
	const int w = std::max(1, (int)std::lround(mCells[index].w * cell - 2 * inset));
	const int h = std::max(1, (int)std::lround(mCells[index].h * cell - 2 * inset));
	const Picture& picture = found->second;
	if (picture.w != w || picture.h != h || !picture.texture)
		return; // (the tile has another size: the picture would be stretched)

	TileView& view = mTileViews[index];
	view.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
	view.icon->setOrigin(0.0f, 0.0f);
	view.icon->setPosition(inset, inset);
	view.icon->setResize((float)w, (float)h);
	view.icon->setImage(picture.texture);
	// (widgetW stays 0: the next time it is looked at Android is told the size, and it tells if the picture changed)
	view.widgetVersion = picture.version;
}

void HomeView::updateWidgets(int deltaTime)
{
	if (mWidgetAdding)
	{
		const int state = AndroidBridge::widgetAddState();
		if (state >= 2)
		{
			const int id = AndroidBridge::widgetAddResult();
			AndroidBridge::widgetAddReset();
			mWidgetAdding = false;

			if (state == 2 && id >= 0)
			{
				mWidgetPending.widgetId = id;
				addTile(mWidgetPending);
			}
			else
				mWindow->displayNotificationMessage(_("THE WIDGET WAS NOT ADDED"));
		}
	}

	// a picture that comes for the first time appears little by little
	for (int i = 0; i < (int)mTiles.size() && i < (int)mTileViews.size(); i++)
	{
		TileView& fading = mTileViews[i];
		if (mTiles[i].kind == HomeLayout::Kind::AndroidWidget && fading.icon && fading.widgetFade < FADE_MS)
		{
			fading.widgetFade += deltaTime;
			fading.icon->setOpacity((unsigned char)(255 * std::min(1.0f, (float)fading.widgetFade / FADE_MS)));
		}
	}

	// the pictures are looked at twenty times a second (it is only a number): Android tells that one changed with it, and
	// the ones that move (animations, a list that is scrolled) are made by it ten times a second
	mWidgetPollMs += deltaTime;
	if (mWidgetPollMs < 50)
		return;
	mWidgetPollMs = 0;

	// (the pictures of the widgets that were removed are not kept)
	if (!sPictures.empty())
	{
		int widgets = 0;
		for (const HomeLayout::Tile& tile : mTiles)
			if (tile.kind == HomeLayout::Kind::AndroidWidget)
				widgets++;

		if ((int)sPictures.size() > widgets)
			for (auto kept = sPictures.begin(); kept != sPictures.end();)
			{
				const int id = kept->first;
				const bool used = std::any_of(mTiles.begin(), mTiles.end(), [id](const HomeLayout::Tile& tile) { return tile.kind == HomeLayout::Kind::AndroidWidget && tile.widgetId == id; });
				kept = used ? std::next(kept) : sPictures.erase(kept);
			}
	}

	const float cell = cellSize();
	const float inset = cell * 0.03f;
	for (int i = 0; i < (int)mTiles.size() && i < (int)mTileViews.size() && i < (int)mCells.size(); i++)
	{
		if (mTiles[i].kind != HomeLayout::Kind::AndroidWidget)
			continue;

		TileView& view = mTileViews[i];
		const int w = std::max(1, (int)std::lround(mCells[i].w * cell - 2 * inset));
		const int h = std::max(1, (int)std::lround(mCells[i].h * cell - 2 * inset));

		const bool restored = view.icon && view.widgetW == 0; // (it has the picture of before: see restoreWidgetPicture)
		if (view.widgetW != w || view.widgetH != h)
		{
			if (!AndroidBridge::widgetShow(mTiles[i].widgetId, w, h))
				continue; // (it is not there any more: the tile stays empty until the user removes it)

			view.widgetW = w;
			view.widgetH = h;
			if (!restored)
				view.widgetVersion = 0;
		}

		const int version = AndroidBridge::widgetVersion(mTiles[i].widgetId);
		if (version == 0 || version == view.widgetVersion)
			continue;

		std::vector<unsigned char> rgba;
		if (!AndroidBridge::widgetPixels(mTiles[i].widgetId, w, h, rgba))
			continue;

		// (Android gives the colors multiplied by the alpha, and the renderer wants them apart)
		for (size_t p = 0; p + 3 < rgba.size(); p += 4)
		{
			const unsigned int alpha = rgba[p + 3];
			if (alpha > 0 && alpha < 255)
				for (int c = 0; c < 3; c++)
					rgba[p + c] = (unsigned char)std::min(255u, (rgba[p + c] * 255u + alpha / 2) / alpha);
		}

		// (and the rows of a bitmap of Android go from the top, the ones of the texture from the bottom)
		for (int row = 0; row < h / 2; row++)
			std::swap_ranges(rgba.begin() + (size_t)row * w * 4, rgba.begin() + (size_t)(row + 1) * w * 4, rgba.begin() + (size_t)(h - 1 - row) * w * 4);

		if (!view.widgetTexture)
			view.widgetTexture = TextureResource::get("", false, true);
		view.widgetTexture->initFromPixels(rgba.data(), w, h);

		if (!view.icon)
		{
			// (the first picture of this tile: it comes in little by little)
			view.icon = std::unique_ptr<ImageComponent>(new ImageComponent(mWindow));
			view.icon->setOpacity(0);
			view.widgetFade = 0;
		}
		view.icon->setOrigin(0.0f, 0.0f);
		view.icon->setPosition(inset, inset);
		view.icon->setResize((float)w, (float)h);
		view.icon->setImage(view.widgetTexture);
		view.widgetVersion = version;

		Picture& kept = sPictures[mTiles[i].widgetId];
		kept.w = w;
		kept.h = h;
		kept.version = version;
		kept.texture = view.widgetTexture;
	}
}

// A tap is a touch down and up on the widget: it is Android that decides what it was for (a button, a list)
void HomeView::touchWidget(int index, float localX, float localY)
{
	if (index < 0 || index >= (int)mTiles.size() || mTiles[index].kind != HomeLayout::Kind::AndroidWidget)
		return;

	const float inset = cellSize() * 0.03f;
	const float x = std::max(0.0f, localX - inset);
	const float y = std::max(0.0f, localY - inset);
	AndroidBridge::widgetTouch(mTiles[index].widgetId, 0, x, y);
	AndroidBridge::widgetTouch(mTiles[index].widgetId, 1, x, y);
}

void HomeView::sendWidgetTouch(int index, int action, int px, int py)
{
	if (index < 0 || index >= (int)mTiles.size() || index >= (int)mCells.size() || mTiles[index].kind != HomeLayout::Kind::AndroidWidget)
		return;

	// (inside the widget: from the corner of its picture, not the one of the tile)
	const Renderer::Rect view = viewport();
	const float cell = cellSize();
	const float inset = cell * 0.03f;
	const float x = std::max(0.0f, px - view.x + mScroll - mCells[index].col * cell - inset);
	const float y = std::max(0.0f, py - view.y - mCells[index].row * cell - inset);
	AndroidBridge::widgetTouch(mTiles[index].widgetId, action, x, y);
}

#else

void HomeView::openAndroidWidgetPicker(GuiSettings*, GuiSettings*) {}
void HomeView::beginAndroidWidget(const std::string&, int, int) {}
void HomeView::updateWidgets(int) {}
void HomeView::restoreWidgetPicture(int) {}
void HomeView::touchWidget(int, float, float) {}
void HomeView::sendWidgetTouch(int, int, int, int) {}

#endif

