#include "tasks/TaskProcess.h"

#include "Log.h"
#include "Paths.h"
#include "Window.h"
#include "utils/FileSystemUtil.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

extern char** environ;

namespace
{
	// The terminal (see TaskTerminal). There may be only a controller: apt's debconf questions take their
	// defaults, and nothing is left waiting in a pager
	const char* const ENVIRONMENT[][2] = {
		{ "TERM", "xterm-256color" },
		{ "COLORTERM", "truecolor" },
		{ "PAGER", "cat" },
		{ "PYTHONUNBUFFERED", "1" },
		{ "DEBIAN_FRONTEND", "noninteractive" },
	};

	const size_t READ_SIZE = 65536;

	// How often the thread looks whether the command has ended, when there is no output to wake it
	const int POLL_EVERY_MS = 100;

	// How long a command has to stop after SIGTERM before it is killed
	const std::chrono::seconds TERMINATE_WAIT(5);

	// The environment of the command: ours, with the terminal's variables set
	std::vector<std::string> childEnvironment()
	{
		std::vector<std::string> result;

		for (char** entry = environ; entry != nullptr && *entry != nullptr; entry++)
		{
			bool replaced = false;
			for (const auto& pair : ENVIRONMENT)
			{
				const size_t length = strlen(pair[0]);
				if (strncmp(*entry, pair[0], length) == 0 && (*entry)[length] == '=')
					replaced = true;
			}

			if (!replaced)
				result.push_back(*entry);
		}

		for (const auto& pair : ENVIRONMENT)
			result.push_back(std::string(pair[0]) + "=" + pair[1]);

		return result;
	}

	void setSize(int master, int columns, int rows)
	{
		struct winsize size = {};
		size.ws_col = (unsigned short)columns;
		size.ws_row = (unsigned short)rows;
		ioctl(master, TIOCSWINSZ, &size);
	}
}

TaskProcess::TaskProcess(Window* window, const std::function<void(const std::string&)>& onOutput, const std::function<void(int)>& onExit)
	: mWindow(window), mShared(std::make_shared<Shared>())
{
	mShared->onOutput = onOutput;
	mShared->onExit = onExit;
}

std::string TaskProcess::logPath(const std::string& name)
{
	const auto environment = [](const char* variable) { const char* value = getenv(variable); return std::string(value != nullptr ? value : ""); };

	std::string state = environment("RETROBOX_STATEDIR");
	if (state.empty())
	{
		const std::string base = environment("XDG_STATE_HOME");
		state = (base.empty() ? environment("HOME") + "/.local/state" : base) + "/" + Paths::getFolderName();
	}
	return state + "/logs/" + name + ".log";
}

TaskProcess::~TaskProcess()
{
	{
		std::lock_guard<std::mutex> lock(mShared->mutex);
		mShared->alive = false;
	}

	mStop = true;

	if (mThread.joinable())
		mThread.join();

	if (mMaster >= 0)
		close(mMaster);
}

bool TaskProcess::start(const std::vector<std::string>& command, const std::string& logPath, int columns, int rows)
{
	if (command.empty())
		return false;

	const int master = posix_openpt(O_RDWR | O_NOCTTY);
	if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0)
	{
		LOG(LogError) << "TaskProcess: cannot open a pseudo-terminal: " << strerror(errno);
		if (master >= 0)
			close(master);

		return false;
	}

	char slaveName[128];
	if (ptsname_r(master, slaveName, sizeof(slaveName)) != 0)
	{
		close(master);
		return false;
	}

	setSize(master, columns, rows);

	// what is typed is UTF-8: a backspace takes a whole letter
	struct termios settings;
	if (tcgetattr(master, &settings) == 0)
	{
		settings.c_iflag |= IUTF8;
		tcsetattr(master, TCSANOW, &settings);
	}

	// all that the child needs is prepared before the fork: it only calls what is safe there
	std::vector<std::string> environment = childEnvironment();
	std::vector<char*> envp;
	for (std::string& entry : environment)
		envp.push_back(&entry[0]);

	envp.push_back(nullptr);

	std::vector<std::string> arguments = command;
	std::vector<char*> argv;
	for (std::string& argument : arguments)
		argv.push_back(&argument[0]);

	argv.push_back(nullptr);

	const pid_t pid = fork();
	if (pid < 0)
	{
		LOG(LogError) << "TaskProcess: cannot fork: " << strerror(errno);
		close(master);
		return false;
	}

	if (pid == 0)
	{
		// a session of its own, with the pty as its controlling terminal
		setsid();

		const int slave = open(slaveName, O_RDWR);
		if (slave < 0)
			_exit(127);

		ioctl(slave, TIOCSCTTY, 0);
		dup2(slave, 0);
		dup2(slave, 1);
		dup2(slave, 2);

		for (int fd = 3; fd < 1024; fd++)
			close(fd);

		// ES may have been started with some of them blocked or ignored: Ctrl+C has to work
		sigset_t all;
		sigfillset(&all);
		sigprocmask(SIG_UNBLOCK, &all, nullptr);
		for (int number = 1; number < NSIG; number++)
			signal(number, SIG_DFL);

		execvpe(argv[0], argv.data(), envp.data());
		_exit(127);
	}

	mMaster = master;
	fcntl(master, F_SETFL, fcntl(master, F_GETFL) | O_NONBLOCK);

	int log = -1;
	const std::string directory = Utils::FileSystem::getParent(logPath);
	if (!directory.empty())
		Utils::FileSystem::createDirectory(directory);

	log = open(logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (log < 0)
		LOG(LogWarning) << "TaskProcess: cannot write " << logPath << ": " << strerror(errno);

	mThread = std::thread([this, master, log, pid] { pump(master, log, (int)pid); });
	return true;
}

void TaskProcess::resize(int columns, int rows)
{
	if (mMaster >= 0)
		setSize(mMaster, columns, rows);
}

void TaskProcess::write(const std::string& data)
{
	if (data.empty() || mMaster < 0)
		return;

	// a full pty (nobody reads it) drops the keys instead of blocking
	size_t done = 0;
	while (done < data.size())
	{
		const ssize_t count = ::write(mMaster, data.data() + done, data.size() - done);
		if (count <= 0)
			break;

		done += (size_t)count;
	}
}

// Thread body: pty -> log file + UI thread, then the exit status
void TaskProcess::pump(int master, int log, int pid)
{
	std::vector<char> buffer(READ_SIZE);
	std::shared_ptr<Shared> shared = mShared;
	Window* window = mWindow;

	bool ended = false;
	bool terminating = false;
	std::chrono::steady_clock::time_point since;
	int status = 0;

	while (true)
	{
		if (mStop && !terminating && !ended)
		{
			kill(-pid, SIGTERM);
			terminating = true;
			since = std::chrono::steady_clock::now();
		}

		if (terminating && !ended && std::chrono::steady_clock::now() - since >= TERMINATE_WAIT)
			kill(-pid, SIGKILL);

		if (!ended && waitpid(pid, &status, WNOHANG) == pid)
			ended = true;

		// once the command is gone, only what is already in the pty
		struct pollfd fd;
		fd.fd = master;
		fd.events = POLLIN;
		fd.revents = 0;

		const bool ready = poll(&fd, 1, ended ? 0 : POLL_EVERY_MS) > 0;
		if (!ready)
		{
			if (ended)
				break;

			continue;
		}

		const ssize_t count = read(master, buffer.data(), buffer.size());
		if (count > 0)
		{
			if (log >= 0)
			{
				ssize_t written = ::write(log, buffer.data(), (size_t)count);
				(void)written;
			}

			bool post = false;
			{
				std::lock_guard<std::mutex> lock(shared->mutex);
				shared->output.append(buffer.data(), (size_t)count);
				post = !shared->outputPosted;
				shared->outputPosted = true;
			}

			if (post)
			{
				window->postToUiThread([shared]
				{
					std::string text;
					std::function<void(const std::string&)> callback;
					{
						std::lock_guard<std::mutex> lock(shared->mutex);
						shared->outputPosted = false;
						text.swap(shared->output);
						if (shared->alive)
							callback = shared->onOutput;
					}

					if (callback && !text.empty())
						callback(text);
				});
			}
		}
		else if (ended)
		{
			// EIO: nobody has the pty open any more
			break;
		}
		else if (count == 0 || (errno != EAGAIN && errno != EINTR))
		{
			// the slave side is closed: the command is on its way out
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
		}
	}

	// a leftover child holding the pty open does not matter now; the command itself has to
	// be reaped for its status
	while (!ended)
	{
		const pid_t result = waitpid(pid, &status, WNOHANG);
		if (result == pid)
			break;

		if (result < 0)
		{
			status = 0;
			break;
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(20));
	}

	if (log >= 0)
		close(log);

	int code = 1;
	if (WIFEXITED(status))
		code = WEXITSTATUS(status);
	else if (WIFSIGNALED(status))
		code = 128 + WTERMSIG(status);

	window->postToUiThread([shared, code]
	{
		std::function<void(int)> callback;
		{
			std::lock_guard<std::mutex> lock(shared->mutex);
			if (shared->alive)
				callback = shared->onExit;
		}

		if (callback)
			callback(code);
	});
}
