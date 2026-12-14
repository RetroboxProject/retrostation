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

// What panels (the dock, the indicators, those of the game) are drawn with: the color of the background
// of the menus, with its own transparency (which a theme can change), and corners rounded by the size
// of the screen
unsigned int menuPanelColor();
float panelRadius(float height);
void drawPanel(float x, float y, float w, float h, unsigned int color, float radius = -1);

// The room kept free along the top of Home and Game, where themes draw their header
float mainTopInset();

#endif // ES_APP_VIEWS_MAIN_TABS_H
