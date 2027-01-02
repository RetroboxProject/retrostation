#pragma once
#ifndef ES_APP_VIEWS_VIEW_CONTROLLER_H
#define ES_APP_VIEWS_VIEW_CONTROLLER_H

#include "renderers/Renderer.h"
#include "FileData.h"
#include "GuiComponent.h"
#include "views/MainTabs.h"
#include "views/TaskView.h"
#include "views/GameView.h"
#include "views/HomeView.h"
#include "views/StatusBar.h"
#include <vector>
#include <functional>

class GuiMenu;
class IGameListView;
class ISimpleGameListView;
class SystemData;
class SystemView;
class Window;

// Used to smoothly transition the camera between multiple views (e.g. from system to system, from gamelist to gamelist).
class ViewController : public GuiComponent
{
public:
	enum ViewMode
	{
		NOTHING,
		START_SCREEN,
		SYSTEM_SELECT,
		GAME_LIST
	};

	static void init(Window* window);
	static void deinit();

	static bool hasInstance() { return sInstance != nullptr; }
	
	static void saveState();

	static ViewController* get();

	virtual ~ViewController();

	// If a basic view detected a metadata change, it can request to recreate
	// the current gamelist view (as it may change to be detailed).
	void reloadGameListView(IGameListView* gamelist);
	inline void reloadGameListView(SystemData* system) { reloadGameListView(getGameListView(system).get()); }
	void reloadSystemListViewTheme(SystemData* system);

	void reloadAll(Window* window = nullptr, bool reloadTheme = true); // Reload everything with a theme.  Used when the "ThemeSet" setting changes.

	// Navigation.
	void goToNextGameList();
	void goToPrevGameList();
	void goToGameList(SystemData* system, bool forceImmediate = false);
	bool goToGameList(const std::string& systemName, bool forceImmediate = false);
	void goToSystemView(SystemData* system, bool forceImmediate = false);
	void goToSystemView(std::string& systemName, bool forceImmediate = false, ViewMode mode = SYSTEM_SELECT);
	// The sections (Home, with what is reached from its dock) are there or there is only the library, as in the ES of ever: on
	// Android they always are; elsewhere it is what the user chose, or else what the machine asks for (see Settings). It is the
	// same until the program is restarted
	static bool homeEnabled();
	static bool startsInHome();
	void goToStart(bool forceImmediate = false);
	void restartLibrary();
	void goToStartLibrary(bool forceImmediate);

	// The games were read behind Home (see Library)
	void libraryLoaded();

	// A system has new games, or is a new one: only what shows it is made again
	void systemChanged(SystemData* system, bool isNew);
	// The theme is what the menus take their look from (the default theme is the one of the first system that was loaded): without
	// systems there is none, and the menus come out without letters and squeezed. This loads the theme of the set by itself.
	static void loadMenuTheme();
	// The music of the theme: of the system that the library is at, or of the one above while the library has not been opened.
	// It goes on if it is the one that plays, unless it has to begin again.
	static void playMusic(bool restart = false);
	// The main screen is made of tabs (Home, Library, Game). The library is what the rest of the
	// navigation above works on: any of those calls brings it back to the front.
	// The main screen is made of Home, the library (systems and game lists) and, with a game open,
	// the Game view. Start and the dock of Home move between them.
	void goToTab(MainTab tab);
	void returnFromMenu();

	// The home button of the system (Android): closes what is over the views and goes to Home (or, if it was pressed in
	// another app, where minimizing goes)
	void goHomeFromSystem(bool minimizing);

	// What a button for Home does with ES in front (the hotkey on its own, the home button of Android): it goes to Home, and from
	// Home to what is open or, if there is nothing, to the games
	void pressHome();

	// The frontend is in front again because the game or the app that is open was minimized: it is at once on the screen that was
	// asked for ("home" or "now-playing"), or on the one of the settings
	void showAfterMinimizing(const std::string& asked = "");

	MainTab getTab() const { return mTab; }
	GuiMenu* openMenu(); // (or the one that is open)
	void closeMenu();
	static void closeMenus(Window* window); // with everything that is open over it
	void rebuildMenu();
	MainTab getContextTab() const
	{
		const MainTab tab = mTab == TAB_TASK ? mTaskReturn : mTab;
		return tab == TAB_MENU ? mMenuReturn : tab;
	}

	// Closes the menus and shows the task (it is asked for from them, or by a launch); when it is done, the section it was
	// opened from is back before `options.onClose` is told
	void openTask(TaskView::Options options);
	void textInput(const char* text) override; // (what is typed is for the section in front)

	// The main menu gives back the view it was opened from when it goes away, whatever it did meanwhile
	// (reloading the themes or the games rebuilds the views and leaves the library in front)
	static void menuOpened();
	static bool inMenu(); // (what is open now belongs to it)
	static void menuClosed();
	static void menuNavigated(); // the menu itself took the main screen somewhere: nothing to give back

	// What a game is: the Game view shows it, with a button to play it, and back returns to where it was
	// asked from (Home or the library)
	// The view of what a game is: whether there is one, and whether pressing a game opens it (or launches the game)
	static bool gameInfoEnabled();
	static bool pressShowsInfo();
	void showGameInfo(FileData* game);
	void closeGameInfo();

	// The view in front, finer than the tabs: the apps are a view of Home's tab
	MainScreen getScreen() const;
	bool lightScreen() const; // (see MainTabs)
	bool isPage() const override { return overTabs(mTab); }
	void closeScreen(); // the apps give way to the tiles of Home

	void finishTabTransition(); // no animation: the tab is there already (coming back from a game)
	void explainLibrary(const std::string& button, const std::function<void()>& func);
	void ReloadAndGoToStart();

	void onFileChanged(FileData* file, FileChangeType change);

	// Plays a nice launch effect and launches the game at the end of it.
	// Once the game terminates, plays a return effect.
	void launch(FileData* game, LaunchGameOptions options, Vector3f centerCameraOn = Vector3f(Renderer::getScreenWidth() / 2.0f, Renderer::getScreenHeight() / 2.0f, 0), Vector2f targetSize = Vector2f::Zero(), bool allowCheckLaunchOptions = true);
	void launch(FileData* game, Vector3f centerCameraOn = Vector3f(Renderer::getScreenWidth() / 2.0f, Renderer::getScreenHeight() / 2.0f, 0), Vector2f targetSize = Vector2f::Zero()) { launch(game, LaunchGameOptions(), centerCameraOn, targetSize); }

	bool input(InputConfig* config, Input input) override;
	bool ownsNavigationSounds() const override { return true; } // (the views play their own)
	void update(int deltaTime) override;
	void render(const Transform4x4f& parentTrans) override;

	enum GameListViewType
	{
		AUTOMATIC,
		BASIC,
		DETAILED,
		GRID,
		VIDEO,
		GAMECAROUSEL
	};

	struct State
	{
		ViewMode viewing;

		// (null when no library is being viewed: Home and the other sections do not have a current system,
		// and without any system the library never is)
		inline SystemData* getSystem() const { return (viewing == GAME_LIST || viewing == SYSTEM_SELECT) ? system : nullptr; }

	private:
		friend ViewController;
		SystemData* system;
	};

	inline const State& getState() const { return mState; }

	virtual std::vector<HelpPrompt> getHelpPrompts() override;
	virtual HelpStyle getHelpStyle() override;
	bool keepHelpStyle() const override { return mTab == TAB_LIBRARY; }

	std::shared_ptr<IGameListView> getGameListView(SystemData* system, bool loadIfnull = true, const std::function<void()>& createAsPopupAndSetExitFunction = nullptr);
	std::shared_ptr<SystemView> getSystemListView();
	void removeGameListView(SystemData* system);

	void onThemeChanged(const std::shared_ptr<ThemeData>& theme);

	virtual void onShow() override;
	virtual void onScreenSaverActivate();
	virtual void onScreenSaverDeactivate();

	SystemData* getSelectedSystem();
	ViewMode getViewMode();

	// Every list and view is made again and every menu is closed, on the next frame: nothing of a menu is running then, so
	// all of them can be freed. `then` is what goes after it
	static void reloadAllGames(Window* window, bool doCallExternalTriggers = false, bool updateGameLists = false,
		const std::function<void()>& then = nullptr);
	// The same, here and now: only for a posted function, never from inside a menu
	static void reloadAllGamesNow(Window* window, bool doCallExternalTriggers = false, bool updateGameLists = false, bool behind = false);
	// The menus are closed too, but the lists are read behind Home (see Library::defer)
	static void reloadAllGamesBehind(Window* window);
	static void languageChanged(Window* window); // the setting, or the language of the system, may be another one

	// Home mode (see GameSession): the game that ran behind ES is over and its end has been handled
	void resumeMusic();
	void onGameSessionFinished(FileData* game, bool reshow = true);

	void setActiveView(std::shared_ptr<GuiComponent> view);
	
	virtual bool hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult = nullptr) override;

private:
	ViewController(Window* window);
	static ViewController* sInstance;

	void playViewTransition(bool forceImmediate);

	MainTab mInfoReturn = TAB_HOME;
	MainTab mLaunchOrigin = TAB_LIBRARY; // where the game that runs was launched from: where its end leads back to
	bool mShowingInfo = false;

	// Home mode: another game is asked for while one runs (see GameSession::quitThen)
	void askToReplaceRunningGame(FileData* game, LaunchGameOptions options, Vector3f center, Vector2f targetSize, bool allowCheckLaunchOptions);
	bool doLaunchGame(FileData* game, LaunchGameOptions options);
	enum class LaunchReturnStyle { Popup, Fade, Slide, Instant };
	void finishLaunchTransition(FileData* game, bool reloadGames, LaunchReturnStyle style,
		const Transform4x4f& originalCamera, const Vector3f& center, float zoom);
	bool checkLaunchOptions(FileData* game, LaunchGameOptions options, Vector3f center, Vector2f targetSize);
	bool hasMissingBios(FileData* game);
	void promptMissingBios(FileData* game, LaunchGameOptions options, Vector3f center, Vector2f targetSize);
	int getSystemId(SystemData* system);
	void changeVolume(int increment);

	void updateTabs();
	void showLibrary();
	void jumpToTab(MainTab tab); // goToTab without its sound
	void settleLibrary();
	Vector3f libraryPosition() const;
	void makeLibrary();
	void warmLibrary(const Transform4x4f& parentTrans);
	static SystemData* startSystem();
	std::shared_ptr<Font> mLibraryHelpFont; // (kept, so that the help of the library does not make it when it is shown)
	int mWarmDraws = 0; // (left)
	std::shared_ptr<GuiComponent> getTabView(MainTab tab);

	// The move between the three sections (Home, the library, the Game view, in that order): a slide
	// towards the side they are in, or a fade; it is not drawn if the setting says so
	void startTabTransition(MainTab from, MainTab to);
	void renderTabView(MainTab tab, const Transform4x4f& parentTrans);
	void renderTabTransition(const Transform4x4f& parentTrans);
	MainTab mFromTab;
	float mTabProgress; // ms since the move began
	std::unique_ptr<StatusBar> mStatusBar; // controllers, battery, network and clock: on every main screen, whatever the theme
	bool mTabAnimating;
	std::string mTabStyle;

	std::shared_ptr<HomeView> mHomeView;
	std::shared_ptr<GuiComponent> mStatsView;   // below Home
	std::shared_ptr<GuiComponent> mGalleryView; // below Home
	std::shared_ptr<GuiComponent> mAppsView; // below Home
	std::shared_ptr<GuiComponent> mMenuView;
	MainTab mMenuReturn = TAB_HOME;
	std::shared_ptr<GuiComponent> mTaskView; // the last task: only a new one takes it away
	MainTab mTaskReturn = TAB_HOME;
	std::shared_ptr<GameView> mGameView;
	MainTab mTab;

	std::shared_ptr<GuiComponent> mCurrentView;
	std::map< SystemData*, std::shared_ptr<IGameListView> > mGameListViews;
	std::shared_ptr<SystemView> mSystemListView;
	
	Transform4x4f mCamera;
	float mFadeOpacity;
	bool mLockInput;
	std::shared_ptr<GuiComponent>	mDeferPlayViewTransitionTo;
	State mState;
};

#endif // ES_APP_VIEWS_VIEW_CONTROLLER_H
