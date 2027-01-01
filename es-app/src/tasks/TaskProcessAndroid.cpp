#include "tasks/TaskProcess.h"

#include "ApiSystem.h"
#include "LocaleES.h"
#include "Window.h"
#include "platform/android/AndroidBridge.h"
#include "utils/StringUtil.h"
#include "views/TaskView.h"

// On Android what runs is the installation of an app: the command is the one of the bridge ("android-install PACKAGE URL") and the
// name of the app. What happens is told in the terminal, as a program does

TaskProcess::TaskProcess(Window* window, const std::function<void(const std::string&)>& onOutput, const std::function<void(int)>& onExit)
	: mWindow(window), mShared(std::make_shared<Shared>())
{
	mShared->onOutput = onOutput;
	mShared->onExit = onExit;
}

TaskProcess::~TaskProcess()
{
	if (!mShared->alive)
		return;

	mShared->alive = false;
	AndroidBridge::run("android-install-cancel");
}

// (nothing waits for the thread: the network can take a while to let go of it)
bool TaskProcess::start(const std::vector<std::string>& command, const std::string&, int, int)
{
	Window* window = mWindow;
	const std::shared_ptr<Shared> shared = mShared;

	std::thread([window, shared, command]
	{
		const auto say = [window, shared](const std::string& text)
		{
			window->postToUiThread([shared, text] { if (shared->alive) shared->onOutput(text); });
		};

		// (in the notifications of Android too: this screen can be left behind)
		const int task = AndroidBridge::noticesOn() ? AndroidBridge::newTaskId() : 0;

		// (each one goes over the last one)
		const auto result = ApiSystem::getInstance()->installApk(command[0], command[1], [&say, &command, task](const std::string& text)
		{
			say("\r\x1b[K" + text);
			if (task == 0)
				return;

			const int percent = AndroidBridge::updateProgress();
			if (percent < 100)
				AndroidBridge::taskProgress(task, command[1], Utils::String::replace(text, " >>>", ""), percent);
			else
				AndroidBridge::taskEnd(task); // (downloaded: what is left is the question of Android and what comes of it)
		});
		say("\r\n" + Utils::String::replace(result.first, "\n", "\r\n") + "\r\n");

		if (task != 0)
		{
			AndroidBridge::taskEnd(task);

			const std::string outcome = result.second == 0 ? Utils::String::replace(_("%s is installed"), "%s", command[1]) : result.first;
			if (!outcome.empty()) // (nothing to tell of what was cancelled)
				AndroidBridge::notice(outcome);
		}

		if (result.second == AndroidBridge::RESULT_DENIED)
			AndroidBridge::run("android-permission updates ask");

		const int status = result.second == AndroidBridge::RESULT_CANCELLED ? TaskView::EXIT_DECLINED : result.second;
		window->postToUiThread([shared, status]
		{
			if (!shared->alive)
				return;

			shared->alive = false;
			shared->onExit(status);
		});
	}).detach();

	return true;
}

void TaskProcess::resize(int, int) {}
void TaskProcess::write(const std::string&) {}
