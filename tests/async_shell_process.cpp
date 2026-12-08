#include "../es-core/src/utils/AsyncShellProcess.h"

#include <cassert>
#include <chrono>
#include <csignal>
#include <thread>

using Utils::Platform::AsyncShellProcess;

static void waitForExit(AsyncShellProcess& process, int code)
{
	for (int i = 0; i < 500 && process.poll() == AsyncShellProcess::State::Running; ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	assert(process.poll() == AsyncShellProcess::State::Exited);
	assert(process.exitCode() == code);
}

int main()
{
	AsyncShellProcess process;
	assert(process.state() == AsyncShellProcess::State::Idle);
	assert(!process.start(""));
	assert(process.start("sleep 0.2; exit 42"));
	assert(!process.start("exit 0"));
	assert(process.poll() == AsyncShellProcess::State::Running);
	waitForExit(process, 42);
	assert(!process.start("exit 0"));

	AsyncShellProcess killed;
	assert(killed.start("kill -TERM $$"));
	waitForExit(killed, 128 + SIGTERM);

	AsyncShellProcess success;
	assert(success.start("exit 0"));
	waitForExit(success, 0);
}
