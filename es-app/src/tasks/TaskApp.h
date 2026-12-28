#pragma once
#ifndef ES_APP_TASKS_TASK_APP_H
#define ES_APP_TASKS_TASK_APP_H

// emulationstation --task: the task screen (see TaskView) alone, in a process of its own, which
// none of the frontend's memory stays resident in while a game runs.
//
//   emulationstation [--fullscreen-borderless] --task --label NAME --log FILE [--check FILE]
//       [--download [--hold] | --reinstall | --update] -- COMMAND [ARGUMENT...]
//
// Retrobox's launcher runs it when the emulator a game needs is not installed (it asks whether to
// install it, runs the installer and shows what it prints), and before the frontend starts, for the
// default content (--download runs the command right away and closes when it succeeds).
//
// With --hold, a download that succeeds does not close the screen: it prints "ready" and stays, so that
// the frontend does not show between it and the game, until the game's window has the focus (or SIGTERM).
//
// Exit status: 0 installed (launch the game), 10 declined (or download cancelled), 11 install
// failed, 12 no screen could be opened.
int runTask(int argc, char* argv[]);

#endif // ES_APP_TASKS_TASK_APP_H
