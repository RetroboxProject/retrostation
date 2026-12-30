#pragma once
#ifndef ES_APP_GUIS_GUI_ANDROID_SETUP_H
#define ES_APP_GUIS_GUI_ANDROID_SETUP_H

#include "guis/GuiWelcome.h"

#include <string>

// What the frontend needs on Android, in one list: the permissions (each one is given in a screen of the system), the folders
// and root. Every option says how it stands now, and follows what is done out there.
//
// It is a page of the menu, and the first screen of the first start; it is so again when something is missing that was there,
// or was not asked for, the last time that it was confirmed.
class GuiAndroidSetup : public GuiWelcome
{
public:
	// The one of the start, before anything is loaded
	static void openIfNeeded(Window* window);

	// The folder of the data is this one ("" leaves the one that there is), ready for the frontend: out of the gallery of
	// Android, and without what the frontend keeps for itself, which the first versions had there
	static void useDataFolder(const std::string& folder);

	// Whether the open game can be detected as the setting says: it is told if the permission is missing
	static bool checkDetection(Window* window);

	// How to turn on the power menu of Android (it is an accessibility service, see PowerMenuService.kt)
	static void askForPowerMenu(Window* window);

	GuiAndroidSetup(Window* window, bool atStart = false);

	void update(int deltaTime) override;

private:
	std::string state() const;
	void fill();
	void confirm() override;

	std::string mShown; // the state of what is on the screen
	int mSinceCheck = 0;
};

#endif // ES_APP_GUIS_GUI_ANDROID_SETUP_H
