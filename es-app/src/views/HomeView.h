#pragma once
#ifndef ES_APP_VIEWS_HOME_VIEW_H
#define ES_APP_VIEWS_HOME_VIEW_H

#include "GuiComponent.h"
#include "MultiStateInput.h"
#include "components/ImageComponent.h"
#include "views/Wallpaper.h"
#include "components/TextComponent.h"
#include "views/HomeLayout.h"

#include <ctime>
#include <memory>
#include <string>
#include <vector>

class FileData;
class GuiSettings;

// The Home view: the dashboard (tiles: widgets and shortcuts to games and apps, and a fixed card
// that goes to the game that is open) and, one step in, the drawer with every app, as a grid or a
// list, filtered by category (all, apps, web apps, Linux apps; a row of chips along the top). A dock
// along the bottom opens the drawer, the library, the Start menu and the power options. It is drawn
// over the background of the systems' view, with the menu style of the theme, so any theme gets
// something that fits. The tiles are edited from the menu that holding A opens over one.
class HomeView : public GuiComponent
{
public:
	HomeView(Window* window);

	bool input(InputConfig* config, Input input) override;
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;
	void onShow() override;
	void onSizeChanged() override;

	std::vector<HelpPrompt> getHelpPrompts() override;

	bool onMouseClick(int button, bool pressed, int x, int y) override;
	void onMouseMove(int x, int y) override;
	bool onMouseWheel(int delta) override;

	// Whether the apps are in front (the drawer), and back to the tiles
	bool inApps() const { return !mSections.empty() && !mSections[mSection].dashboard; }
	void showDashboard() { mDockFocus = false; selectSection(0); }

	// The systems the apps come from
	static const std::vector<std::string>& appSystems();

	// Adds a 1x1 shortcut to the dashboard (what "pin to Home" does from the game lists)
	static void pinShortcut(Window* window, FileData* game);

private:
	enum class Category { All, Apps, Web, Linux };

	struct Item
	{
		FileData* game;
		std::string name;
		Category category;
		std::unique_ptr<ImageComponent> icon;
		std::unique_ptr<TextComponent> label;
		std::unique_ptr<TextComponent> initial; // stands for the icon when there is none
	};

	// One entry of the row on the top: the dashboard or a category of the drawer
	struct Section
	{
		bool dashboard;
		Category category;
		std::string label;
		std::unique_ptr<TextComponent> text;
		float x, w;
	};

	// What a tile of the dashboard draws
	struct TileView
	{
		FileData* game;
		bool cover; // the picture covers the tile (a game's), instead of an icon in the middle
		std::string name;
		std::unique_ptr<ImageComponent> icon;
		std::unique_ptr<TextComponent> label;
		std::unique_ptr<TextComponent> initial;
		std::unique_ptr<TextComponent> big;   // the time, the day
		std::unique_ptr<TextComponent> small; // the date, the weekday
	};

	enum { DOCK_APPS = 0, DOCK_LIBRARY, DOCK_SCREENSHOTS, DOCK_STATS, DOCK_START, DOCK_POWER, DOCK_COUNT };

	// the dock and the card of the running game
	float dockHeight() const;
	Renderer::Rect dockRect() const;
	int dockAt(int x, int y) const;
	void activateDock(int index);
	void openApps();
	void refreshRunning();
	void relayoutDock();
	void renderDock(const Transform4x4f& trans);
	void renderInfo(const Transform4x4f& trans);
	void renderScrollbar(const Transform4x4f& trans);
	Renderer::Rect scrollbarRect() const;
	bool scrollbarAt(int x, int y) const;
	void scrollbarTo(int x);
	void renderRunning(const Transform4x4f& tileTrans, TileView& view, float x, float y, float w, float h, unsigned int textColor, bool labels, float radius);

	// loading
	void reload();
	void reloadTiles();
	void saveTiles();
	void buildSections();
	void relayout();
	void relayoutDrawer();
	void relayoutTiles();
	void refreshClock();
	void refreshInfo();
	void relayoutInfo();

	// state
	bool inDashboard() const { return mSections.empty() || mSections[mSection].dashboard; }
	void selectSection(int index);
	void ensureVisible();
	void clampScroll();
	void move(int dx, int dy);

	// geometry
	Renderer::Rect viewport() const;
	float chipHeight() const;
	float cellSize() const;          // dashboard: one cell
	Vector2f drawerCell() const;
	int columns() const;
	float contentExtent() const;     // the scrolled dimension
	int itemAt(int x, int y) const;  // drawer
	int tileAt(int x, int y) const;  // dashboard
	int sectionAt(int x, int y) const;

	// actions
	void activate(int index);
	void openMenu();
	void openTileMenu();
	void openWidgetPicker(GuiSettings* parent = nullptr);
	void openWallpaperMenu();
	void openWallpaperPicker();
	void openShortcutPicker(GuiSettings* parent = nullptr);
	void addTile(const HomeLayout::Tile& tile);
	void removeSelectedTile();
	void openGameInfo(FileData* game);
	void openFreeCellMenu();
	void applyTitle();
	FileData* lastPlayedGame() const;
	void stepDirection(int dx, int dy);
	int tileAtCell(int col, int row) const;
	bool freeCellAt(int x, int y);
	int lastCursorColumn() const;

	// editing one tile: moving it, resizing it or choosing its picture, with the effect shown at once
	enum class TileMode { None, Move, Resize };
	struct Art
	{
		std::string label;
		std::string path;
	};
	void startTileMode(TileMode mode);
	void endTileMode(bool keep);
	bool tileModeInput(InputConfig* config, Input input);
	void updateEditHint();
	void applyTiles();
	void resizeSelectedTile(int dw, int dh);
	size_t sourceStamp() const;
	void moveSelectedTile(HomeLayout::Direction direction);
	void openArtworkPicker();
	FileData* gameOfTile(int index) const;
	static std::vector<Art> artworkOf(FileData* game);
	static std::string tileArtwork(const HomeLayout::Tile& tile, FileData* game, bool app, bool& custom);
	void launchGame(FileData* game);
	static FileData* findGame(const std::string& system, const std::string& path);

	// drawing
	void renderChips(const Transform4x4f& trans, bool dashboard);
	void renderDrawer(const Transform4x4f& trans);
	void renderDashboard(const Transform4x4f& trans);
	void renderTile(const Transform4x4f& trans, int index, float x, float y, float w, float h, float scaleX = 1.0f, float scaleY = 1.0f);
	void renderAnalogClock(const Transform4x4f& trans, float cx, float cy, float radius, unsigned int color);

	std::vector<Section> mSections;
	int mSection;

	// the drawer
	std::vector<Item> mAllItems;
	std::vector<Item*> mItems; // those of the category shown
	std::unique_ptr<TextComponent> mEmpty;
	int mSelected;
	bool mList;

	// the dashboard
	std::vector<HomeLayout::Tile> mTiles;
	std::vector<HomeLayout::Cell> mCells;
	std::vector<TileView> mTileViews;
	int mTileSelected;          // -1: the cursor is on an empty cell
	int mCursorCol = 0;         // where the cursor is: a cell of the selected tile, or the empty one
	int mCursorRow = 0;
	MultiStateInput mOKButton;
	int mHoldMs = 0;
	TileMode mTileMode = TileMode::None;
	std::vector<HomeLayout::Tile> mTilesBackup;
	int mTileSelectedBackup = 0;
	int mHeldDx = 0, mHeldDy = 0; // the direction held (it repeats, as in the game lists)
	int mHeldMs = 0;
	bool mResizeFromStart = false; // resizing by the top left corner (left and up grow it) and not by the bottom right one
	bool mLoaded = false;
	size_t mSourceStamp = 0;      // what the apps were loaded from: they are loaded again only when it changes
	std::unique_ptr<TextComponent> mEditHint;
	std::unique_ptr<TextComponent> mTitle;      // what the dashboard is called, at the top
	std::unique_ptr<TextComponent> mInfoName;   // what the selected shortcut is, at the foot of the screen
	std::unique_ptr<TextComponent> mInfoDetail;
	std::string mInfoKey;
	bool mBarDrag = false;
	float mShownScroll = 0;  // the scroll that is drawn: it goes after mScroll, not to jump
	// where each tile is drawn (in cells): it goes after its place, so one that moves or changes its size does it smoothly
	struct TileAnim { float col, row, w, h; };
	std::vector<TileAnim> mTileAnim;
	void animate(int deltaTime);
	float mHiddenScroll = 0; // the scroll of the pane (dashboard or drawer) that is not the one in view

	// the dock, and the card of the game that is open (focus is on one of them, or on the content)
	std::unique_ptr<ImageComponent> mDockIcon[DOCK_COUNT];
	FileData* mRunning;
	std::string mRunningKey;
	std::unique_ptr<WallpaperView> mWallpaper;
	bool mDockFocus;
	int mDock;
	int mLastDrawer;

	float mScroll;
	float mMarqueeMs = 0;

	// the move between the dashboard and the apps, which are below it
	bool mPaneDashboard = true;
	bool mPaneAnimating = false;
	float mPaneProgress = 0; // ms since the move began
	std::string mPaneStyle;
	float mClockElapsed;
	time_t mNow;

	// touch and mouse: a press that moves is a scroll, one that does not is a tap
	bool mPressed;
	bool mDragging;
	int mPressX, mPressY;
	float mPressScroll;
};

#endif // ES_APP_VIEWS_HOME_VIEW_H
