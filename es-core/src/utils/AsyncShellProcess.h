#pragma once

#ifndef WIN32

#include "utils/ShellPath.h"
#include <cerrno>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace Utils
{
namespace Platform
{
// Owns one shell child. start() and poll() must be called from the same thread.
// Destruction waits for a live child: callers must keep this object until poll()
// reports completion, and must decide how to handle application shutdown.
class AsyncShellProcess
{
public:
	enum class State { Idle, Running, Exited, Error };

	AsyncShellProcess() = default;
	AsyncShellProcess(const AsyncShellProcess&) = delete;
	AsyncShellProcess& operator=(const AsyncShellProcess&) = delete;

	~AsyncShellProcess()
	{
		if (mState == State::Running)
		{
			int status;
			while (waitpid(mChild, &status, 0) < 0 && errno == EINTR) {}
		}
	}

	// The caller supplies the complete shell command, including redirection.
	// A successful fork is not proof that the command itself started successfully.
	bool start(const std::string& command)
	{
		if (mState != State::Idle || command.empty())
			return false;

		pid_t child = fork();
		if (child < 0)
		{
			mError = errno;
			mState = State::Error;
			return false;
		}
		if (child == 0)
		{
			execl(ES_SHELL_PATH, "sh", "-c", command.c_str(), static_cast<char*>(nullptr));
			_exit(127);
		}

		mChild = child;
		mState = State::Running;
		return true;
	}

	// Does not block. Once Exited or Error is returned, that result is stable.
	State poll()
	{
		if (mState != State::Running)
			return mState;

		int status = 0;
		pid_t result = waitpid(mChild, &status, WNOHANG);
		if (result == 0 || (result < 0 && errno == EINTR))
			return mState;
		if (result < 0)
		{
			mError = errno;
			mState = State::Error;
			return mState;
		}
		if (WIFEXITED(status))
			mExitCode = WEXITSTATUS(status);
		else if (WIFSIGNALED(status))
			mExitCode = 128 + WTERMSIG(status);
		else
		{
			mError = ECHILD;
			mState = State::Error;
			return mState;
		}
		mState = State::Exited;
		return mState;
	}

	State state() const { return mState; }
	// Only valid after poll() reports Exited.
	int exitCode() const { return mExitCode; }
	// errno from fork() or waitpid(), only valid in Error state.
	int error() const { return mError; }

private:
	pid_t mChild = -1;
	State mState = State::Idle;
	int mExitCode = 0;
	int mError = 0;
};
}
}

#endif // !WIN32
