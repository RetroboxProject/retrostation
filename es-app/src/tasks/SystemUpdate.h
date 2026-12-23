#pragma once
#ifndef ES_APP_TASKS_SYSTEM_UPDATE_H
#define ES_APP_TASKS_SYSTEM_UPDATE_H

#include <string>
#include <vector>

// Updating the system from the menus, done in the task screen (see TaskView).
//
// In a Retrobox system session, use nx-debian's `nxd-update` through pkexec when present, else
// `retrobox-update`. It is intentionally not offered on an ordinary Linux desktop.
namespace SystemUpdate
{
	// The command that updates the system, or none when this machine has no way of doing it here
	std::vector<std::string> command(bool allowPrereleases = false);

	// Where the output of the update is saved
	std::string logFile();
}

#endif // ES_APP_TASKS_SYSTEM_UPDATE_H
