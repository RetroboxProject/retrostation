#pragma once
#ifndef ES_APP_VIEWS_MAIN_TABS_H
#define ES_APP_VIEWS_MAIN_TABS_H

#include "GuiComponent.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

// The three sections the main screen is made of (see ViewController): Start moves between them
enum MainTab
{
	TAB_HOME = 0,    // tiles, widgets and the apps
	TAB_LIBRARY = 1, // the systems and the game lists
	TAB_GAME = 2,    // the game that is open (only while there is one)
	MAIN_TAB_COUNT
};

// What marks the selected entry, taken from the theme's menu style the way the menus do, and made
// readable: a theme's selector can be transparent or close to its selected text color
unsigned int menuSelectionColor();
unsigned int menuSelectionTextColor();

// The room kept free along the top of Home and Game, where themes draw their header
float mainTopInset();

#endif // ES_APP_VIEWS_MAIN_TABS_H
