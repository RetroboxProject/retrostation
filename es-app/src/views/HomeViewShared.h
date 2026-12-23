// What the parts of HomeView share (HomeView.cpp is split by what it does: the core, the edit mode, the menus, the widgets of
// Android, the colors, the drawing and the input)
#pragma once

#include "Sound.h"
#include "views/HomeView.h"

#include "guis/GuiSettings.h"
#include "components/OptionListComponent.h"
#include "components/SwitchComponent.h"
#include "views/ViewController.h"
#include "Library.h"
#include "views/MainTabs.h"
#include "views/SystemView.h"
#include "views/GalleryView.h"
#include "views/AppsView.h"
#include "views/StatsView.h"
#include "GameSession.h"
#include "guis/GuiMenu.h"
#include "guis/GuiMsgBox.h"
#include "ApiSystem.h"
#include "guis/GuiFileBrowser.h"
#include "guis/GuiTileArtPicker.h"
#include "guis/GuiSideMenu.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "scrapers/TileArtScrape.h"
#include "views/ImagoPalette.h"
#include "views/WallpaperPatterns.h"
#include "Paths.h"
#include "views/UIModeController.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "utils/TimeUtil.h"
#include "FileData.h"
#include <map>
#include <unordered_map>
#include "SystemData.h"
#include "Settings.h"
#include "InputConfig.h"
#include "LocaleES.h"
#include "ThemeData.h"
#include "Window.h"
#include "renderers/Renderer.h"
#include "resources/Font.h"

#ifdef __ANDROID__
#include "AndroidApps.h"
#include "platform/android/AndroidBridge.h"
#endif
#include <algorithm>
#include <chrono>
#include <functional>
#include <cmath>
#include <cstring>
#include "resources/TextureResource.h"

#include <string>

static const float PI = 3.14159265f;

// What is laid over the page to make a surface: the color of the text, faint (so white over a dark page, and
// dark over a light one)
inline unsigned int faint(unsigned int alpha)
{
	return (ThemeData::getMenuTheme()->Text.color & 0xFFFFFF00) | (alpha & 0xFF);
}

inline unsigned int withAlpha(unsigned int rgba, unsigned int alpha)
{
	return (rgba & 0xFFFFFF00) | (alpha & 0xFF);
}

// A finger on a tile for this long lifts it; on an empty place for this long, it begins the editing of the tiles
static const int LIFT_MS = 280;
static const int EMPTY_HOLD_MS = 450;

// The colors of the tiles (HomeViewRender.cpp): a widget has its own, or none (clear: only its volume is seen)
bool tileIsClear(const HomeLayout::Tile& tile);
unsigned int tileColor(const HomeLayout::Tile& tile);
unsigned int widgetColor(HomeLayout::Kind kind);

// The tiles that are saved (HomeView.cpp); the names of the ones that could not be read are put in removed, if it is given
std::vector<HomeLayout::Tile> loadSavedTiles(std::vector<std::string>* removed);
