#pragma once
#ifndef ES_APP_TASKS_EMULATOR_UPDATE_H
#define ES_APP_TASKS_EMULATOR_UPDATE_H

#include <string>

class Window;

// Updating an emulator, asked for by holding L1 and R1 (or Ctrl and Shift) as a game or Kodi is
// started. Frontend business alone: no launcher takes part, and nothing is launched.
//
// Retrobox is what knows how an emulator is installed. Its command (`retrobox`, in
// RETROBOX_ROOTDIR/bin) is asked about the game's emulator (`--update-emulator-info NAME` prints
// the name to show and the log file, or fails when it has no installer for it) and runs the update
// (`--update-emulator NAME`) on the task screen (see GuiTask). Without that command the chord
// means nothing, and the launch goes on.
namespace EmulatorUpdate
{
	// Takes over the launch of a game or Kodi when the chord is held and Retrobox is there:
	// the update is offered (or why it can't be done is said) and true is returned, so that
	// the caller launches nothing. `emulator` is the emulator's name, as in the systems' yaml.
	bool handleLaunch(Window* window, const std::string& emulator);
}

#endif // ES_APP_TASKS_EMULATOR_UPDATE_H
