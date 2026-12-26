#pragma once
#ifndef ES_APP_TASKS_SYSTEM_UPDATE_H
#define ES_APP_TASKS_SYSTEM_UPDATE_H

class Window;

// Updating from the menus, and knowing whether there is something to update.
//
// On Android the app updates itself (see ContentInstaller), from the releases of GitHub. In a session of Retrobox, where it is all
// there is of the machine, retrobox-console-settings says what is pending, and the task screen (see TaskView) updates it. On a
// desktop there is nothing here: Retrobox's packages come with the updates of the system.
namespace SystemUpdate
{
	// Whether new versions are looked for here
	bool available();

	// Looks for something new, says it and offers it
	void check(Window* window);

	// The same when the program starts, unless it was turned off in the menu: it only says something when there is one
	void checkAtStart(Window* window);
}

#endif // ES_APP_TASKS_SYSTEM_UPDATE_H
