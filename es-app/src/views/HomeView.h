#pragma once
#ifndef ES_APP_VIEWS_HOME_VIEW_H
#define ES_APP_VIEWS_HOME_VIEW_H

#include <map>
#include "views/HeldDirection.h"
#include "views/PointerScroll.h"
#include "GuiComponent.h"
#include "UiMetrics.h"
#include "views/MainTabs.h"
#include "MultiStateInput.h"
#include "components/ImageComponent.h"
#include "components/ScrollbarComponent.h"
#include "views/Wallpaper.h"
#include "components/TextComponent.h"
#include "views/HomeLayout.h"

#include <ctime>
#include <memory>
#include <string>
#include <vector>

class FileData;
class GuiSettings;

// The Home view: the dashboard (tiles: widgets and shortcuts to games and apps). A dock along the bottom
// goes to the game that is open while there is one, and opens the apps (a section of their own,
// see AppsView), the library, the main menu and the power options. It is drawn
// over the background of the systems' view, with the menu style of the theme, so any theme gets
// something that fits. The tiles are edited from the menu that holding A opens over one.
class HomeView : public GuiComponent, public OptionsView
{
public:
	HomeView(Window* window);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void onShow() override;
	void onHide() override;
	void onSizeChanged() override;

	std::vector<HelpPrompt> getHelpPrompts() override;
	bool hasOptions() const override { return mTileMode == TileMode::None && !mColorMode; } // (the buttons are for the tile then)
	void openOptions() override;
	bool lightBackground() const { return mWallpaper->light(); }

	bool onMouseClick(int button, bool pressed, int x, int y) override;
	bool flings() const override { return mPointer.dragging && !mPointer.atEnd && !mBarDrag && !mWidgetGrab && mHandle < 0 && mDragTile < 0; }
	void onMouseMove(int x, int y) override;
	void onMouseLeave() override;
	bool onMouseWheel(int delta) override;

	// Adds a 1x1 shortcut to the dashboard (what "pin to Home" does from the game lists)
	static void pinShortcut(Window* window, FileData* game);

	// Takes the shortcuts of a game off the dashboard (the game is going to be deleted)
	static void unpinShortcut(FileData* game);

	// Takes the tiles that are `gone` off the dashboard
	static void removeTiles(const std::function<bool(const HomeLayout::Tile&)>& gone);

	// The tiles go back to the initial ones
	static void resetTiles();

	// Something changed that Home shows while it was out of sight (a shortcut pinned or taken off, a picture scraped):
	// it is read again, or drawn again, the next time Home is in front
	static void invalidate(bool tilesChanged);

private:
	// What a tile of the dashboard draws
	struct TileView
	{
		std::string key; // what the view was made for (the tile, its size and the size of a cell): the same key is the same view
		FileData* game;
		bool idle = false; // there is nothing to show in it: nothing running, nothing played yet
		bool cover; // the picture covers the tile (a game's), instead of an icon in the middle
		std::string name;
		std::unique_ptr<ImageComponent> icon;
		std::unique_ptr<TextComponent> label;
		std::unique_ptr<TextComponent> initial;
		std::unique_ptr<TextComponent> big;   // the time, the day
		std::unique_ptr<TextComponent> small; // the date, the weekday, what the tile is
		std::unique_ptr<ImageComponent> mark; // the picture before what the tile is, alone where the words would take the whole tile
		int widgetW = 0, widgetH = 0; // Android widgets: the size in pixels it was shown with (0: not yet)
		int widgetVersion = 0;        // and the version of the picture that `icon` has
		int widgetFade = 1000;        // ms since its first picture came (it appears little by little, it does not blink in)
		std::shared_ptr<TextureResource> widgetTexture;
	};

	enum { DOCK_NOW_PLAYING = 0, DOCK_APPS, DOCK_LIBRARY, DOCK_SCREENSHOTS, DOCK_STATS, DOCK_START, DOCK_POWER, DOCK_COUNT };

	// the dock and the icon of what is open
	float dockHeight() const;
	Renderer::Rect dockRect() const;
	// how many icons the dock has, and where each one is: the one of what is open leads it only while there
	// is one, and the others take its place when it is not there (the slot of the hidden one is off the dock)
	int firstDock() const;
	int dockCount() const { return DOCK_COUNT - firstDock(); }
	int dockSlot(int index) const { return index - firstDock(); }
	int dockAt(int x, int y) const;
	// a press on an icon shows the cursor of the keyboard and the pad, as if it was chosen with them
	bool dockSelected(int index) const { return (mDockFocus && index == mDock) || index == mDockPressed; }
	void activateDock(int index);
	void relayoutDock();
	void renderDock(const Transform4x4f& trans);
	void renderDockHint(const Transform4x4f& trans);
	void renderInfo(const Transform4x4f& trans);
	void renderScrollbar(const Transform4x4f& trans);
	bool scrollbarAt(int x, int y) const;
	void scrollbarTo(int x);
	void renderRunning(const Transform4x4f& tileTrans, TileView& view, float x, float y, float w, float h, unsigned int textColor, float radius);

	// loading
	void reload();
	void reloadTiles();
	void saveTiles();
	void relayout();
	// "reuse": the views of the tiles that did not change stay as they are (moving or resizing one: the others do not flicker)
	void relayoutTiles(bool reuse = false);
	void applyStale();
	void refreshClock();
	void refreshInfo();
	void relayoutInfo();

	// state
	void ensureVisible();
	float maxScroll() const;
	void clampScroll();
	void move(int dx, int dy);

	// geometry
	static float editRowHeight() { return UiMetrics::titleTop() * 0.727f; } // the row over the tiles: what to do in the edit mode
	Renderer::Rect viewport() const;
	mutable Renderer::Rect mViewport;
	float cellSize() const;          // dashboard: one cell
	float contentExtent() const;     // the scrolled dimension
	int tileAt(int x, int y) const;  // dashboard

	// actions
	void activate(int index);
	void openWidgetPicker(GuiSettings* parent = nullptr);

	// Widgets of Android (the code is Android only, in the .cpp)
	void openAndroidWidgetPicker(GuiSettings* picker, GuiSettings* parent);
	void beginAndroidWidget(const std::string& provider, int w, int h);
	void updateWidgets(int deltaTime);
	void restoreWidgetPicture(int index); // the picture it had before the views were made again (so the tile does not go blank for a moment)
	void touchWidget(int index, float localX, float localY); // a tap on a widget of Android, inside it (pixels from the corner of the tile)
	void sendWidgetTouch(int index, int action, int x, int y); // a step of a touch of the finger: 0 down, 1 up, 2 move, 3 cancel (the position is the one of the screen)
	int mWidgetTouch = -1;                                     // the widget of Android that a finger is touching
	bool mWidgetGrab = false;                                  // ... and it has taken the gesture (it goes up and down: a list, a page)
	bool mWidgetAdding = false;                              // the system is asking the user to add one
	HomeLayout::Tile mWidgetPending;
	int mWidgetPollMs = 0;
	void openWallpaperMenu();
	void openWallpaperPicker();
	void openShortcutPicker(GuiSettings* parent = nullptr);
	void addTile(const HomeLayout::Tile& tile);
	void removeSelectedTile();
	void openFreeCellMenu();
	static FileData* lastPlayedGame();
	void pickRandomGame();           // chooses the game the random widget suggests
	void rollRandomGame(bool sound); // another one (back on Home with nothing open, or the Y button)
	void stepDirection(int dx, int dy);
	int tileAtCell(int col, int row) const;
	bool freeCellAt(int x, int y);
	int lastCursorColumn() const;

	// editing the tiles: one mode for every input (Edit). The changes show at once and are kept as they are made. A finger or
	// the mouse drags a tile and pulls the handles of its sides; the buttons do the same one cell at a time (a tile is grabbed
	// and moved, or one of its sides is chosen and pulled): the same code moves and resizes in both
	enum class TileMode { None, Edit };
	struct Art
	{
		std::string label;
		std::string path;
	};
	bool tileModeInput(InputConfig* config, Input input);
	void updateEditHint();
	void applyTiles();

	// editing with a finger or the mouse
	void beginEdit();
	void editTile(int tile);
	void endEdit();
	void editTap(int x, int y);
	void beginTileDrag(int x, int y);
	void updateTileDrag();
	void endTileDrag();
	int handleAt(int x, int y) const;
	void updateHandleDrag(int x, int y);
	bool tryRect(int index, int col, int row, int w, int h);
	bool moveTileTo(int index, int col, int row, const std::vector<HomeLayout::Tile>& base);
	void touchTile(int tile);
	Renderer::Rect plusRect() const;
	bool inPanelAt(int x, int y) const;
	void renderEditing(const Transform4x4f& trans, const std::shared_ptr<ThemeData::ThemeMenu>& theme);

	// the colors of a widget, where the dock is while the tiles are edited: the one of the widget, and each of the palette
	bool paletteAvailable() const;
	Renderer::Rect swatchRect(int index) const;
	int swatchAt(int x, int y) const;
	int tileColorIndex() const;
	void setTileColor(int index);
	void cycleTileColor(int step);
	void renderPalette(const Transform4x4f& trans);
	float dockTravel() const;

	// the same strip for the color of the default background (the menu sends here): the choice shows at once, A keeps it (or
	// the check at the end of the strip), B (or a touch outside the strip) puts the color back
	// the dock is out of the screen while the tiles are edited, the color is chosen or something is over Home (a menu)
	bool dockHidden() const;
	void stepSlides();
	// closes what is over Home (one at a time, keeping what the menus changed) and then does what is asked
	void closeMenusThen(const std::function<void()>& then);
	void setWallpaperColor(const std::string& id);
	void beginColorMode();
	void endColorMode(bool accept);
	void colorTap(int x, int y);
	int currentColorIndex() const;
	int swatchTotal() const;
	void pullHandle(int handle, int delta);
	void cycleHandle(int step);
	void releasePad();
	void grabTile();
	void moveSelectedTile(HomeLayout::Direction direction);
	bool tileHasPictures(int index) const;
	void openArtworkPicker();
	FileData* gameOfTile(int index) const;
	static std::vector<Art> artworkOf(FileData* game);
	static std::string tileArtwork(const HomeLayout::Tile& tile, FileData* game, bool app, bool& custom);
	static void openTile(Window* window, const HomeLayout::Tile& tile);
	static FileData* findGame(const std::string& system, const std::string& path);

	// drawing
	void renderDashboard(const Transform4x4f& trans, const std::shared_ptr<ThemeData::ThemeMenu>& theme);
	void renderTile(const Transform4x4f& trans, const std::shared_ptr<ThemeData::ThemeMenu>& theme, int index, float x, float y, float w, float h, float scaleX = 1.0f, float scaleY = 1.0f);
	void renderAnalogClock(const Transform4x4f& trans, float cx, float cy, float radius, unsigned int color);

	std::unique_ptr<TextComponent> mEmpty;

	// the dashboard
	std::vector<HomeLayout::Tile> mTiles;
	std::vector<HomeLayout::Cell> mCells;
	std::vector<TileView> mTileViews;
	int mTileSelected;          // -1: the cursor is on an empty cell
	int mCursorCol = 0;         // where the cursor is: a cell of the selected tile, or the empty one
	int mCursorRow = 0;
	MultiStateInput mOKButton;
	TileMode mTileMode = TileMode::None;
	HeldDirection mHeld; // the direction held (it repeats, as in the game lists)
	// editing with the buttons: the tile is grabbed (the directions move it), or one of its sides is chosen (they pull it)
	bool mPadGrab = false;
	int mPadHandle = -1;
	bool mLoaded = false;
	size_t mSourceStamp = 0;      // what the apps were loaded from: they are loaded again only when it changes
	std::unique_ptr<TextComponent> mEditHint;
	std::unique_ptr<TextComponent> mInfoName;   // what the selected shortcut is, at the foot of the screen
	std::unique_ptr<TextComponent> mInfoDetail;
	std::string mInfoKey;
	int mInfoDock = 0;         // the icons the dock had when they were placed
	bool mInfoOnTop = false;   // there is no room for them at the foot (a narrow screen)
	ScrollbarComponent mScrollbar;
	bool mBarDrag = false;
	float mShownScroll = 0;  // the scroll that is drawn: it goes after mScroll, not to jump
	// where each tile is drawn (in cells): it goes after its place, so one that moves or changes its size does it smoothly
	struct TileAnim { float col, row, w, h; };
	std::vector<TileAnim> mTileAnim;
	void animate(int deltaTime);

	// the dock (focus is on one of its icons, or on the content)
	std::unique_ptr<ImageComponent> mDockIcon[DOCK_COUNT];
	// The shapes behind the icons are pictures drawn with smooth edges (the geometry of the renderer has jagged ones);
	// index 0 is the circle at rest, 1 the one under the cursor (which has the ring)
	std::unique_ptr<ImageComponent> mDockRing;
	std::unique_ptr<ImageComponent> mTrashIcon; // the bin at the left of the screen while the tiles are edited
	bool mDragOverTrash = false;                // the tile that is dragged is over it
	bool mDragDropValid = true;                  // the release point still accepts the current preview
	float trashEdge() const;                    // where its zone ends (a tile whose middle is before this goes to the bin)
	void renderTrash(const Transform4x4f& trans);
	// feedback of the pointer: the icon under the mouse, the one that is pressed, and how light each one is (it eases to its target)
	int mDockHover = -1;
	int mDockPressed = -1;
	// what an icon is, in a bubble over it: the icon that is pointed at, and for how long (it takes a while to come)
	static constexpr int DOCK_HINT_MS = 1500;
	int mDockHint = -1;
	int mDockHintMs = 0;
	std::unique_ptr<TextComponent> mDockHintText;
	std::unique_ptr<ImageComponent> mDockHintTip;
	float mDockLight[DOCK_COUNT] = {};
	float mDockRise[DOCK_COUNT] = {}; // how much each circle has grown for the cursor: from 0 to 1
	static constexpr float DOCK_LIFT = 1.1f; // the size of the one that has it
	bool mColorMode = false;
	bool mColorPressed = false; // a touch began while the color is chosen (the end of one that began outside does nothing)
	long long mSlideTick = -1;
	std::string mColorBackup;
	float mDockSlide = 0;    // 0: the dock is in its place, 1: it is out of the screen (while the tiles are edited)
	float mPaletteSlide = 0; // the same for the colors that take its place
	// the game the random widget suggests: kept by system and path, not by pointer (the lists are made
	// again at any moment, and it has to go on suggesting it until it is time for another one)
	bool mRandomKnown = false;
	std::string mRandomSystem, mRandomPath;
	std::unique_ptr<WallpaperView> mWallpaper;
	bool mLight = false; // (the help follows it: see update)
	bool mDockFocus;
	int mDock;

	float mScroll;

	float mClockElapsed;
	time_t mNow;
	struct tm mLocal; // mNow in local time, worked out once a second

	// touch and mouse: a press that moves is a scroll, one that does not is a tap
	PointerScroll mPointer;

	// ... but a press that stays on a tile lifts it (mLiftTile), and one that then moves drags it (mDragTile): the tiles are
	// edited from then on (TileMode::Edit). A press on a handle of the selected tile (mHandle: 0 left, 1 right, 2 top, 3 bottom)
	// pulls that side.
	int mPressMs = 0;
	int mLiftTile = -1;
	int mDragTile = -1;
	int mHandle = -1;
	int mLastTouched = -1;  // the tile that was touched last: where the cursor goes when the editing ends
	int mHandleHover = -1;  // the handle under the mouse
	float mSelectFlash = 0; // a tile that was just chosen lights up for a moment (1 to 0)
	int mDragX = 0, mDragY = 0;
	float mDragOffX = 0, mDragOffY = 0; // where the finger holds the tile
	int mDragCol = -1, mDragRow = -1;   // the place it would take if it were dropped now
	std::vector<HomeLayout::Tile> mDragBase; // the tiles as they were when the drag began: every step starts from them
};

#endif // ES_APP_VIEWS_HOME_VIEW_H
