#pragma once
#ifndef ES_APP_GUIS_GUI_TASK_H
#define ES_APP_GUIS_GUI_TASK_H

#include "GuiComponent.h"
#include "components/ComponentGrid.h"
#include "components/NinePatchComponent.h"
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
// answer, as in a terminal). Used from the menus (the update) and by the `--task` mode of
// the frontend, which Retrobox's launcher runs for the emulators and the default content.
//
// Exit status: 0 done, 10 declined (or a download cancelled), 11 failed.
class GuiTask : public GuiComponent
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

		// Runs once the screen is gone, with the exit status
		std::function<void(int)> onClose;
	};

	GuiTask(Window* window, const Options& options);
	~GuiTask() override;

	bool input(InputConfig* config, Input input) override;
	void textInput(const char* text) override;
	void onSizeChanged() override;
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

	NinePatchComponent mBackground;
	ComponentGrid mGrid;
	std::shared_ptr<TextComponent> mMessage;
	std::shared_ptr<TaskOutputComponent> mOutput;
	std::shared_ptr<ComponentGrid> mButtonGrid;

	TaskTerminal mTerminal;
	std::unique_ptr<TaskProcess> mProcess;
	bool mClosing = false;
};

#endif // ES_APP_GUIS_GUI_TASK_H
