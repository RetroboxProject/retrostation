#pragma once
#ifndef ES_APP_TASKS_EMULATOR_UPDATE_H
#define ES_APP_TASKS_EMULATOR_UPDATE_H

#include <functional>
#include <string>

class Window;

// Installing or updating the emulator of a game (or Kodi) as it is started. Frontend business
// alone: no launcher takes part.
//
// Retrobox is what knows how an emulator is installed. Its command (`retrobox`, in
// RETROBOX_ROOTDIR/bin) is asked about the emulator and the work is run on the task screen (see
// TaskView):
//   - L1 and R1 (or Ctrl and Shift) held, or pressed while the screen is black: the emulator is offered to be updated
//     (`--update-emulator-info NAME` prints the name to show and the log file, or fails when
//     there is no installer for it; `--update-emulator NAME` does it), and nothing is launched.
//   - the emulator is missing (`--emulator-install-info NAME` prints the name, the log file and
//     the installer, or its executable and status 3 when it is there): it is offered to be
//     installed (`--install-emulator INSTALLER`), and the game starts once it is.
// Without that command nothing is offered and the launch goes on.
namespace EmulatorUpdate
{
	// Takes over the launch of a game or Kodi when there is something to offer: the update (the
	// chord is held, see above) or the install of a missing emulator, and true is returned, so
	// that the caller launches nothing for now. `finished` is called when that is over: with true
	// if the emulator got installed, to launch it (never after an update). `emulator` is the
	// emulator's name, as in the systems' yaml, and `chordTime` the milliseconds to wait for the chord.
#ifdef __ANDROID__
	inline bool handleLaunch(Window*, const std::string&, int, const std::function<void(bool)>&) { return false; } // (there is no Retrobox)
#else
	bool handleLaunch(Window* window, const std::string& emulator, int chordTime, const std::function<void(bool)>& finished);
#endif
}

#endif // ES_APP_TASKS_EMULATOR_UPDATE_H
