#pragma once
#ifndef ES_APP_TASKS_TASK_PROCESS_H
#define ES_APP_TASKS_TASK_PROCESS_H

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Window;

// The command of a task (an installer, a download, the system's update), run in a
// pseudo-terminal.
//
// The command gets a real terminal (a pty), so whatever asks the user something (sudo's
// password prompt, a git credential...) works as in any terminal emulator: the screen
// writes the keys to the pty and shows what comes back, echo included. The command is the
// leader of a session of its own, with the pty as its controlling terminal (sudo reads
// the password from /dev/tty), so it and everything it started can be stopped together.
//
// One thread waits on the pty (poll, so it sleeps until there is output), copies
// everything to a log file and hands the text to the UI thread, in a few big pieces
// instead of many small ones. When the command is gone, what is left in the pty is still
// read, but a leftover child of it holding the pty open does not keep the thread waiting.
class TaskProcess
{
public:
	// onOutput and onExit run on the UI thread (and never after the destructor)
	TaskProcess(Window* window, const std::function<void(const std::string&)>& onOutput, const std::function<void(int)>& onExit);

	// Stops the command (and what it started) and waits for that
	~TaskProcess();

	// Where the output of a task is saved, with the rest of the logs of Retrobox
	static std::string logPath(const std::string& name);

	// Starts `command` in a pty of `columns` x `rows`, saving its output to `logPath`
	bool start(const std::vector<std::string>& command, const std::string& logPath, int columns, int rows);

	void resize(int columns, int rows);

	// Keyboard input for the command (ignored once it is gone)
	void write(const std::string& data);

private:
	struct Shared
	{
		std::mutex mutex;
		std::string output;
		bool outputPosted = false;
		bool alive = true; // the owner still exists
		std::function<void(const std::string&)> onOutput;
		std::function<void(int)> onExit;
	};

	void pump(int master, int log, int pid);

	Window* mWindow;
	std::shared_ptr<Shared> mShared;
	std::thread mThread;
	std::atomic<bool> mStop { false };
	int mMaster = -1;
};

#endif // ES_APP_TASKS_TASK_PROCESS_H
