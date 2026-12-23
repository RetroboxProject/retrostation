#include "views/HomeViewShared.h"

// The menu of the Select button
void HomeView::openMenu()
{
	auto s = new GuiSettings(mWindow, _("HOME"), "", nullptr, true);
	s->setCloseButton("select");

	// (the information of the game under the cursor)
	FileData* game = mDockFocus ? nullptr : gameOfTile(mTileSelected);
	if (game != nullptr && mTiles[mTileSelected].kind != HomeLayout::Kind::NowPlaying && !AppsView::isApp(game) && ViewController::get()->tabsEnabled())
		s->addEntry(_("INFO"), true, [this, game] { closeMenusThen([this, game] { openGameInfo(game); }); });

	// an entry that closes its menu does it last, and does not touch what the menu owned (the entry itself) after
	// the submenus open over this one: B in them comes back here (what they add closes this one too)
	s->addEntry(_("ADD WIDGET"), true, [this, s] { openWidgetPicker(s); });
	s->addEntry(_("ADD APP SHORTCUT"), true, [this, s] { openShortcutPicker(s); });

	s->addEntry(_("WALLPAPERS"), true, [this] { openWallpaperMenu(); });

	// what Home is called at the top of the dashboard
	s->addEntry(_("HOME NAME"), true, [this]
	{
		auto set = [this](const std::string& name)
		{
			Settings::getInstance()->setString("HomeTitle", name);
			Settings::getInstance()->saveFile();
			applyTitle();
		};

		const std::string current = Settings::getInstance()->getString("HomeTitle");
		if (Settings::getInstance()->getBool("UseOSK"))
			mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, _("HOME NAME"), current, set, false));
		else
			mWindow->pushGui(new GuiTextEditPopup(mWindow, _("HOME NAME"), current, set, false));
	});

	GuiMenu::addQuickAccessEntries(s, mWindow, [this] { openMenu(); });

	s->addGroup(_("TOOLS"));
	s->addEntry(_("RESET TILES"), false, [this]
	{
		mWindow->pushGui(new GuiMsgBox(mWindow, _("THE TILES WILL GO BACK TO THE INITIAL ONES. ARE YOU SURE?"),
			_("YES"), [this] { closeMenusThen([this] { resetTiles(); }); }, _("NO"), nullptr));
	});

	mWindow->pushGui(s);
}

void HomeView::resetTiles()
{
	std::vector<HomeLayout::Tile> fresh = HomeLayout::defaults();
	HomeLayout::ensureNowPlaying(fresh);
	HomeLayout::save(HomeLayout::tilesDir(), fresh);

	mTileSelected = 0;
	mCursorCol = 0;
	mCursorRow = 0;
	mScroll = 0;
	reloadTiles();
	relayoutTiles();
}

// The settings of the background: which one, or how they cycle
void HomeView::openWallpaperMenu()
{
	auto s = new GuiSettings(mWindow, _("WALLPAPERS"));

	// (on Android: the patterns, or the wallpaper of the system; the wallpapers that cycle or move are for the other systems)
	std::vector<std::pair<std::string, std::string>> backgrounds = {
		{ _("DEFAULT"), "default" },
#ifdef __ANDROID__
		{ _("WALLPAPER OF THE SYSTEM"), "system" } };
#else
		{ _("A FIXED WALLPAPER"), "fixed" },
		{ _("CYCLE AT RANDOM"), "random" },
		{ _("CYCLE IN ORDER"), "alphabetical" } };
#endif
	auto background = s->addOptionList(_("BACKGROUND"), backgrounds, "WallpaperMode", true);

	// What applies to which background (the one that is chosen in this menu now, even if it was not kept yet): the rows
	// that do not apply say so when they are used, and do not change
	Window* window = mWindow;
	const auto onlyWith = [window, background](bool cycling)
	{
		return [window, background, cycling]
		{
			const std::string chosen = background->getSelected();
			const bool applies = cycling ? (chosen == "random" || chosen == "alphabetical") : chosen == "default";
			if (!applies)
				window->displayNotificationMessage(cycling ? _("THIS OPTION ONLY APPLIES WHEN THE BACKGROUND CYCLES") : _("THIS OPTION ONLY APPLIES TO THE DEFAULT BACKGROUND"));

			return !applies;
		};
	};
	const std::function<bool()> onlyDefault = onlyWith(false), onlyCycling = onlyWith(true);

	// the color of the default background: the one that goes with the theme, or one of the palette, which is chosen on Home
	// itself, over the background, with the strip where the dock is (to turn the first off is to choose another)
	const auto chooseColor = [this] { closeMenusThen([this] { beginColorMode(); }); };

	auto automatic = std::make_shared<SwitchComponent>(mWindow);
	automatic->setState(imagoColor(Settings::getInstance()->getString("WallpaperColor")) == nullptr);
	automatic->setBlocked(onlyDefault);
	automatic->setOnChangedCallback([this, state = automatic.get(), chooseColor]
	{
		if (state->getState())
			setWallpaperColor(WallpaperView::AUTO_COLOR);
		else
			chooseColor();
	});
	s->addWithDescription(_("AUTOMATIC BACKGROUND COLOR"), _("White with a light theme or with none, black with a dark theme."), automatic);

	s->addEntry(_("DEFAULT BACKGROUND COLOR"), false, [onlyDefault, chooseColor]
	{
		if (!onlyDefault())
			chooseColor();
	});

	// the shapes over it
	std::vector<std::pair<std::string, std::string>> patterns;
	for (const WallpaperPatterns::Pattern& pattern : WallpaperPatterns::all())
		patterns.push_back(std::make_pair(_(pattern.label), std::string(pattern.id)));
	s->addOptionList(_("DEFAULT BACKGROUND PATTERN"), patterns, "WallpaperPattern", true)->setBlocked(onlyDefault);

#ifdef __ANDROID__
	// (the picture is asked for by Android, with the app that the user chooses there: a gallery, the files...)
	s->addEntry(_("CHOOSE THE WALLPAPER OF THE SYSTEM"), false, [this]
	{
		closeMenusThen([this]
		{
			if (AndroidBridge::run("android-wallpaper") != 0)
				return;

			Settings::getInstance()->setString("WallpaperMode", "system");
			Settings::getInstance()->saveFile();
			AndroidApps::refreshSystemWallpaper(); // (it waits for the new one)
			mWallpaper->reload();
		});
	});
#else
	s->addEntry(_("CHOOSE THE WALLPAPER"), true, [this] { openWallpaperPicker(); });

	std::vector<std::pair<std::string, std::string>> fades;
	for (int ms : WallpaperView::fadeSteps())
		fades.push_back(std::make_pair(WallpaperView::fadeLabel(ms), std::to_string(ms)));
	s->addOptionList(_("FADE BETWEEN WALLPAPERS"), fades, "WallpaperFade", true)->setBlocked(onlyCycling);

	std::vector<std::pair<std::string, std::string>> times;
	for (int seconds : WallpaperView::intervalSteps())
		times.push_back(std::make_pair(WallpaperView::intervalLabel(seconds), std::to_string(seconds)));
	s->addOptionList(_("TIME EACH WALLPAPER STAYS"), times, "WallpaperInterval", true)->setBlocked(onlyCycling);

	s->addSwitch(_("KEN BURNS EFFECT (WHEN CYCLING)"), "WallpaperKenBurns", true)->setBlocked(onlyCycling);
#endif

	WallpaperView* wallpaper = mWallpaper.get();
	s->onFinalize([wallpaper] { wallpaper->reload(); });

	mWindow->pushGui(s);
}

// The wallpapers of the folders; any other image can be chosen too. What is kept is the absolute path.
void HomeView::openWallpaperPicker()
{
	auto s = new GuiSettings(mWindow, _("CHOOSE THE WALLPAPER"));
	Window* window = mWindow;
	WallpaperView* wallpaper = mWallpaper.get();

	auto choose = [wallpaper](const std::string& path)
	{
		Settings::getInstance()->setString("WallpaperFixed", path);
		if (WallpaperView::mode() == WallpaperView::Mode::Default || WallpaperView::mode() == WallpaperView::Mode::System)
			Settings::getInstance()->setString("WallpaperMode", "fixed");
		Settings::getInstance()->saveFile();
		wallpaper->reload();
	};

	for (const std::string& file : WallpaperView::files())
	{
		std::string path = file;
		s->addEntry(Utils::FileSystem::getStem(file), false, [s, choose, path]
		{
			auto done = choose;
			std::string chosen = path;
			s->close();
			done(chosen);
		}, "", false, Settings::getInstance()->getString("WallpaperFixed") == file);
	}

	s->addEntry(_("ANOTHER IMAGE..."), true, [window, choose]
	{
		std::string current = Settings::getInstance()->getString("WallpaperFixed");
		std::string start = Utils::FileSystem::exists(current) ? Utils::FileSystem::getParent(current) : Paths::getHomePath();
		window->pushGui(new GuiFileBrowser(window, start, current, GuiFileBrowser::IMAGES, [choose](const std::string& path)
		{
			if (!path.empty())
				choose(path);
		}, _("CHOOSE THE WALLPAPER")));
	});

	mWindow->pushGui(s);
}

void HomeView::openWidgetPicker(GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("ADD WIDGET"));

	auto add = [this, s, parent](const std::string& label, HomeLayout::Kind kind, int w, int h)
	{
		s->addEntry(label, false, [this, s, parent, kind, w, h]
		{
			// (closing the picker destroys this very lambda: what it needs afterwards is copied first)
			HomeView* self = this;
			GuiSettings* under = parent;
			HomeLayout::Tile tile;
			tile.kind = kind;
			tile.w = w;
			tile.h = h;
			s->close();
			if (under != nullptr)
				under->close(); // (the menu under the picker: it is still there)
			self->addTile(tile);
		});
	};

	add(_("DIGITAL CLOCK"), HomeLayout::Kind::DigitalClock, 3, 1);
	add(_("ANALOG CLOCK"), HomeLayout::Kind::AnalogClock, 2, 2);
	add(_("DATE"), HomeLayout::Kind::Date, 1, 1);
	add(_("CONTINUE PLAYING"), HomeLayout::Kind::Continue, 2, 2);

#ifdef __ANDROID__
	s->addEntry(_("WIDGETS OF ANDROID"), true, [this, s, parent] { openAndroidWidgetPicker(s, parent); });
#endif

	mWindow->pushGui(s);
}

void HomeView::openShortcutPicker(GuiSettings* parent)
{
	auto s = new GuiSettings(mWindow, _("ADD APP SHORTCUT"));

	const std::vector<FileData*> apps = AppsView::apps();
	for (FileData* game : apps)
	{
		s->addEntry(game->getName(), false, [this, s, parent, game]
		{
			// (closing the picker destroys this very lambda: what it needs afterwards is copied first)
			HomeView* self = this;
			GuiSettings* under = parent;
			HomeLayout::Tile tile;
			tile.kind = HomeLayout::Kind::Shortcut;
			tile.system = game->getSystemName();
			tile.path = game->getPath();
			s->close();
			if (under != nullptr)
				under->close();
			self->addTile(tile);
		});
	}

	if (apps.empty())
		s->addEntry(_("NO APPS"), false, [s] { s->close(); });

	mWindow->pushGui(s);
}

// What can be put in the empty cell under the cursor
void HomeView::openFreeCellMenu()
{
	auto menu = new GuiSideMenu(mWindow, _("EMPTY CELL"));
	menu->addEntry(_("ADD WIDGET"), [this] { openWidgetPicker(); });
	menu->addEntry(_("ADD APP SHORTCUT"), [this] { openShortcutPicker(); });
	menu->addEntry(_("WALLPAPERS"), [this] { openWallpaperMenu(); });
	menu->open();
}
