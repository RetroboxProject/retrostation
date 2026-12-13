#pragma once
#ifndef ES_APP_TASKS_SYSTEM_UPDATE_H
#define ES_APP_TASKS_SYSTEM_UPDATE_H

#include <string>
#include <vector>

// Updating the system from the menus, done in the task screen (see GuiTask).
//
// On a machine with nx-debian's `nxd-update` that is the updater (Debian, L4T and the Switch's own
// packages, and Retrobox's through retrobox-update on its Retrobox image), run as root with pkexec
// (nx-debian's polkit action for it). Elsewhere it is offered when the machine's system settings
// program (retrobox-system-settings) says it can (`<program> update available`), and
// `<program> update run` does it (retrobox-update as root). A machine with neither is an ordinary
// computer, updated its own way: nothing is offered, and nothing is outside a system session
// (the sessions of retrobox-system-settings export RETROBOX_SESSION).
//
// The program is the one EmulationStation's console mode uses: `[core] system_settings` of
// retrobox.ini (/etc/retrobox and ~/.config/retrobox, with their retrobox.ini.d), else
// `retrobox-system-settings` in the PATH.
namespace SystemUpdate
{
	// The command that updates the system, or none when this machine has no way of doing it here
	std::vector<std::string> command();

	// Where the output of the update is saved
	std::string logFile();
}

#endif // ES_APP_TASKS_SYSTEM_UPDATE_H
