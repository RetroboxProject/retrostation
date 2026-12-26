#pragma once
#ifndef ES_APP_VIEWS_TASK_VIEW_H
#define ES_APP_VIEWS_TASK_VIEW_H

#include "GuiComponent.h"
#include "components/PageHeader.h"
#include "components/ComponentGrid.h"
#include "components/TextComponent.h"
#include "tasks/TaskProcess.h"
#include "tasks/TaskTerminal.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class TaskOutputComponent;

// The task screen: an installer, a download or the system's update, run full screen,
// showing what the command prints (and taking the keyboard for it: a password, a yes/no
// answer, as in a terminal). It is one of the sections of the main screen (see
// ViewController::openTask) and all there is in the `--task` mode of the frontend, which
// Retrobox's launcher runs for the emulators and the default content.
//
// Exit status: 0 done, 10 declined (or a download cancelled), 11 failed.
class TaskView : public GuiComponent
{
public:
	static const int EXIT_INSTALLED = 0;
	static const int EXIT_DECLINED = 10;
	static const int EXIT_FAILED = 11;

	struct Options
	{
		// What is installed or downloaded, as shown to the user
		std::string label;

		// The installer, or the downloader
		std::vector<std::string> command;

		// Where the output of the command is saved
		std::string log;

		// A file that must exist after a successful run
		std::string check;

		// The command downloads the label: run it right away, close when it succeeds
		bool download = false;

		// The label is installed: offer to install it again (to update it)
		bool reinstall = false;

		// The command updates the system (the label is not shown)
		bool update = false;

		// Something else, in its own words: the page, what is being done and what could not be. It closes when it succeeds
		std::string title;
		std::string doing;
		std::string failed;

		// It was already asked before opening this: run it right away
		bool confirmed = false;

		// Runs when the screen is done, with the exit status: who opened it takes it away
		std::function<void(int)> onClose;
	};

	TaskView(Window* window, const Options& options);
	~TaskView() override;

	bool input(InputConfig* config, Input input) override;
	void textInput(const char* text) override;
	void onSizeChanged() override;
	bool isPage() const override { return true; }
	void render(const Transform4x4f& parentTrans) override;
	std::vector<HelpPrompt> getHelpPrompts() override;

	// What a close leads to: whatever was going on is not launched
	int quitStatus() const;

private:
	enum class Phase { Ask, Running, Failed, Done };

	void setPhase(Phase phase);
	void layout();
	void start();
	void onOutput(const std::string& text);
	void onExit(int status);
	void fail(const std::string& line);
	void finish(int status);
	void back();
	void typeLine();
	std::string message() const;

	Options mOptions;
	Phase mPhase = Phase::Ask;

	ComponentGrid mGrid;
	std::unique_ptr<PageHeader> mHeader;
	std::shared_ptr<TextComponent> mMessage;
	std::shared_ptr<TaskOutputComponent> mOutput;
	std::shared_ptr<ComponentGrid> mButtonGrid;

	TaskTerminal mTerminal;
	std::unique_ptr<TaskProcess> mProcess;
	bool mClosing = false;
};

#endif // ES_APP_VIEWS_TASK_VIEW_H
