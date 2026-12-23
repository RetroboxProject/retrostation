#pragma once
#ifndef ES_APP_TASKS_SYSTEM_UPDATE_H
#define ES_APP_TASKS_SYSTEM_UPDATE_H

class Window;

// Updating from the menus, and knowing whether there is something to update.
//
// On Android the app updates itself (see ContentInstaller). In a Retrobox system session the task screen (see TaskView)
// runs nx-debian's `nxd-update` through pkexec when present, else `retrobox-update`. It is intentionally not offered on an
// ordinary Linux desktop.
namespace SystemUpdate
{
	// Whether this machine is updated from here
	bool available();

	// Reads the releases of GitHub, says whether there is a new version and offers it
	void check(Window* window);

	// The same when the program starts, unless it was turned off in the menu: it only says something when there is one
	void checkAtStart(Window* window);
}

#endif // ES_APP_TASKS_SYSTEM_UPDATE_H
