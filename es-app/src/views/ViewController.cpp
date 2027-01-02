#include "Library.h"
#include "RomsFolder.h"
#include "views/ViewController.h"
#include "Sound.h"
#include "guis/GuiRommDownload.h"
#include "guis/GuiRommSaves.h"
#include "SaveStateRepository.h"
#include "guis/GuiSaveState.h"
#include "guis/GuiSideMenu.h"
#include "romm/RommSaves.h"
#include "romm/RommBios.h"

#include "animations/Animation.h"
#include "animations/LambdaAnimation.h"
#include "animations/LaunchAnimation.h"
#include "animations/MoveCameraAnimation.h"
#include "guis/GuiMenu.h"
#include "guis/GuiSettings.h"
#include "views/gamelist/DetailedGameListView.h"
#include "views/gamelist/IGameListView.h"
#include "views/gamelist/GridGameListView.h"
#include "views/gamelist/VideoGameListView.h"
#include "views/gamelist/CarouselGameListView.h"
#include "views/SystemView.h"
#include "views/StatsView.h"
#include "views/GalleryView.h"
#include "views/AppsView.h"
#include "views/MenuView.h"
#include "views/UIModeController.h"
#include "FileFilterIndex.h"
#include "Log.h"
#include "Scripting.h"
#include "Settings.h"
#ifdef __ANDROID__
#include "AndroidApps.h"
#endif
#include "systems/Catalog.h"
#include "SystemData.h"
#include "Window.h"
#include "guis/GuiDetectDevice.h"
#include "guis/GuiPlayers.h"
#include "SystemConf.h"
#include "AudioManager.h"

// how long the music takes to fade to silence when a game is chosen
static const int MUSIC_FADE_OUT_MS = 100; // as the screen (see Window::fadeToBlackNow)
#include "FileSorts.h"
#include "CollectionSystemManager.h"
#include "guis/GuiImageViewer.h"
#include "ApiSystem.h"
#include "guis/GuiMsgBox.h"
#include "tasks/EmulatorUpdate.h"
#include "utils/ThreadPool.h"
#include <SDL_timer.h>
#include "TextToSpeech.h"
#include "VolumeControl.h"
#include "guis/GuiNetPlay.h"
#include "Gamelist.h"
#include "guis/GuiLaunchScreen.h"
#include "GameSession.h"
#ifdef __ANDROID__
#include "platform/android/AndroidBridge.h"
#endif
#ifdef __ANDROID__
#include "AndroidEmulators.h"
#endif

ViewController* ViewController::sInstance = nullptr;

ViewController* ViewController::get()
{
	return sInstance;
}

void ViewController::deinit()
{
	if (sInstance != nullptr)
		delete sInstance;

	sInstance = nullptr;
}

void ViewController::init(Window* window)
{
	if (sInstance != nullptr)
		delete sInstance;

	sInstance = new ViewController(window);	
}

void ViewController::saveState()
{
	if (sInstance == nullptr)
		return;

	if (Settings::getInstance()->getString("StartupSystem") != "lastsystem")
		return;
	
	SystemData* activeSystem = nullptr;

	if (sInstance->mState.viewing == GAME_LIST)
		activeSystem = sInstance->mState.getSystem();
	else if (sInstance->mState.viewing == SYSTEM_SELECT && sInstance->mSystemListView != nullptr)
		activeSystem = sInstance->mSystemListView->getActiveSystem();

	if (activeSystem != nullptr)
	{
		if (Settings::getInstance()->setString("LastSystem", activeSystem->getName()))
			Settings::getInstance()->saveFile();
	}	
}

ViewController::ViewController(Window* window)
	: GuiComponent(window), mTab(TAB_LIBRARY), mCurrentView(nullptr), mCamera(Transform4x4f::Identity()), mFadeOpacity(0), mLockInput(false)
{
	mFromTab = TAB_LIBRARY;
	mTabProgress = 0;
	mTabAnimating = false;
	mSystemListView = nullptr;
	mState.viewing = NOTHING;	
	mState.system = nullptr;

	// before the theme is there: the frontend draws the clock, battery and network itself
	window->setStatusHidden(homeEnabled());
	window->setStatusBarUpdateCallback([this](int deltaTime) {
		if (!homeEnabled())
			return;
		if (mStatusBar == nullptr) // (here: a page of the menus may be in front when it has to be made again)
			mStatusBar.reset(new StatusBar(mWindow));

		// (the library is the one that has a shade under the bar of Android: what comes over it and is not a page leaves it there)
		GuiComponent* top = mWindow->peekGui();
		mStatusBar->setShaded(mTab == TAB_LIBRARY && (top == nullptr || top == this || !top->isPage()));
		mStatusBar->update(deltaTime);
	});
	window->setStatusBarOverlayCallback([this](const Transform4x4f& transform) {
		if (GuiSideMenu::isOpen())
			return true;
		if (!homeEnabled())
			return false;
		if (mStatusBar != nullptr) // (over the library too, which has none of its own)
			mStatusBar->render(transform);
		return true;
	});
}

ViewController::~ViewController()
{
	mWindow->setStatusBarOverlayCallback({});
	mWindow->setStatusBarUpdateCallback({});
	ISimpleGameListView* simpleView = dynamic_cast<ISimpleGameListView*>(mCurrentView.get());
	if (simpleView != nullptr)
		simpleView->closePopupContext();

	sInstance = nullptr;
}

static std::shared_ptr<ThemeData> sMenuTheme; // (see loadMenuTheme)

void ViewController::loadMenuTheme()
{
	// The menus keep the fonts they were made with: if they were asked for before the screen was known (sizes of 1 to 3 pixels), they
	// would stay like that. So what is kept is dropped first, whatever happens next.
	ThemeData::setDefaultTheme(nullptr);
	Font::OnThemeChanged();

	LOG(LogInfo) << "ViewController: menu theme, screen " << Renderer::getScreenWidth() << "x" << Renderer::getScreenHeight()
		<< ", large font " << (unsigned int)FONT_SIZE_LARGE << ", menu font scale " << Renderer::ScreenSettings::menuFontScale();

	std::map<std::string, std::string> variables;
	variables["screen.width"] = std::to_string(Renderer::getScreenWidth());
	variables["screen.height"] = std::to_string(Renderer::getScreenHeight());
	variables["screen.ratio"] = Renderer::getAspectRatio();
	variables["screen.vertical"] = Renderer::isVerticalScreen() ? "true" : "false";
	variables["global.help"] = Settings::getInstance()->getBool("ShowHelpPrompts") ? "true" : "false";
	variables["global.clock"] = Settings::DrawClock() ? "true" : "false";
	variables["global.architecture"] = Utils::Platform::getArchString();
	variables["global.cheevos"] = "false";
	variables["global.netplay"] = "false";
	variables["system.name"] = "home";
	variables["system.theme"] = "home";
	variables["system.fullName"] = "";
	variables["system.collection"] = "false";
	variables["system.cheevos"] = "false";
	variables["system.netplay"] = "false";
	variables["system.savestates"] = "false";
	variables["system.showSystemName"] = "false";
	variables["system.sortedBy"] = "";
	variables["system.releaseYear"] = "";

	// (without a file that says it, the menus have their own look)
	auto theme = std::make_shared<ThemeData>();
	const std::string path = ThemeData::getCommonThemeFile();
	try
	{
		if (!path.empty())
			theme->loadFile("home", variables, path);
	}
	catch (std::exception& e)
	{
		LOG(LogError) << "ViewController: theme " << path << ": " << e.what();
		theme = std::make_shared<ThemeData>();
	}

	if (hasInstance())
		get()->onThemeChanged(theme);
	else
		ThemeData::setDefaultTheme(theme.get()); // (the screen of a task has no more views)
	sMenuTheme = theme;
	LOG(LogInfo) << "ViewController: menu theme loaded from " << (path.empty() ? "no file" : path);
}

void ViewController::playMusic(bool restart)
{
	SystemData* system = get()->getState().getSystem();
	const auto& theme = system != nullptr ? system->getTheme() : sMenuTheme;
	if (theme != nullptr)
		AudioManager::getInstance()->changePlaylist(theme, restart);
	else
		AudioManager::getInstance()->playRandomMusic(!restart);
}

static const int WARM_DRAWS = 3; // the times the library is drawn behind Home to have it ready (see warmLibrary)

// The games were read behind Home: the views that show them follow, and nothing else moves. The library goes to its first
// screen when it is asked for (see makeLibrary), but what it takes to make its view is done here, not while it comes in
void ViewController::libraryLoaded()
{
	HomeView::invalidate(true); // (the tiles keep only the names of the files until their games are there)
	AppsView::invalidate();
	GalleryView::libraryChanged();
	if (mTab == TAB_STATS)
		mStatsView->onShow(); // (they are counted when it is shown)
	if (!Library::available())
		return;

	// (a frame for each part: all of it at once stopped what was moving in Home)
	mWindow->postToUiThread([this]
	{
		getSystemListView();
		mWindow->postToUiThread([this]
		{
			getSystemListView()->goToSystem(startSystem(), false);
			mWindow->postToUiThread([this]
			{
				mLibraryHelpFont = getSystemListView()->getHelpStyle().font;
				for (const auto& prompt : getSystemListView()->getHelpPrompts())
					mLibraryHelpFont->sizeText(prompt.second); // (it makes the letters)
				mWarmDraws = WARM_DRAWS;
			}, this);
		}, this);
	}, this);
}

// The pictures of the first screen of the library are asked for when it is drawn, so it is drawn under the view in front:
// otherwise all of them come while it slides in. Nothing of it is drawn while they are read, they are only given to the GPU,
// one a frame. It is drawn again then, for what asks for more once it knows their sizes
void ViewController::warmLibrary(const Transform4x4f& parentTrans)
{
	if (mSystemListView == nullptr || mWarmDraws == 0 || mTab == TAB_LIBRARY || mTabAnimating)
		return;

	if (mWarmDraws < WARM_DRAWS && (TextureResource::uploadPending() || TextureResource::getQueueSize() != 0))
		return;

	Transform4x4f trans = parentTrans;
	trans.translate(-mSystemListView->getPosition());
	mSystemListView->update(0); // (it decides which of them are seen)
	mSystemListView->render(trans);
	Renderer::setMatrix(parentTrans);
	Renderer::drawRect(0.0f, 0.0f, (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight(), 0x000000FF);

	mWarmDraws--;
}

bool ViewController::homeEnabled()
{
#ifdef __ANDROID__
	return true;
#else
	static const bool enabled = []
	{
		const std::string chosen = Settings::getInstance()->getString("HomeView");
		return chosen.empty() ? Settings::getInstance()->getBool("HomeViewByDefault") : chosen == "on";
	}();
	return enabled;
#endif
}

// Home and Game are built the first time they are asked for, so they follow the theme in use
std::shared_ptr<GuiComponent> ViewController::getTabView(MainTab tab)
{
	switch (tab)
	{
	case TAB_HOME:
		if (!mHomeView)
			mHomeView = std::make_shared<HomeView>(mWindow);
		return mHomeView;

	case TAB_STATS:
		if (!mStatsView)
			mStatsView = std::make_shared<StatsView>(mWindow);
		return mStatsView;

	case TAB_GALLERY:
		if (!mGalleryView)
			mGalleryView = std::make_shared<GalleryView>(mWindow);
		return mGalleryView;

	case TAB_APPS:
		if (!mAppsView)
			mAppsView = std::make_shared<AppsView>(mWindow);
		return mAppsView;

	case TAB_MENU:
		if (!mMenuView)
			mMenuView = std::make_shared<MenuView>(mWindow);
		return mMenuView;

	case TAB_TASK:
		return mTaskView;

	case TAB_GAME:
		if (!mGameView)
			mGameView = std::make_shared<GameView>(mWindow);
		return mGameView;

	default:
		return mCurrentView;
	}
}

static bool sQuietTabs = false; // (the views change with nothing pressed: nothing to sound)

void ViewController::jumpToTab(MainTab tab)
{
	sQuietTabs = true;
	goToTab(tab);
	sQuietTabs = false;
}

void ViewController::startTabTransition(MainTab from, MainTab to)
{
	std::string style = sectionTransitionStyle();
	// (the installer is no step of the menus nor of the library: it always fades)
	if (style != "instant" && (from == TAB_TASK || to == TAB_TASK))
		style = "fade";
	else if (style != "instant" && (overTabs(from) || overTabs(to)))
		style = "slide";
	mTabAnimating = style != "instant";
	mTabStyle = style;
	mFromTab = from;
	mTabProgress = 0;
	if (mTabAnimating && mTabStyle != "slide")
		cancelAnimation(0); // (what a game list fade was doing)
	(void)to;
}

void ViewController::finishTabTransition()
{
	mTabAnimating = false;
	mFadeOpacity = 0;
}

void ViewController::goToTab(MainTab tab)
{
	// the Game view of any other way is the one of the open game, not an info
	if (tab == TAB_GAME && !mShowingInfo && mGameView != nullptr)
		mGameView->setInfoGame(nullptr);

	// (without Home there is nothing but the library, and what is over everything)
	if ((!homeEnabled() && !overTabs(tab)) || (tab == TAB_GAME && !GameSession::isActive() && !mShowingInfo))
		tab = TAB_LIBRARY;

	// (the first time the games are read now: the library comes when they are there, without the move between tabs, as the
	// picture of loading was in front)
	if (tab == TAB_LIBRARY && Library::pending())
	{
		Library::whenReady(mWindow, []
		{
			get()->goToStartLibrary(true);
			get()->goToTab(TAB_LIBRARY);
			get()->finishTabTransition();
		});
		return;
	}

	if (tab == TAB_LIBRARY && !Library::available() && homeEnabled())
	{
		// Stay where we are: the message is the answer to having asked for the library
		explainLibrary(_("OK"), nullptr);

		// (a game that is over would ask for the library again every frame)
		if (mTab == TAB_GAME)
			goToTab(TAB_HOME);

		return;
	}

	if (tab == mTab)
		return;

	if (tab == TAB_LIBRARY)
		makeLibrary();

	auto leaving = getTabView(mTab);
	if (leaving != nullptr)
	{
		leaving->topWindow(false);
		leaving->onHide();
	}

	MainTab previous = mTab;
	mTab = tab;
	Renderer::ScreenSettings::setFullScreenMenus(tab == TAB_MENU);
	startTabTransition(previous, tab);

	// a step deeper (Home, the library, then the rest) is forward, a step out is back, and between the sections of the
	// same depth it is a browse
	if (!sQuietTabs)
	{
		const auto depth = [](MainTab t) { return t == TAB_HOME ? 0 : t == TAB_LIBRARY ? 1 : 2; };
		Sound::navigation(depth(tab) > depth(previous) ? Sound::Nav::Select : depth(tab) < depth(previous) ? Sound::Nav::Back : Sound::Nav::SystemBrowse);
	}

	auto entering = getTabView(tab);
	if (entering != nullptr)
	{
		entering->onShow();
		entering->topWindow(true);
	}

	updateHelpPrompts();
}

// Why there is no library, with the way out (without Retrobox, to say where the ROMs are) and another button
void ViewController::explainLibrary(const std::string& button, const std::function<void()>& func)
{
	Window* window = mWindow;
	if (RomsFolder::available())
		window->pushGui(new GuiMsgBox(window, Library::problem(), _("ROMS FOLDER"), [window] { RomsFolder::choose(window); }, button, func));
	else
		window->pushGui(new GuiMsgBox(window, Library::problem(), button, func));
}

GuiMenu* ViewController::openMenu()
{
	if (!Renderer::ScreenSettings::fullScreenMenusOption())
	{
		auto menu = new GuiMenu(mWindow);
		mWindow->pushGui(menu);
		return menu;
	}

	if (mTab != TAB_MENU)
	{
		mMenuReturn = mTab;
		goToTab(TAB_MENU);
	}
	return std::static_pointer_cast<MenuView>(getTabView(TAB_MENU))->menu();
}

void ViewController::closeMenu()
{
	if (mTab == TAB_MENU)
		goToTab(mMenuReturn == TAB_MENU ? TAB_HOME : mMenuReturn);
}

void ViewController::closeMenus(Window* window)
{
	GuiSettings::closeAll(window);
	get()->closeMenu(); // (what the menus save may have made the view again)
}

void ViewController::openTask(TaskView::Options options)
{
	// (after what asked for it, which can be one of the menus that go away)
	mWindow->postToUiThread([this, options]() mutable
	{
		GuiSettings::closeAll(mWindow);
		menuNavigated();

		if (mTab != TAB_TASK)
			mTaskReturn = mTab;

		auto onClose = options.onClose;
		options.onClose = [this, onClose](int status)
		{
			goToTab(mTaskReturn);
			if (status == TaskView::EXIT_INSTALLED)
				finishTabTransition(); // (what starts now would leave it halfway behind its messages)
			if (onClose)
				onClose(status);
		};

		mTaskView = std::make_shared<TaskView>(mWindow, options);
		mTaskView->setParent(this); // (its help changes with what it does)
		goToTab(TAB_TASK);
		if (mWindow->isFadingFromBlack())
			finishTabTransition(); // (the screen is black already, for the game that needs an emulator: that is the fade)
	});
}

void ViewController::textInput(const char* text)
{
	auto view = getTabView(mTab);
	if (view)
		view->textInput(text);
}

void ViewController::rebuildMenu()
{
	if (mTab != TAB_MENU)
	{
		openMenu();
		return;
	}
	auto view = std::static_pointer_cast<MenuView>(getTabView(TAB_MENU));
	view->rebuild();
}

// Whatever takes the library somewhere (a system, a game list) leaves the other tabs
void ViewController::showLibrary()
{
	if (mTab != TAB_LIBRARY)
		goToTab(TAB_LIBRARY);
}

// The Game view exists while a game is open: when the game is over, it is not left standing there
static int sMenuOrigin = -1;      // the tab the menu was opened from (-1: there is no menu)
static bool sMenuClosed = false;  // the menu went away: the view it came from is to be given back

void ViewController::menuOpened()
{
	if (sInstance != nullptr && sMenuOrigin < 0)
		sMenuOrigin = (int)sInstance->mTab;

	sMenuClosed = false;
}

bool ViewController::inMenu()
{
	return sMenuOrigin >= 0 || (sInstance != nullptr && sInstance->mTab == TAB_MENU);
}

void ViewController::menuClosed()
{
	sMenuClosed = sMenuOrigin >= 0;
}

void ViewController::menuNavigated()
{
	sMenuOrigin = -1;
	sMenuClosed = false;
}

// (the first frame with the views in front and no menu over them)
void ViewController::returnFromMenu()
{
	if (!sMenuClosed || mWindow->peekGui() != this)
		return;

	const MainTab origin = (MainTab)sMenuOrigin;
	sMenuOrigin = -1;
	sMenuClosed = false;

	if (origin != TAB_GAME && origin != mTab)
	{
		jumpToTab(origin);
	}
}

void ViewController::goHomeFromSystem(bool minimizing)
{
	// menus and messages that are over the views (the views are in the stack too, below them)
	const bool covered = mWindow->peekGui() != this;
	GuiSettings::closeAll(mWindow);
	menuNavigated();

	if (minimizing)
		showAfterMinimizing();
	else if (covered)
		goToTab(TAB_HOME);
	else
		pressHome();
}

void ViewController::pressHome()
{
	goToTab(mTab != TAB_HOME ? TAB_HOME : GameSession::isActive() ? TAB_GAME : TAB_LIBRARY);
}

void ViewController::showAfterMinimizing(const std::string& asked)
{
	const std::string section = asked.empty() ? Settings::getInstance()->getString("MinimizedSection") : asked;
	goToTab(section == "home" || !GameSession::isActive() ? TAB_HOME : TAB_GAME);
	finishTabTransition();
}

void ViewController::updateTabs()
{
	if (mTab == TAB_GAME && !GameSession::isActive() && !(mGameView != nullptr && mGameView->isInfo()))
		goToTab(mLaunchOrigin == TAB_HOME ? TAB_HOME : TAB_LIBRARY);
}

bool ViewController::gameInfoEnabled()
{
	return homeEnabled() && Settings::getInstance()->getBool("GameInfo");
}

bool ViewController::pressShowsInfo()
{
	return gameInfoEnabled() && Settings::getInstance()->getBool("GameInfoOnPress");
}

void ViewController::showGameInfo(FileData* game)
{
	if (game == nullptr || !gameInfoEnabled())
		return;

	auto view = std::static_pointer_cast<GameView>(getTabView(TAB_GAME));
	view->setInfoGame(game->getSourceFileData());

	if (mTab != TAB_GAME)
		mInfoReturn = mTab;

	mShowingInfo = true;
	goToTab(TAB_GAME);
	mShowingInfo = false;
}

void ViewController::closeGameInfo()
{
	// the open game is a Game view of its own: back to where the info was asked from
	// (the view is left as it is, it is still seen while it goes: goToTab() makes it the open game again on the way in)
	goToTab(mInfoReturn == TAB_GAME ? TAB_HOME : mInfoReturn);
}

// StartupSection "library" starts where the library is, but not on Android: the home app starts in Home
bool ViewController::startsInHome()
{
#ifdef __ANDROID__
	return true;
#else
	return homeEnabled() && Settings::getInstance()->getString("StartupSection") != "library";
#endif
}

void ViewController::goToStart(bool forceImmediate)
{
	static bool first = true;
	bool home = first && startsInHome();
	first = false;

	if (!Library::available())
	{
		// Nothing to put in the library: the start is Home, and the library explains itself when asked for
		if (homeEnabled())
		{
			jumpToTab(TAB_HOME);
			mTabAnimating = false;
			mFadeOpacity = 0;
		}
		else
		{
			// Without sections the library is the only screen: there is nothing else to start on
			explainLibrary(_("QUIT"), [] { Utils::Platform::quitES(); });
		}
		return;
	}

	goToStartLibrary(forceImmediate);

	if (home)
	{
		settleLibrary();
		jumpToTab(TAB_HOME);
		mTabAnimating = false; // no move at the start
		mFadeOpacity = 0;
	}
}

// The library's first screen is already where it goes: its fade (which moves the camera halfway through) would be cut by the
// one of the tab, leaving the camera elsewhere, and black the first time the library is shown
void ViewController::settleLibrary()
{
	if (mCurrentView != nullptr)
		mCamera.translation() = -mCurrentView->getPosition();
	cancelAnimation(0);
	mFadeOpacity = 0;
}

// Where the camera of the library looks (there is no view of it when there are no games, and an app can still be started)
Vector3f ViewController::libraryPosition() const
{
	return mCurrentView != nullptr ? mCurrentView->getPosition() : Vector3f::Zero();
}

// The library goes back to its first screen (the systems it has changed) behind what is in front, which stays
void ViewController::restartLibrary()
{
	const MainTab tab = mTab;
	goToStart();

	if (mTab != tab)
	{
		settleLibrary();
		jumpToTab(tab);
		finishTabTransition();
	}
}

// While the library has never been in front there is no view of it: its first screen is made in its place, without moving there
void ViewController::makeLibrary()
{
	if (mState.viewing != NOTHING || !Library::available())
		return;

	const MainTab from = mTab;
	mTab = TAB_LIBRARY;
	goToStartLibrary(true);
	settleLibrary();
	mTab = from;
	updateHelpPrompts(); // (it left its own)
}

// The system the library starts on: the one that is asked for in the settings, or the first
SystemData* ViewController::startSystem()
{
	auto requestedSystem = Settings::getInstance()->getString("StartupSystem");
	if (requestedSystem == "lastsystem")
		requestedSystem = Settings::getInstance()->getString("LastSystem");

	if (requestedSystem != "" && requestedSystem != "retropie")
	{
		auto system = SystemData::getSystem(requestedSystem);
		if (system != nullptr && !system->isGroupChildSystem())
			return system;
	}

	return SystemData::getFirstVisibleSystem();
}

void ViewController::goToStartLibrary(bool forceImmediate)
{
	if (Settings::getInstance()->getBool("StartupOnGameList"))
		goToGameList(startSystem(), forceImmediate);
	else
		goToSystemView(startSystem(), forceImmediate);
}

void ViewController::ReloadAndGoToStart()
{
	ViewController::reloadAllGames(mWindow, false, false, [] { ViewController::get()->goToStart(true); });
}

int ViewController::getSystemId(SystemData* system)
{
	int id = 0;
	for (auto sys : SystemData::sSystemVector)
	{
		if (!sys->isVisible())
			continue;

		if (system == sys)
			return id;

		id++;
	}

	return -1;
}

void ViewController::goToSystemView(std::string& systemName, bool forceImmediate, ViewController::ViewMode mode)
{
	auto system = SystemData::getSystem(systemName);
	if (system != nullptr)
	{
		if (mode == ViewController::ViewMode::GAME_LIST)
			goToGameList(system, forceImmediate);
		else
			goToSystemView(system, forceImmediate);
	}
}

void ViewController::goToSystemView(SystemData* system, bool forceImmediate)
{
	showLibrary();
	if (system == nullptr)
		return;

	SystemData* dest = system;

	int systemId = getSystemId(dest);

	if (system->isCollection())
	{
		SystemData* bundle = CollectionSystemManager::get()->getCustomCollectionsBundle();
		if (bundle != nullptr && systemId < 0)
			dest = bundle;
	}

	// Tell any current view it's about to be hidden
	if (mCurrentView)
		mCurrentView->onHide();

	// Realign system view
	auto systemList = getSystemListView();
	systemList->setPosition(systemId * (float)Renderer::getScreenWidth(), systemList->getPosition().y());
	
	// Realign every gamelist views
	for (auto gameList : mGameListViews)
	{
		int id = getSystemId(gameList.first);
		gameList.second->setPosition(id * (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight() * 2);
	}

	// Realign translation
	mCamera.translation().x() = -(systemId * (float)Renderer::getScreenWidth());

	mState.viewing = SYSTEM_SELECT;
	mState.system = dest;

	Scripting::fireEvent("system-selected", dest->getName());

	systemList->goToSystem(dest, false);

	mCurrentView = systemList;

	playViewTransition(forceImmediate);
}

void ViewController::goToNextGameList()
{
	assert(mState.viewing == GAME_LIST);
	SystemData* system = getState().getSystem();
	assert(system);
	Sound::navigation(Sound::Nav::QuickSysSelect);
	goToGameList(system->getNext());
}

void ViewController::goToPrevGameList()
{
	assert(mState.viewing == GAME_LIST);
	SystemData* system = getState().getSystem();
	assert(system);
	Sound::navigation(Sound::Nav::QuickSysSelect);
	goToGameList(system->getPrev());
}

bool ViewController::goToGameList(const std::string& systemName, bool forceImmediate)
{
	auto system = SystemData::getSystem(systemName);
	if (system != nullptr && !system->isGroupChildSystem())
	{
		goToGameList(system, forceImmediate);
		return true;
	}

	return false;
}

void ViewController::goToGameList(SystemData* system, bool forceImmediate)
{
	showLibrary();
	if (system == nullptr)
		return;

	SystemData* destinationSystem = system;
	FolderData* collectionFolder = nullptr;

	if (system->isCollection())
	{
		SystemData* bundle = CollectionSystemManager::get()->getCustomCollectionsBundle();
		if (bundle != nullptr)
		{
			for (auto child : bundle->getRootFolder()->getChildren())
			{
				if (child->getType() == FOLDER && child->getName() == system->getName())
				{
					collectionFolder = (FolderData*)child;
					destinationSystem = bundle;
					break;
				}
			}
		}
	}

	std::shared_ptr<IGameListView> view = getGameListView(destinationSystem);


	if (mState.viewing == SYSTEM_SELECT)
	{
		// move system list
		auto sysList = getSystemListView();
		float offX = sysList->getPosition().x();
		sysList->setPosition(view->getPosition().x(), sysList->getPosition().y());
		offX = sysList->getPosition().x() - offX;
		mCamera.translation().x() -= offX;
	}	
	else if (mState.viewing == GAME_LIST && mState.system != nullptr)
	{
		// Realign current view to center
		auto currentView = getGameListView(mState.system, false);
		if (currentView != nullptr)
		{
			int currentIndex = 0;

			std::vector<std::pair<int, SystemData*>> ids;
			for (auto sys : SystemData::sSystemVector)
			{
				if (sys->isVisible())
				{
					if (sys == destinationSystem)
						currentIndex = ids.size();

					ids.push_back(std::pair<int, SystemData*>(ids.size(), sys));
				}
			}

			if (ids.size() > 2)
			{
				int rotateBy = (ids.size() / 2) - currentIndex;
				if (rotateBy != 0)
				{
					if (rotateBy < 0)
						std::rotate(ids.begin(), ids.begin() - rotateBy, ids.end());
					else
						std::rotate(ids.rbegin(), ids.rbegin() + rotateBy, ids.rend());

					for (auto gameList : mGameListViews)
					{
						for (int idx = 0; idx < ids.size(); idx++)
						{
							if (gameList.first == ids[idx].second)
							{
								gameList.second->setPosition(idx * (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight() * 2);
								break;
							}
						}
					}

					mCamera.translation().x() = -currentView->getPosition().x();
				}
			}
		}
	}	
	
	mState.viewing = GAME_LIST;
	mState.system = destinationSystem;
	
	if (collectionFolder != nullptr)
	{
		ISimpleGameListView* simpleView = dynamic_cast<ISimpleGameListView*>(view.get());
		if (simpleView != nullptr)
			simpleView->moveToFolder(collectionFolder);
	}	

	if (AudioManager::isInitialized())
		AudioManager::getInstance()->changePlaylist(system->getTheme());

	mDeferPlayViewTransitionTo = nullptr;

	if (forceImmediate || Settings::TransitionStyle() == "fade")
	{
		if (mCurrentView)
			mCurrentView->onHide();

		mCurrentView = view;
		playViewTransition(forceImmediate);
	}
	else
	{
		cancelAnimation(0);
		mDeferPlayViewTransitionTo = view;
	}
}

void ViewController::playViewTransition(bool forceImmediate)
{
	if (mCurrentView)
		mCurrentView->onShow();

	Vector3f target(Vector3f::Zero());
	if(mCurrentView)
		target = mCurrentView->getPosition();

	// no need to animate, we're not going anywhere (probably goToNextGamelist() or goToPrevGamelist() when there's only 1 system)
	if(target == -mCamera.translation() && !isAnimationPlaying(0))
		return;

	std::string transition_style = Settings::TransitionStyle();

	// check <theme defaultTransition> value
	if ((transition_style.empty() || transition_style == "auto") && getState().system != nullptr && getState().system->getTheme() != nullptr)
	{
		auto defaultTransition = getState().system->getTheme()->getDefaultTransition();
		if (!defaultTransition.empty() && defaultTransition != "auto")
			transition_style = defaultTransition;
	}

	if (Settings::animationsOff())
		transition_style = "instant";

	if (transition_style == "fade & slide")
		transition_style = "slide";

	if(transition_style == "fade")
	{
		// fade
		// stop whatever's currently playing, leaving mFadeOpacity wherever it is
		cancelAnimation(0);

		auto fadeFunc = [this](float t) {
			mFadeOpacity = Math::lerp(0, 1, t);
		};

		const static int FADE_DURATION = 240; // fade in/out time
		const static int FADE_WAIT = 320; // time to wait between in/out
		setAnimation(new LambdaAnimation(fadeFunc, FADE_DURATION), 0, [this, fadeFunc, target] {
			this->mCamera.translation() = -target;
			updateHelpPrompts();
			setAnimation(new LambdaAnimation(fadeFunc, FADE_DURATION), FADE_WAIT, nullptr, true);
		});

		// fast-forward animation if we're partway faded
		if(target == -mCamera.translation())
		{
			// not changing screens, so cancel the first half entirely
			advanceAnimation(0, FADE_DURATION);
			advanceAnimation(0, FADE_WAIT);
			advanceAnimation(0, FADE_DURATION - (int)(mFadeOpacity * FADE_DURATION));
		}
		else
			advanceAnimation(0, (int)(mFadeOpacity * FADE_DURATION));		
	} 
	else if (transition_style == "slide" || transition_style == "auto")
	{
		// slide or simple slide
		setAnimation(new MoveCameraAnimation(mCamera, target));
		updateHelpPrompts(); // update help prompts immediately
	} 
	else
	{		
		// instant
		setAnimation(new LambdaAnimation([this, target](float)
		{
			this->mCamera.translation() = -target;
		}, 1));

		updateHelpPrompts();
	}
}

void ViewController::onFileChanged(FileData* file, FileChangeType change)
{
	GalleryView::libraryChanged();

	// (Home and the apps draw pictures of the files: a scrape of SteamGridDB changes them)
	if (change == FILE_METADATA_CHANGED)
	{
		HomeView::invalidate(false);
		AppsView::invalidate();
	}

	if (mGameListViews.empty())
		return;

	std::string key = file->getFullPath();
	auto sourceSystem = file->getSourceFileData()->getSystem();

	auto it = mGameListViews.find(sourceSystem);
	if (it != mGameListViews.cend())
		it->second->onFileChanged(file, change);
	else
	{
		// System is in a group ?
		for (auto gameListView : mGameListViews)
		{
			if (gameListView.first->isGroupSystem() && gameListView.first->getRootFolder()->FindByPath(key))
			{
				gameListView.second->onFileChanged(file, change);
				break;
			}
		}
	}

	for (auto collection : CollectionSystemManager::get()->getAutoCollectionSystems())
	{		
		auto cit = mGameListViews.find(collection.second.system);
		if (cit != mGameListViews.cend() && collection.second.system->getRootFolder()->FindByPath(key))
			cit->second->onFileChanged(file, change);
	}

	for (auto collection : CollectionSystemManager::get()->getCustomCollectionSystems())
	{
		auto cit = mGameListViews.find(collection.second.system);
		if (cit != mGameListViews.cend() && collection.second.system->getRootFolder()->FindByPath(key))
			cit->second->onFileChanged(file, change);
	}
}

bool ViewController::doLaunchGame(FileData* game, LaunchGameOptions options)
{
	if (mCurrentView) mCurrentView->onHide();

	// Silence TTS when launching a game
	TextToSpeech::getInstance()->say(" ");

	const bool launched = game->launchGame(mWindow, options);

	// it did not start: the screen and the music are back
	if (!launched)
	{
		mWindow->releaseBlack();
		if (!AudioManager::getInstance()->isMusicAllowed())
			resumeMusic();
	}

	return launched && game->getSourceFileData()->getSystemName() == "windows_installers";
}

static const int RETURN_HOLD = 250;

// Home mode, a game is running and another one is asked for: quit the first (without blocking
// ES) and start the second when it is over. The new game is kept by its system and path: the
// lists are rebuilt when the first one ends.
void ViewController::askToReplaceRunningGame(FileData* game, LaunchGameOptions options, Vector3f center, Vector2f targetSize, bool allowCheckLaunchOptions)
{
	FileData* source = game->getSourceFileData();
	const std::string systemName = source->getSystemName();
	const std::string path = source->getPath();
	const std::string newName = source->getName();

	// the state the new game starts from is not the lists' to lend once they are rebuilt
	std::shared_ptr<SaveState> state;
	if (options.saveStateInfo != nullptr)
		state = std::make_shared<SaveState>(*options.saveStateInfo);

	options.saveStateInfo = nullptr;

	const std::string text = Utils::String::format(_("Close %s and start %s?").c_str(), GameSession::runningGameName().c_str(), newName.c_str());

	mWindow->pushGui(new GuiMsgBox(mWindow, text,
		_("YES"), [this, systemName, path, options, state, center, targetSize, allowCheckLaunchOptions]() mutable
		{
			Window* window = mWindow;

			auto next = [systemName, path, options, state, center, targetSize, allowCheckLaunchOptions]() mutable
			{
				ViewController* controller = ViewController::get();
				if (controller == nullptr)
					return;

				FileData* found = GameSession::findGame(systemName, path);
				if (found == nullptr)
				{
					controller->mWindow->pushGui(new GuiMsgBox(controller->mWindow, _("IT IS NOT AVAILABLE"), _("OK"), nullptr, ICON_ERROR));
					return;
				}

				options.saveStateInfo = state.get();
				controller->launch(found, options, center, targetSize, allowCheckLaunchOptions);
			};

			auto failed = [window]
			{
				window->pushGui(new GuiMsgBox(window, _("IT COULD NOT BE CLOSED"), _("OK"), nullptr, ICON_ERROR));
			};

			if (!GameSession::quitThen(next, failed))
				next(); // it ended while the question was open
		},
		_("NO"), nullptr));
}

// How long the screen stays black if the game's window does not take the focus
static const int LAUNCH_BLACK_TIMEOUT = 10000;

// The music of ES plays again (it was off while a game was open)
void ViewController::resumeMusic()
{
	if (!AudioManager::isInitialized())
		return;

	AudioManager::getInstance()->allowMusic(true);
	playMusic(true);
}

void ViewController::onGameSessionFinished(FileData* game, bool reshow)
{
	GuiLaunchScreen::close();
	mWindow->releaseBlack(); // a game that did not get to show up
	GuiComponent::isLaunchTransitionRunning = false;
	mLockInput = false;

	if (reshow)
		onShow();

	if (game != nullptr)
		onFileChanged(game, FILE_METADATA_CHANGED);
}

// Complete the UI side of a launch after the game session has been finalized.
// This is still called synchronously; a future asynchronous session must first
// arrange safe ownership of the controller and game before invoking it later.
void ViewController::finishLaunchTransition(FileData* game, bool reloadGames, LaunchReturnStyle style,
	const Transform4x4f& originalCamera, const Vector3f& center, float zoom)
{
	if (reloadGames)
	{
		GuiComponent::isLaunchTransitionRunning = false;
		Window* window = mWindow;
		reloadAllGames(window);
		return;
	}

	if (style == LaunchReturnStyle::Popup)
	{
#ifndef __ANDROID__ // (the game is not over but on its way: it is black until it takes the screen)
		mWindow->releaseBlack();
#endif
		GuiComponent::isLaunchTransitionRunning = false;
		mLockInput = false;
		onShow();
	}
	else
	{
		auto finished = [this] {
			GuiComponent::isLaunchTransitionRunning = false;
			mLockInput = false;
			mWindow->closeSplashScreen();
		};

		if (style == LaunchReturnStyle::Fade)
		{
			auto fade = [this](float t) { mFadeOpacity = Math::lerp(0.0f, 1.0f, t); };
			setAnimation(new LambdaAnimation(fade, 800), 0, finished, true, 3);
		}
		else
		{
			const int duration = style == LaunchReturnStyle::Slide ? 600 : 10;
			const int hold = style == LaunchReturnStyle::Slide ? RETURN_HOLD : 0;
			setAnimation(new LaunchAnimation(mCamera, originalCamera, mFadeOpacity, center, duration, zoom), hold, finished, true, 3);
		}
	}

	onFileChanged(game, FILE_METADATA_CHANGED);
}

bool ViewController::checkLaunchOptions(FileData* game, LaunchGameOptions options, Vector3f center, Vector2f targetSize)
{
#ifdef _RPI_
	if (Settings::getInstance()->getBool("VideoOmxPlayer") && mCurrentView)
		mCurrentView->onHide();
#endif

	if (!game->isExtensionCompatible())
	{
		auto gui = new GuiMsgBox(mWindow, _("Warning: the emulator/core currently set does not support this game's file format.\nDo you want to launch it anyway?"),
			_("YES"), [this, game, options, center, targetSize] { launch(game, options, center, targetSize, false); },
			_("NO"), nullptr, ICON_ERROR);

		mWindow->pushGui(gui);
		return false;
	}

	return true;
}

bool ViewController::hasMissingBios(FileData* game)
{
	if (!Settings::getInstance()->getBool("CheckBiosesAtLaunch") || !ApiSystem::getInstance()->isScriptingSupported(ApiSystem::ScriptId::BIOSINFORMATION))
		return false;

	auto bios = ApiSystem::getInstance()->getBiosInformations(game->getSourceFileData()->getSystem()->getName());
	auto systemName = game->getSystem()->getName();
	auto it = std::find_if(bios.cbegin(), bios.cend(), [&systemName](const BiosSystem& x) { return x.name == systemName; });
	if (it == bios.cend())
		return false;

	return std::find_if(it->bios.cbegin(), it->bios.cend(), [](const BiosFile& x) { return x.status == "MISSING"; }) != it->bios.cend();
}

void ViewController::promptMissingBios(FileData* game, LaunchGameOptions options, Vector3f center, Vector2f targetSize)
{
	// Reset local coordinates before retrying the launch.
	center -= libraryPosition();

	mWindow->pushGui(new GuiMsgBox(mWindow, _("Warning: the system has missing BIOS file(s) and the game may not work correctly.\nDo you want to launch it anyway?"),
		_("YES"), [this, game, options, center, targetSize] { launch(game, options, center, targetSize, false); },
		_("NO"), nullptr, ICON_ERROR));
}

// textures are dropped while a game runs and fade back in, so stay zoomed until the view is drawn again

void ViewController::launch(FileData* game, LaunchGameOptions options, Vector3f center, Vector2f targetSize, bool allowCheckLaunchOptions)
{
#ifdef __ANDROID__
	// An installed app is started and forgotten: no transition, no session and no library view behind it
	if (game != nullptr && !AndroidApps::componentOf(game).empty())
	{
		if (!AndroidApps::launch(game))
			mWindow->pushGui(new GuiMsgBox(mWindow, _("THE APP COULD NOT BE STARTED"), _("OK"), nullptr));
		return;
	}
#endif

	// Check before downloads, save synchronization, or transition animations.
	// The game that runs is gone back to, not launched again (unless it is not there any more: then it is over)
	if (game != nullptr && GameSession::isRunningGame(game) && GameSession::resume())
		return;

	// The active session must finish before another launch starts.
	if (game != nullptr && GameSession::isActive() && GameSession::canClose())
	{
		askToReplaceRunningGame(game, options, center, targetSize, allowCheckLaunchOptions);
		return;
	}

	if (FileData::GetRunningGame() != nullptr)
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("CLOSE WHAT IS OPEN FIRST"), _("OK"), nullptr));
		return;
	}

	// The game's emulator is offered to be installed when it is missing, or to be updated (L1+R1, or
	// Ctrl+Shift, held within chordTime): the game is not launched now, and it is once the emulator got installed.
	// Asked once the screen is already going black: asking takes a moment
	auto offerEmulator = [&](int chordTime) -> bool
	{
		static bool offered = false;
		if (offered || game == nullptr || game->getType() != GAME || game->isRemote())
			return false;

		// (an entry of emuconfig, ares.menu, opens an emulator alone: its name is the file's, as the launcher reads it)
		std::string emulator = game->getEmulator(true);
		if (Utils::FileSystem::getLowerExtension(game->getPath()) == ".menu")
		{
			emulator = Utils::FileSystem::getStem(game->getPath());
			emulator = emulator.substr(0, emulator.find('_'));
		}

		return EmulatorUpdate::handleLaunch(mWindow, emulator, chordTime, [this, game, options, center, targetSize, allowCheckLaunchOptions](bool installed)
		{
			if (!installed)
			{
				resumeMusic();
				return;
			}

			if (AudioManager::isInitialized())
				AudioManager::getInstance()->allowMusic(true); // (nothing plays until the launch stops it again)
			offered = true;
			launch(game, options, center, targetSize, allowCheckLaunchOptions);
			offered = false;
		});

	};

	// RomM game not downloaded yet : download it, then launch it the same way
	if (game != nullptr && game->getType() == GAME && game->isRemote())
	{
		GuiRommDownload::downloadThenRun(mWindow, game, [this, game, options, center, targetSize, allowCheckLaunchOptions]
		{
			launch(game, options, center, targetSize, allowCheckLaunchOptions);
		});
		return;
	}

	// RomM: missing BIOS files available on the server are downloaded before ES checks them
	if (allowCheckLaunchOptions && Romm::shouldCheckBiosAtLaunch(game))
	{
		GuiRommDownload::checkBiosThenRun(mWindow, game, [this, game, options, center, targetSize, allowCheckLaunchOptions]
		{
			launch(game, options, center, targetSize, allowCheckLaunchOptions);
		});
		return;
	}

	// RomM: sync the saves first
	if (allowCheckLaunchOptions && game != nullptr && game->getType() == GAME && !Romm::RommSaves::consumeChecked(game->getSourceFileData()->getPath()))
	{
		Romm::SaveJob job;
		if (Romm::RommSaves::prepare(game, job))
		{
			bool hardcore = job.hardcore;
			GuiRommSaves::checkThenRun(mWindow, game, [this, game, options, center, targetSize, allowCheckLaunchOptions, hardcore]
			{
				// States the sync brought are offered now (not in hardcore)
				if (options.saveStateInfo == nullptr && !hardcore && SaveStateRepository::isEnabled(game))
				{
					SaveStateRepository* repository = game->getSourceFileData()->getSystem()->getSaveStateRepository();
					repository->refresh();

					if (game->getCurrentGameSetting("savestates") == "2" && repository->hasSaveStates(game))
					{
						Romm::RommSaves::consumeChecked(game->getSourceFileData()->getPath());
						mWindow->pushGui(new GuiSaveState(mWindow, game, [this, game, options, center, targetSize, allowCheckLaunchOptions](SaveState* state)
						{
							LaunchGameOptions withState = options;
							withState.saveStateInfo = state;
							Romm::RommSaves::markChecked(game->getSourceFileData()->getPath());
							launch(game, withState, center, targetSize, allowCheckLaunchOptions);
						}));
						return;
					}
				}

				launch(game, options, center, targetSize, allowCheckLaunchOptions);
			});
			return;
		}
	}

	// RomM: hardcore session on a softcore save
	if (allowCheckLaunchOptions && game != nullptr && game->getType() == GAME &&
		GuiRommSaves::confirmHardcore(mWindow, game, [this, game, options, center, targetSize, allowCheckLaunchOptions]
		{
			launch(game, options, center, targetSize, allowCheckLaunchOptions);
		}))
		return;

	if (targetSize.x() <= 0 || targetSize.y() <= 0)
	{
		auto view = dynamic_cast<IGameListView*>(mCurrentView.get());
		auto cursor = view != nullptr ? view->getCursor() : nullptr;
		if (cursor != nullptr && cursor->getSourceFileData() == game->getSourceFileData())
			center = view->getLaunchTarget(&targetSize);
	}

	if (allowCheckLaunchOptions && !checkLaunchOptions(game, options, center, targetSize))
		return;

	if(game->getType() != GAME)
	{
		LOG(LogError) << "tried to launch something that isn't a game";
		return;
	}

	if (game->getSourceFileData()->getSystem()->hasPlatformId(PlatformIds::IMAGEVIEWER))
	{
		auto ext = Utils::FileSystem::getLowerExtension(game->getPath());

		if (Utils::FileSystem::isVideo(game->getPath()))
			GuiVideoViewer::playVideo(mWindow, game->getPath());
		else if (ext == ".pdf")
			GuiImageViewer::showPdf(mWindow, game->getPath());
		else if (ext == ".cbz")
			GuiImageViewer::showCbz(mWindow, game->getPath());
		else if (!Utils::FileSystem::isAudio(game->getPath()))
		{
			auto gameImage = game->getImagePath();
			if (Utils::FileSystem::exists(gameImage))
			{
				auto imgViewer = new GuiImageViewer(mWindow);

				for (auto sibling : game->getParent()->getChildrenListToDisplay())
					imgViewer->add(sibling->getImagePath());

				imgViewer->setCursor(gameImage);
				mWindow->pushGui(imgViewer);
			}
		}
		return;
	}

	if (!SystemConf::getInstance()->getBool("global.netplay") || ApiSystem::getInstance()->getIpAddress() == "NOT CONNECTED" || !game->isNetplaySupported())
		options.netPlayMode = DISABLED;
	else if (options.netPlayMode == DISABLED && Settings::getInstance()->getBool("NetPlayAutomaticallyCreateLobby"))
		options.netPlayMode = SERVER;
	
	// stop zooming once the game art fills the screen, keeping its aspect ratio
	float zoom = 1.0f;
	if (targetSize.x() > 0 && targetSize.y() > 0)
		zoom = Math::clamp(Math::min(Renderer::getScreenWidth() / targetSize.x(), Renderer::getScreenHeight() / targetSize.y()), 1.0f, 4.25f);

	makeLibrary(); // (a tile of Home can be started before the library was ever in front)

	Transform4x4f origCamera = mCamera;
	origCamera.translation() = -libraryPosition();

	center += libraryPosition();

	// Ask before starting the transition; accepting then launches it exactly once.
	if (allowCheckLaunchOptions && hasMissingBios(game))
	{
		promptMissingBios(game, options, center, targetSize);
		return;
	}

	// (a game launched from Home gives Home back when it is over, even if its Game view was the last place)
	mLaunchOrigin = (mTab == TAB_HOME || mTab == TAB_APPS) ? TAB_HOME : TAB_LIBRARY;

	stopAnimation(1); // make sure the fade in isn't still playing
	mWindow->stopNotificationPopups(); // make sure we disable any existing info popup

	// The music is off from when a game is opened to when it is over, whatever is done first (its emulator is installed)
	if (AudioManager::isInitialized())
		AudioManager::getInstance()->fadeOutAndHold(MUSIC_FADE_OUT_MS);

	// The screen fades to black and waits there, instead of zooming into the game art or
	// fading out. ES shows up from black when the window gets the focus back (see Window).
	// Picking one of the old styles as the game transition explicitly keeps them working.
	{
		const std::string popupStyle = Settings::GameTransitionStyle();

		// Home mode always uses the popup: the other styles are built around a game that blocks ES
		const bool home = GameSession::homeModeFor(game);
		if (home || popupStyle.empty() || popupStyle == "auto" || popupStyle == "popup")
		{
			mLockInput = true;
			GuiComponent::isLaunchTransitionRunning = true;

			// the launch may block the UI thread until the game is over: the fade is drawn first
			mWindow->fadeToBlackNow(LAUNCH_BLACK_TIMEOUT);

			// there is something to do first (an install, an update): ES comes back from the black
			if (offerEmulator(Settings::getInstance()->getInt("UpdateChordTime")))
			{
				GuiComponent::isLaunchTransitionRunning = false;
				mLockInput = false;
				mWindow->fadeFromBlack(sectionTransitionStyle() == "instant" ? 1.0f : 0.0f);
				mWindow->normalizeNextUpdate();
				return;
			}

			const bool reloadGames = doLaunchGame(game, options);

			// (the game of an emulator of Android is not a process of this app: the launch ends as any other)
			if (GameSession::isProcessSession())
			{
				// Home mode: the game runs on its own, ES stays alive behind it. The black stays
				// until the game takes the focus (or lifts after a while if it does not) and the end
				// of the launch is handled by onGameSessionFinished.
				if (reloadGames)
					GameSession::deferReload(mWindow, false, false);

				// the lists show which game runs
				onFileChanged(game, FILE_SORTED);

				GuiComponent::isLaunchTransitionRunning = false;
				mLockInput = false;
				mWindow->normalizeNextUpdate();
				return;
			}

			finishLaunchTransition(game, reloadGames, LaunchReturnStyle::Popup, origCamera, center, zoom);

			mWindow->normalizeNextUpdate();
			return;
		}
	}

	if (offerEmulator(0))
		return;

	mLockInput = true;

	GuiComponent::isLaunchTransitionRunning = true;
		
	std::string transition_style = Settings::GameTransitionStyle();
	if (transition_style.empty() || transition_style == "auto")
		transition_style = Settings::TransitionStyle();
	
	if (Settings::animationsOff())
		transition_style = "instant";

	if(transition_style == "auto")
		transition_style = "fast slide";

	if (transition_style == "fade & slide")
		transition_style = "slide";

	bool keepSplash = true;
#ifndef _WIN32
	// the slide ends zoomed on the game art, which stays on screen until the emulator covers it
	keepSplash = (transition_style != "slide" && transition_style != "fast slide") || zoom <= 1.0f;
#endif
	if (!Settings::getInstance()->getBool("HideWindow") && keepSplash)
		mWindow->setCustomSplashScreen(game->getImagePath(), game->getName(), game);

	// Workaround, the grid scale has problems when sliding giving bad effects
	//if (transition_style == "slide" && mCurrentView->isKindOf<GridGameListView>())
		//transition_style = "fade";

	if (transition_style == "fade" || transition_style == "fast fade")
	{
		int fadeDuration = (transition_style == "fast fade") ? 400 : 800; // Halve the duration for fast fade
		// fade out, launch game, fade back in
		auto fadeFunc = [this](float t) { mFadeOpacity = Math::lerp(0.0f, 1.0f, t); };

		setAnimation(new LambdaAnimation(fadeFunc, fadeDuration), 0, [this, game, options]
		{
			const bool reloadGames = doLaunchGame(game, options);
			finishLaunchTransition(game, reloadGames, LaunchReturnStyle::Fade, mCamera, Vector3f::Zero(), 1.0f);
		});
	} 
	else if (transition_style == "slide" || transition_style == "fast slide")
	{
		int slideDuration = (transition_style == "fast slide") ? 750 : 1500; // Halve the duration for fast slide
		// move camera to zoom in on center + fade out, launch game, come back in
		setAnimation(new LaunchAnimation(mCamera, mFadeOpacity, center, slideDuration, zoom), 0, [this, origCamera, center, zoom, game, options]
		{			
			const bool reloadGames = doLaunchGame(game, options);
			finishLaunchTransition(game, reloadGames, LaunchReturnStyle::Slide, origCamera, center, zoom);
		});
	} 
	else // instant
	{			
		setAnimation(new LaunchAnimation(mCamera, mFadeOpacity, center, 10, zoom), 0, [this, origCamera, center, zoom, game, options]
		{			
			const bool reloadGames = doLaunchGame(game, options);
			finishLaunchTransition(game, reloadGames, LaunchReturnStyle::Instant, origCamera, center, zoom);
		});
	}

	mWindow->normalizeNextUpdate(); // Ensure the beginning of the animation plays
}

void ViewController::removeGameListView(SystemData* system)
{
	//if we already made one, return that one
	auto exists = mGameListViews.find(system);
	if(exists != mGameListViews.cend())
	{
		exists->second.reset();
		mGameListViews.erase(system);
	}
}

std::shared_ptr<IGameListView> ViewController::getGameListView(SystemData* system, bool loadIfnull, const std::function<void()>& createAsPopupAndSetExitFunction)
{
	if (createAsPopupAndSetExitFunction == nullptr)
	{
		//if we already made one, return that one
		auto exists = mGameListViews.find(system);
		if (exists != mGameListViews.cend())
			return exists->second;

		if (!loadIfnull)
			return nullptr;

		system->setUIModeFilters();
		system->updateDisplayedGameCount();
	}

	//if we didn't, make it, remember it, and return it
	std::shared_ptr<IGameListView> view;

	bool themeHasGamecarouselView = system->getTheme()->hasView("gamecarousel");
	bool themeHasVideoView = system->getTheme()->hasView("video");
	bool themeHasGridView = system->getTheme()->hasView("grid");

	//decide type
	GameListViewType selectedViewType = AUTOMATIC;
	bool allowDetailedDowngrade = false;
	bool forceView = false;

	std::string viewPreference = Settings::getInstance()->getString("GamelistViewStyle");
	if (!system->getTheme()->hasView(viewPreference))
		viewPreference = "automatic";

	std::string customThemeName;
	Vector2f gridSizeOverride = Vector2f::parseString(Settings::getInstance()->getString("DefaultGridSize"));
	if (viewPreference != "automatic" && !system->getSystemViewMode().empty() && system->getTheme()->hasView(system->getSystemViewMode()) && system->getSystemViewMode() != viewPreference)
		gridSizeOverride = Vector2f(0, 0);

	Vector2f bySystemGridOverride = system->getGridSizeOverride();
	if (bySystemGridOverride != Vector2f(0, 0))
		gridSizeOverride = bySystemGridOverride;

	if (!system->getSystemViewMode().empty() && system->getTheme()->hasView(system->getSystemViewMode()))
	{
		viewPreference = system->getSystemViewMode();
		forceView = true;
	}

	if (viewPreference == "automatic")
	{
		auto defaultView = system->getTheme()->getDefaultView();
		if (!defaultView.empty() && system->getTheme()->hasView(defaultView))
			viewPreference = defaultView;
	}

	viewPreference = system->getTheme()->usableView(viewPreference);
	if (system->getTheme()->isCustomView(viewPreference))
	{
		auto baseClass = system->getTheme()->getCustomViewBaseType(viewPreference);
		if (!baseClass.empty()) // this is a customView
		{
			customThemeName = viewPreference;
			viewPreference = baseClass;
		}
	}

	if (viewPreference.compare("basic") == 0)
		selectedViewType = BASIC;
	else if (viewPreference.compare("detailed") == 0)
	{
		auto defaultView = system->getTheme()->getDefaultView();
		if (!defaultView.empty() && system->getTheme()->hasView(defaultView) && defaultView != "detailed")
			allowDetailedDowngrade = true;

		selectedViewType = DETAILED;
	}
	else if (themeHasGridView && viewPreference.compare("grid") == 0)
		selectedViewType = GRID;
	else if (themeHasVideoView && viewPreference.compare("video") == 0)
		selectedViewType = VIDEO;
	else if (themeHasGamecarouselView && viewPreference.compare("gamecarousel") == 0)
		selectedViewType = GAMECAROUSEL;

	if (!forceView && (selectedViewType == AUTOMATIC || allowDetailedDowngrade))
	{
		selectedViewType = BASIC;

		if (system->getTheme()->getDefaultView() != "basic")
		{
			std::vector<FileData*> files = system->getRootFolder()->getFilesRecursive(GAME | FOLDER);
			for (auto it = files.cbegin(); it != files.cend(); it++)
			{
				if (!allowDetailedDowngrade && themeHasVideoView && !(*it)->getVideoPath().empty())
				{
					selectedViewType = VIDEO;
					break;
				}
				else if (!(*it)->getThumbnailPath().empty())
				{
					selectedViewType = DETAILED;

					if (!themeHasVideoView)
						break;
				}
			}
		}
	}

	// Create the view
	switch (selectedViewType)
	{
		case VIDEO:
			view = std::shared_ptr<IGameListView>(new VideoGameListView(mWindow, system->getRootFolder()));
			break;
		case DETAILED:
			view = std::shared_ptr<IGameListView>(new DetailedGameListView(mWindow, system->getRootFolder()));
			break;
		case GRID:
			view = std::shared_ptr<IGameListView>(new GridGameListView(mWindow, system->getRootFolder(), system->getTheme(), customThemeName, gridSizeOverride));
			break;
		case GAMECAROUSEL:
			view = std::shared_ptr<IGameListView>(new CarouselGameListView(mWindow, system->getRootFolder()));
			break;
		default:
			view = std::shared_ptr<IGameListView>(new BasicGameListView(mWindow, system->getRootFolder()));
			break;
	}

	if (selectedViewType != GRID)
	{
		// GridGameListView theme needs to be loaded before populating.

		if (!customThemeName.empty())
			view->setThemeName(customThemeName);

		view->setTheme(system->getTheme());
	}

	ISimpleGameListView* simpleListView = dynamic_cast<ISimpleGameListView*>(view.get());

	if (createAsPopupAndSetExitFunction != nullptr && simpleListView != nullptr)
	{
		if (mCurrentView)
		{
			mCurrentView->onHide();
			view->setPosition(mCurrentView->getPosition());
		}

		simpleListView->setPopupContext(view, mCurrentView, system->getIndex(true)->getTextFilter(), createAsPopupAndSetExitFunction);

		mCurrentView = view;
		mCurrentView->onShow();
		mCurrentView->topWindow(true);
	}
	else
	{
		int id = getSystemId(system);
		view->setPosition(id * (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight() * 2);

		addChild(view.get());
		mGameListViews[system] = view;
	}

	return view;
}

std::shared_ptr<SystemView> ViewController::getSystemListView()
{
	//if we already made one, return that one
	if(mSystemListView)
		return mSystemListView;

	mSystemListView = std::shared_ptr<SystemView>(new SystemView(mWindow));
	addChild(mSystemListView.get());
	mSystemListView->setPosition(0, (float)Renderer::getScreenHeight());
	return mSystemListView;
}

void ViewController::changeVolume(int increment)
{
	int newVal = VolumeControl::getInstance()->getVolume() + increment;
	if (newVal > 100)
		newVal = 100;
	if (newVal < 0)
		newVal = 0;

	VolumeControl::getInstance()->setVolume(newVal);
#if !WIN32
	SystemConf::getInstance()->set("audio.volume", std::to_string(VolumeControl::getInstance()->getVolume()));
#endif
}

bool ViewController::input(InputConfig* config, Input input)
{
	// the controllers on the screen light up with their buttons
	if (mStatusBar != nullptr)
		mStatusBar->input(config, input);

	if (mLockInput)
		return true;

	// (the keyboard is for the command)
	if (mTab == TAB_TASK)
		return mTaskView->input(config, input);

	// If we receive a button pressure for a non configured joystick, suggest the joystick configuration
	if (!config->isConfigured() && (config->getDeviceId() == DEVICE_KEYBOARD || input.type == TYPE_BUTTON || input.type == TYPE_HAT))
	{
		mWindow->pushGui(new GuiDetectDevice(mWindow));
		return true;
	}

	if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_F1 && UIModeController::getInstance()->isUIModeFull() && ApiSystem::hasFileManager())
	{
		ApiSystem::launchFileManager();
		return true;
	}

	if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_F5)
	{
		mWindow->render();
		
		FileSorts::reset();
		ResourceManager::getInstance()->unloadAll();
		ResourceManager::getInstance()->reloadAll();

		ViewController::get()->reloadAll(mWindow);
		mWindow->closeSplashScreen();
		return true;
	}

	if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_F3)
		{
			Settings::getInstance()->setBool("TTS", TextToSpeech::getInstance()->toogle());
			Settings::getInstance()->saveFile();
		}

	// (Ctrl+Shift+G)
	if (config->getDeviceId() == DEVICE_KEYBOARD && input.value && input.id == SDLK_g && SDL_GetModState() & KMOD_CTRL && SDL_GetModState() & KMOD_SHIFT && GuiPlayers::isAvailable())
	{
		GuiPlayers::open(mWindow);
		return true;
	}

	auto view = getTabView(mTab);

	// (inside the menu, the menu itself takes it)
	if (config->isMappedTo(BUTTON_MENU, input) && input.value != 0 && mTab != TAB_MENU)
	{
		openMenu();
		return true;
	}

	if (config->isMappedTo(BUTTON_OPTIONS, input) && input.value != 0)
	{
		auto options = dynamic_cast<OptionsView*>(view.get());
		if (options != nullptr && options->hasOptions())
		{
			options->openOptions();
			if (auto menu = dynamic_cast<GuiSettings*>(mWindow->peekGui()))
				menu->animateIn();
			return true;
		}
	}

	// Next song
	if ((((mTab != TAB_LIBRARY || mState.viewing != GAME_LIST) && config->isMappedTo("l3", input)) || config->isMappedTo("r3", input)) && input.value != 0)
	{		
		AudioManager::getInstance()->playRandomMusic(false);
		return true;
	}

#ifndef __ANDROID__ // (on Android the volume is the one of the system, with its buttons)
	if (Settings::getInstance()->getBool("RightStickVolume"))
	{
		if (config->isMappedTo("joystick2up", input) && input.value != 0)
		{
			changeVolume(5);
			return true;
		}

		if (config->isMappedTo("joystick2up", input, true) && input.value != 0)
		{
			changeVolume(-5);
			return true;
		}
	}
#endif

//	if(UIModeController::getInstance()->listen(config, input))	// check if UI mode has changed due to passphrase completion
//		return true;

	if (view)
		return view->input(config, input);

	return false;
}

bool ViewController::lightScreen() const
{
	if (mTab == TAB_GAME && mGameView != nullptr && mWindow->peekGui() == this)
		return mGameView->lightBackground();

	GuiComponent* top = mWindow->peekGui();
	if (mTab != TAB_HOME || mHomeView == nullptr || (top != nullptr && top != this && top->isPage()))
		return lightScheme();

	return mHomeView->lightBackground() && top == this; // (what comes over Home and is not a page darkens it)
}

MainScreen ViewController::getScreen() const
{
	switch (getContextTab())
	{
	case TAB_LIBRARY: return SCREEN_LIBRARY;
	case TAB_GAME: return SCREEN_GAME;
	case TAB_STATS: return SCREEN_STATS;
	case TAB_GALLERY: return SCREEN_GALLERY;
	case TAB_APPS: return SCREEN_APPS;
	default: break;
	}

	return SCREEN_HOME;
}

// (what hangs below Home just goes back to it: nothing else to close)
void ViewController::closeScreen()
{
}

void ViewController::update(int deltaTime)
{
	returnFromMenu();

	mSize = Vector2f(Renderer::getScreenWidth(), Renderer::getScreenHeight());

	// the frontend draws the controllers, battery, network and clock itself on the main screens (not the themes)
	mWindow->setStatusHidden(homeEnabled());

	updateTabs();

#ifdef __ANDROID__
	AndroidApps::update();
#endif

	// only what is seen moves (the library behind another section stays as it was left)
	if (auto view = getTabView(mTab))
		view->update(deltaTime);

	if (mTabAnimating)
	{
		// the one that goes out keeps moving while it does
		if (mFromTab != mTab)
			if (auto view = getTabView(mFromTab))
				view->update(deltaTime);

		// (the time that has gone)
		mTabProgress += std::min(deltaTime, SECTION_FRAME_MAX);
		if (mTabStyle == "slide")
		{
			if (mTabProgress >= SECTION_SLIDE_TIME)
				mTabAnimating = false;
		}
		else
		{
			mFadeOpacity = sectionFadeOpacity(mTabProgress);
			if (mTabProgress >= SECTION_FADE_OUT + SECTION_FADE_WAIT + SECTION_FADE_IN)
			{
				mTabAnimating = false;
				mFadeOpacity = 0;
			}
		}
	}

	updateSelf(deltaTime);

	if (mDeferPlayViewTransitionTo != nullptr)
	{
		if (mCurrentView)
			mCurrentView->onHide();

		mCurrentView = mDeferPlayViewTransitionTo;
		mDeferPlayViewTransitionTo = nullptr;

		playViewTransition(false); 
	}
}

// One of the sections, as the main screen draws it
void ViewController::renderTabView(MainTab tab, const Transform4x4f& parentTrans)
{
	if (tab != TAB_LIBRARY)
	{
		auto view = getTabView(tab);
		if (view)
			view->render(parentTrans);
		return;
	}

	Transform4x4f trans = mCamera * parentTrans;
	Transform4x4f transInverse;
	transInverse.invert(trans);

	// camera position, position + size
	Vector3f viewStart = transInverse.translation();
	Vector3f viewEnd = transInverse * Vector3f((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight(), 0);

	if (!isAnimationPlaying(0) && mCurrentView != nullptr)
	{
		mCurrentView->render(trans);
	}
	else
	{
		// draw systemview (there is none while the screens of the start are in front: nothing is loaded yet)
		if (mSystemListView != nullptr)
			mSystemListView->render(trans);

		// draw gamelists
		for (auto it = mGameListViews.cbegin(); it != mGameListViews.cend(); it++)
		{
			// clipping
			Vector3f guiStart = it->second->getPosition();
			Vector3f guiEnd = it->second->getPosition() + Vector3f(it->second->getSize().x(), it->second->getSize().y(), 0);

			//	if (guiEnd.x() >= viewStart.x() && guiEnd.y() >= viewStart.y() && guiStart.x() <= viewEnd.x() && guiStart.y() <= viewEnd.y())
			if (guiEnd.x() > viewStart.x() && guiEnd.y() > viewStart.y() && guiStart.x() < viewEnd.x() && guiStart.y() < viewEnd.y())
				it->second->render(trans);
		}
	}

	StatusBar::renderShade(parentTrans);
}

// Between two sections only those two are drawn (the one that is between Home and the Game view is not):
// sliding, the one that goes out and the one that comes in, side by side; fading, as it is done between
// the screens of the game lists: the one that goes out to dark, a wait, and the one that comes in
void ViewController::renderTabTransition(const Transform4x4f& parentTrans)
{
	MainTab to = mTab;

	if (mTabStyle == "slide")
	{
		float t = std::min(1.0f, mTabProgress / SECTION_SLIDE_TIME);
		float p = t * t * (3.0f - 2.0f * t);
		float W = (float)Renderer::getScreenWidth();
		float H = (float)Renderer::getScreenHeight();
		float dir = to > mFromTab ? 1.0f : -1.0f; // towards where the one that comes in is

		// what hangs below Home comes up from under it, and goes back down
		const bool vertical = (belowHome(to) && mFromTab == TAB_HOME) || (belowHome(mFromTab) && to == TAB_HOME);
		if (vertical)
			dir = belowHome(to) ? 1.0f : -1.0f;

		const Vector3f outMove = vertical ? Vector3f(0, -dir * p * H, 0) : Vector3f(-dir * p * W, 0, 0);
		const Vector3f inMove = vertical ? Vector3f(0, dir * (1.0f - p) * H, 0) : Vector3f(dir * (1.0f - p) * W, 0, 0);

		Transform4x4f out = parentTrans;
		out.translate(outMove);
		Transform4x4f in = parentTrans;
		in.translate(inMove);

		renderTabView(mFromTab, out);
		renderTabView(to, in);
		return;
	}

	// (the dark is drawn over everything by render())
	renderTabView(mTabProgress < SECTION_FADE_OUT ? mFromTab : to, parentTrans);
}

void ViewController::render(const Transform4x4f& parentTrans)
{
	warmLibrary(parentTrans);

	if (mTabAnimating)
		renderTabTransition(parentTrans);
	else
		renderTabView(mTab, parentTrans);

	if (homeEnabled() && mStatusBar != nullptr && mWindow->peekGui() == this)
	{
		// Menus pushed over this view are drawn later by Window, which renders the status line on top of them.
		// The library has no clock or system indicators; Home and the other tabs do.
		const bool indicators = mTab != TAB_LIBRARY;
		mStatusBar->render(parentTrans, indicators);
	}

	// the help bar is outside the camera, so it fades out instead of zooming with the view at launch
	if(mWindow->peekGui() == this)
		mWindow->renderHelpPromptsEarly(parentTrans, mLockInput ? (unsigned char)((1.0f - sqrtf(mFadeOpacity)) * 255) : 255);

	// fade out
	if (mFadeOpacity)
	{
		if (!Settings::getInstance()->getBool("HideWindow") && mLockInput) // We're launching a game
			mWindow->renderSplashScreen(mFadeOpacity, false);
		else
		{
			unsigned int fadeColor = 0x00000000 | (unsigned char)(mFadeOpacity * 255);
			Renderer::setMatrix(parentTrans);
			Renderer::drawRect(0.0f, 0.0f, Renderer::getScreenWidth(), Renderer::getScreenHeight(), fadeColor, fadeColor);
		}
	}
}

void ViewController::reloadSystemListViewTheme(SystemData* system)
{
	if (mSystemListView == nullptr)
		return;

	mSystemListView->reloadTheme(system);
}

void ViewController::reloadGameListView(IGameListView* view)
{
	if (view == nullptr)
		return;

	Vector3f position = view->getPosition();

	bool isCurrent = mCurrentView != nullptr && mCurrentView.get() == view;
	if (isCurrent)
	{
		mCurrentView->onHide();
		mCurrentView = nullptr;
	}

	for(auto it = mGameListViews.cbegin(); it != mGameListViews.cend(); it++)
	{
		if (it->second.get() != view)
			continue;

		SystemData* system = it->first;
			
		std::string cursorPath;
		FileData* cursor = view->getCursor();
		if (cursor != nullptr && !cursor->isPlaceHolder())
			cursorPath = cursor->getPath();

		mGameListViews.erase(it);

		system->setUIModeFilters();
		system->updateDisplayedGameCount();

		std::shared_ptr<IGameListView> newView = getGameListView(system);		
		if (isCurrent)
		{		
			mCurrentView = newView;
			mCurrentView->setPosition(position);

			ISimpleGameListView* view = dynamic_cast<ISimpleGameListView*>(newView.get());
			if (view != nullptr)
			{
				if (!cursorPath.empty())
				{
					for (auto file : system->getRootFolder()->getFilesRecursive(GAME, true))
					{
						if (file->getPath() == cursorPath)
						{
							newView->setCursor(file);
							break;
						}
					}
				}
			}
		}		

		break;		
	}
	
	// Redisplay the current view
	if (mCurrentView)
	{
		if (isCurrent)
			mCurrentView->onShow();

		updateHelpPrompts();
	}
}

void ViewController::systemChanged(SystemData* system, bool isNew)
{
	auto it = mGameListViews.find(system);
	if (it != mGameListViews.cend())
		reloadGameListView(it->second.get());
	else
		system->updateDisplayedGameCount();

	// a system more: the carousel is made again, and what was placed by the number of each system is placed again
	if (isNew && mSystemListView != nullptr)
	{
		SystemData* selected = getSelectedSystem();
		const bool current = mCurrentView == mSystemListView;
		const float y = mSystemListView->getPosition().y();
		if (selected == nullptr)
			selected = SystemData::getFirstVisibleSystem();

		if (current)
			mCurrentView.reset();

		mSystemListView.reset();
		getSystemListView()->goToSystem(selected, false);
		mSystemListView->setPosition(getSystemId(selected) * (float)Renderer::getScreenWidth(), y);

		for (auto gameList : mGameListViews)
			gameList.second->setPosition(getSystemId(gameList.first) * (float)Renderer::getScreenWidth(), gameList.second->getPosition().y());

		if (mState.getSystem() != nullptr)
			mCamera.translation().x() = -(getSystemId(mState.getSystem()) * (float)Renderer::getScreenWidth());

		if (current)
			mCurrentView = mSystemListView;
	}

	GalleryView::libraryChanged();
	HomeView::invalidate(false);
	AppsView::invalidate();
}

SystemData* ViewController::getSelectedSystem()
{
	if (mState.viewing == SYSTEM_SELECT && mSystemListView != nullptr)
	{
		int idx = mSystemListView->getCursorIndex();
		if (idx >= 0 && idx < mSystemListView->getObjects().size())
			return mSystemListView->getObjects()[mSystemListView->getCursorIndex()];
	}

	return mState.getSystem();
}

ViewController::ViewMode ViewController::getViewMode()
{
	return mState.viewing;
}

void ViewController::reloadAll(Window* window, bool reloadTheme)
{
	const bool inMenu = mTab == TAB_MENU;

	StatusBar::measureTop();
	mStatusBar.reset(); // (it is made again with the size of the screen)

	if (reloadTheme)
		Renderer::resetCache();

	Utils::FileSystem::FileSystemCache::reset();

	if (mCurrentView != nullptr)
	{
		ISimpleGameListView* simpleView = dynamic_cast<ISimpleGameListView*>(mCurrentView.get());
		if (simpleView != nullptr)
			simpleView->closePopupContext();

		mCurrentView->onHide();
	}
	
	if (SystemData::sSystemVector.empty())
		Library::cancel(mWindow); // (the systems it has read are drawn as it was before)

	SystemData* system = nullptr;

	if (mState.viewing == SYSTEM_SELECT)
		system = getSelectedSystem();

	int gameListCount = 0;
	// clear all gamelistviews
	std::map<SystemData*, FileData*> cursorMap;
	for (auto it = mGameListViews.cbegin(); it != mGameListViews.cend(); it++)
	{
		gameListCount++;
		cursorMap[it->first] = it->second->getCursor();
	}

	mGameListViews.clear();
	
	// If preloaded is disabled
	for (auto sys : SystemData::sSystemVector)
		if (cursorMap.find(sys) == cursorMap.end())
			cursorMap[sys] = NULL;
	
	if (reloadTheme && cursorMap.size() > 0)
	{
		mCurrentView.reset();
		mSystemListView.reset();
		TextureResource::cleanupTextureResourceCache();

		int processedSystem = 0;
		int systemCount = cursorMap.size();

		Utils::ThreadPool pool;

		for (auto it = cursorMap.cbegin(); it != cursorMap.cend(); it++)
		{
			SystemData* pooledSystem = it->first;
			if (pooledSystem->getTheme() == nullptr) // Ignore hidden systems
			{
				processedSystem++;
				continue;
			}

			pool.queueWorkItem([pooledSystem, &processedSystem]
			{ 
				pooledSystem->loadTheme();
				pooledSystem->resetFilters();
				processedSystem++;
			});
		}

		if (window)
		{
			pool.wait([window, &processedSystem, systemCount]
			{
				int px = processedSystem;
				if (px >= 0 && px < systemCount)
					window->renderSplashScreen(_("Loading theme"), (float)px / (float)systemCount);
			}, 5);
		}
		else
			pool.wait();
	}

	// (before the views are made: they are drawn with it)
	loadMenuTheme();
	if (SystemData::sSystemVector.empty())
		playMusic(); // (there are no systems to take it from)

	if (gameListCount > 0)
	{
		int lastTime = SDL_GetTicks() - 50;

		if (window)
			window->renderSplashScreen(_("Loading gamelists"), 0.0f);

		float idx = 0;
		// load themes, create gamelistviews and reset filters
		for (auto it = cursorMap.cbegin(); it != cursorMap.cend(); it++)
		{
			if (it->second == nullptr)
				continue;

			if (mState.viewing == GAME_LIST && mState.getSystem() == it->first)
				getGameListView(it->first)->setCursor(it->second);
			
			idx++;

			int time = SDL_GetTicks();
			if (window && time - lastTime >= 20)
			{
				lastTime = time;
				window->renderSplashScreen(_("Loading gamelists"), (float)idx / (float)gameListCount);
			}
		}
	}

	if (window != nullptr)
		window->renderSplashScreen(_("Loading..."));

	// Rebuild SystemListView (when it is asked for: the library may have never been in front)
	mSystemListView.reset();

	// update mCurrentView since the pointers changed
	if(mState.viewing == GAME_LIST)
	{
		mCurrentView = getGameListView(mState.getSystem());
		if (mCurrentView != nullptr)
			goToGameList(mState.getSystem(), true);
	}
	else if(mState.viewing == SYSTEM_SELECT && system != nullptr)
	{
		goToSystemView(system);
		mSystemListView->goToSystem(system, false);
		mCurrentView = mSystemListView;
	}
	else if (mTab == TAB_LIBRARY)
		goToSystemView(SystemData::getFirstVisibleSystem());

	if (reloadTheme)
		ThemeFileCache::getInstance().clear();

	if (mCurrentView != nullptr)
		mCurrentView->onShow();

	updateHelpPrompts();

	mHomeView.reset();
	mGameView.reset();
	mStatsView.reset();
	mGalleryView.reset();
	mAppsView.reset();
	mMenuView.reset();

	// The library was brought back to where it was: the page of the menus that asked for this is still the one in front
	if (inMenu && mTab != TAB_MENU)
	{
		jumpToTab(TAB_MENU);
		finishTabTransition();
	}
}

std::vector<HelpPrompt> ViewController::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	auto view = getTabView(mTab); // (there is none for a library without games)
	if (view)
		prompts = view->getHelpPrompts();

	auto options = dynamic_cast<OptionsView*>(view.get());
	if (options != nullptr && options->hasOptions())
		prompts.push_back(HelpPrompt(BUTTON_OPTIONS, _("OPTIONS")));

	if (!overTabs(mTab) && !UIModeController::getInstance()->isUIModeKid())
		prompts.push_back(HelpPrompt(BUTTON_MENU, _("MENU")));

	// The shortcuts of the keyboard in the sessions of Retrobox (which has the one of the terminal), in the first screen
	if (mTab == (homeEnabled() ? TAB_HOME : TAB_LIBRARY) && UIModeController::getInstance()->isUIModeFull() && ApiSystem::hasFileManager())
	{
		prompts.push_back(HelpPrompt("F1", _("FILES")));
		prompts.push_back(HelpPrompt("win+t", _("TERMINAL")));
	}

	return prompts;
}

HelpStyle ViewController::getHelpStyle()
{
	auto view = getTabView(mTab);
	HelpStyle style = view ? view->getHelpStyle() : GuiComponent::getHelpStyle();

	return style;
}

void ViewController::onThemeChanged(const std::shared_ptr<ThemeData>& theme)
{
	Font::OnThemeChanged();
	ThemeData::setDefaultTheme(theme.get());
	mWindow->onThemeChanged(theme);

	mHomeView.reset();
	mGameView.reset();
	mStatsView.reset();
	mGalleryView.reset();
	mAppsView.reset();
	mMenuView.reset();
}


// (behind another section the library stays hidden, or it would play its music and its videos there)
void ViewController::onShow()
{
	if (mTab == TAB_LIBRARY && mCurrentView)
		mCurrentView->onShow();
}

void ViewController::onScreenSaverActivate()
{
	GuiComponent::onScreenSaverActivate();

	if (mCurrentView)
		mCurrentView->onScreenSaverActivate();
}

void ViewController::onScreenSaverDeactivate()
{
	GuiComponent::onScreenSaverDeactivate();

	if (mCurrentView)
		mCurrentView->onScreenSaverDeactivate();
}

void ViewController::reloadAllGames(Window* window, bool doCallExternalTriggers, bool updateGameLists, const std::function<void()>& then)
{
	window->postToUiThread([window, doCallExternalTriggers, updateGameLists, then]
	{
		reloadAllGamesNow(window, doCallExternalTriggers, updateGameLists);
		if (then)
			then();
	});
}

void ViewController::reloadAllGamesBehind(Window* window)
{
	window->postToUiThread([window] { reloadAllGamesNow(window, false, false, homeEnabled() && Library::canDefer()); });
}

void ViewController::reloadAllGamesNow(Window* window, bool doCallExternalTriggers, bool updateGameLists, bool behind)
{
	if (sInstance == nullptr)
		return;

	// The running game belongs to the lists that are about to be rebuilt: wait for it to end
	if (GameSession::deferReload(window, doCallExternalTriggers, updateGameLists))
		return;

	bool parseGamelistOnly = Settings::ParseGamelistOnly();
	bool ignoreGamelist = Settings::IgnoreGamelist();
	bool removeMultiDiskContent = Settings::RemoveMultiDiskContent();

	if (updateGameLists)
	{
		Settings::setParseGamelistOnly(false);
		Settings::setIgnoreGamelist(false);
		Settings::setRemoveMultiDiskContent(true);
		
		Settings::setPackGamelists(parseGamelistOnly);
		Settings::setBuildMultiDiskContentCache(true);
	}

	Utils::FileSystem::FileSystemCache::reset();

	auto viewMode = ViewController::get()->getViewMode();
	// (there may be no selected system: the library may be empty)
	auto selectedSystem = ViewController::get()->getSelectedSystem();
	std::string systemName = selectedSystem != nullptr ? selectedSystem->getName() : "";

	// The refresh comes back to where it was: the section, the page of the menus over it and the game of the list
	// (the library is not there while it is read behind: Home takes its place)
	const MainTab context = ViewController::get()->getContextTab();
	const MainTab tab = behind && context == TAB_LIBRARY ? TAB_HOME : context;
	const bool inMenu = ViewController::get()->mTab == TAB_MENU;
	const auto list = viewMode == GAME_LIST && selectedSystem != nullptr ? ViewController::get()->getGameListView(selectedSystem, false) : nullptr;
	const std::string game = list != nullptr && list->getCursor() != nullptr ? list->getCursor()->getPath() : "";

	window->closeSplashScreen();
	window->renderSplashScreen(_("Loading..."));
	if (updateGameLists && RomsFolder::available()) // (the lists are read with the last consoles that there are)
		Catalog::update(4000, [window] { window->renderSplashScreen(_("Downloading the catalog of consoles...")); });
	Library::cancel(window);

	GuiComponent *gui;
	while ((gui = window->peekGui()) != NULL)
	{
		window->removeGui(gui);

		if (gui != sInstance)
			delete gui;
	}

	if (tab != context)
		ViewController::get()->menuNavigated(); // (the menu that was closed does not give it back)

	ViewController::deinit();

	// call external triggers
	if (doCallExternalTriggers && ApiSystem::getInstance()->isScriptingSupported(ApiSystem::BATOCERAPREGAMELISTSHOOK))
		ApiSystem::getInstance()->callBatoceraPreGameListsHook();

	ViewController::init(window);

	// Games that are not read yet are not read again: what changed is there when they are (see Library). An update of the
	// lists does read them
	if (behind)
		Library::defer(window);
	else if (!Library::pending() || doCallExternalTriggers || updateGameLists)
		Library::read(window);

	ViewController::get()->goToSystemView(systemName, true, viewMode);	
	ViewController::get()->reloadAll(nullptr, false); // Avoid reloading themes a second time

	SystemData* system = game.empty() ? nullptr : SystemData::getSystem(systemName);
	FileData* file = system != nullptr && system->isVisible() ? system->getRootFolder()->FindByPath(game) : nullptr;
	if (file != nullptr)
		ViewController::get()->getGameListView(system)->setCursor(file);

	sQuietTabs = true;
	if (tab == TAB_HOME || belowHome(tab))
		ViewController::get()->goToTab(tab);
	if (inMenu)
		ViewController::get()->openMenu();
	sQuietTabs = false;
	ViewController::get()->settleLibrary(); // (nothing moves: it is where it was)
	ViewController::get()->finishTabTransition();

	window->closeSplashScreen();
	window->pushGui(ViewController::get());
	ViewController::get()->update(0); // (it has its clock too when there is a menu in front of it)

	if (updateGameLists)
	{
		Settings::setParseGamelistOnly(parseGamelistOnly);
		Settings::setIgnoreGamelist(ignoreGamelist);
		Settings::setRemoveMultiDiskContent(removeMultiDiskContent);		
		Settings::setPackGamelists(false);
		Settings::setBuildMultiDiskContentCache(false);
	}
}

// Everything that is made has its texts already, the names of the collections among them: it is all made again, once whoever
// asked for this (a menu that closes) is done
void ViewController::languageChanged(Window* window)
{
	if (!EsLocale::load())
		return;

	FileSorts::reset();
	MetaDataList::initMetadata();
	reloadAllGames(window);
}

void ViewController::setActiveView(std::shared_ptr<GuiComponent> view)
{
	if (mCurrentView != nullptr)
	{
		mCurrentView->topWindow(false);
		mCurrentView->onHide();
	}

	mCurrentView = view;
	mCurrentView->onShow();
	mCurrentView->topWindow(true);
}


bool ViewController::hitTest(int x, int y, Transform4x4f& parentTransform, std::vector<GuiComponent*>* pResult)
{
	bool ret = false;

	if (mTab != TAB_LIBRARY)
	{
		auto view = getTabView(mTab);
		if (view)
			ret |= view->hitTest(x, y, parentTransform, pResult);
	}
	else
	{
		Transform4x4f trans = mCamera * parentTransform;

//		Skip ViewController rect

		for (int i = 0; i < getChildCount(); i++)
		{
			auto child = getChild(i);
			if (mCurrentView == nullptr || child != mCurrentView.get())
				ret |= getChild(i)->hitTest(x, y, trans, pResult);
		}

		if (mCurrentView != nullptr)
			mCurrentView->hitTest(x, y, trans, pResult);
	}

	return ret;
}
