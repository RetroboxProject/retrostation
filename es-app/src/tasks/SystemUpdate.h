#pragma once
#ifndef ES_APP_TASKS_SYSTEM_UPDATE_H
#define ES_APP_TASKS_SYSTEM_UPDATE_H

class Window;

// Updating from the menus, and knowing whether there is something to update.
//
// It says it of retrostation everywhere, of retrobox-core where it is, and of the packages of the system, with the channel they
// come from, only in the sessions where Retrobox is all there is.
//
// On Android the app updates itself (see ContentInstaller). In a session of Retrobox the task screen (see TaskView) updates all
// of the system, with nx-debian's `nxd-update` when it is there, else with `retrobox-update`. On a desktop it runs
// `retrobox --update`, which only brings the packages of Retrobox, and the desktop asks for the password.
namespace SystemUpdate
{
	// Whether new versions are looked for here
	bool available();

	// Reads the releases of GitHub, says whether there is a new version and offers it
	void check(Window* window);

	// The same when the program starts, unless it was turned off in the menu: it only says something when there is one
	void checkAtStart(Window* window);
}

#endif // ES_APP_TASKS_SYSTEM_UPDATE_H
