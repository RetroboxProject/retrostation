#pragma once
#ifndef ES_APP_RETROBOX_MENU_THEME_H
#define ES_APP_RETROBOX_MENU_THEME_H

// Retrobox: export of the resolved menu theme for the in-game overlay.
//
// When the RETROBOX_ES_MENU_THEME environment variable names a file,
// EmulationStation writes there, as JSON, the menu style it is drawing with:
// the active theme's menu elements once includes, variables, subsets and the
// user's theme choices are applied, with absolute paths and font sizes in
// pixels. It does so once started, whenever the themes are reloaded or the
// settings saved, and before each game launch, so the overlay looks like the
// menus outside games too. Without the variable nothing is written.
namespace RetroboxMenuTheme
{
	void exportMenuTheme();
}

#endif // ES_APP_RETROBOX_MENU_THEME_H
