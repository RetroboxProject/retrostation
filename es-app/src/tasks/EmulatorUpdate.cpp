#include "tasks/EmulatorUpdate.h"

#include "ApiSystem.h"
#include "InputManager.h"
#include "LocaleES.h"
#include "Log.h"
#include "Window.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiTask.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <cstdio>
#include <cstring>
#include <sys/wait.h>

namespace
{
	const int EXIT_NO_INSTALLER = 3;

	// Names the command is given: what the systems' yaml has, nothing a shell could take
	bool isPlainName(const std::string& name)
	{
		if (name.empty())
			return false;

		for (const char c : name)
			if (!isalnum((unsigned char)c) && c != '-' && c != '_' && c != '.')
				return false;

		return true;
	}

	// What the command printed (its lines, without the end of line) and its exit status
	bool runCommand(const std::string& commandLine, std::vector<std::string>& lines, int& status)
	{
		FILE* pipe = popen(commandLine.c_str(), "r");
		if (pipe == nullptr)
			return false;

		char buffer[1024];
		while (fgets(buffer, sizeof(buffer), pipe) != nullptr)
		{
			std::string line = buffer;
			while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
				line.pop_back();

			lines.push_back(line);
		}

		const int result = pclose(pipe);
		status = WIFEXITED(result) ? WEXITSTATUS(result) : -1;
		return true;
	}

	void say(Window* window, const std::string& text)
	{
		window->pushGui(new GuiMsgBox(window, text, _("OK"), nullptr, ICON_ERROR));
	}
}

namespace EmulatorUpdate
{
	bool handleLaunch(Window* window, const std::string& emulator)
	{
		if (window == nullptr || !InputManager::getInstance()->isReinstallChordHeld())
			return false;

		// no Retrobox, no update: the chord means nothing
		const std::string retrobox = retroboxScript("retrobox");
		if (!Utils::FileSystem::isRegularFile(retrobox))
			return false;

		LOG(LogInfo) << "The update chord is held: updating the emulator '" << emulator << "' instead of launching";

		if (!isPlainName(emulator))
		{
			say(window, _("THE EMULATOR OF THIS GAME IS UNKNOWN, SO IT CAN'T BE UPDATED."));
			return true;
		}

		std::vector<std::string> lines;
		int status = -1;
		const std::string quoted = Utils::FileSystem::getEscapedPath(retrobox);
		if (!runCommand(quoted + " --update-emulator-info " + emulator + " 2>/dev/null", lines, status))
		{
			say(window, _("RETROBOX COULD NOT BE ASKED ABOUT THIS EMULATOR."));
			return true;
		}

		if (status == EXIT_NO_INSTALLER)
		{
			say(window, Utils::String::replace(_("RETROBOX HAS NO INSTALLER FOR %s, SO IT CAN'T BE UPDATED."), "%s", emulator));
			return true;
		}

		if (status != 0 || lines.size() < 2 || lines[0].empty() || lines[1].empty())
		{
			LOG(LogError) << "'retrobox --update-emulator-info " << emulator << "' ended with status " << status;
			say(window, _("RETROBOX COULD NOT BE ASKED ABOUT THIS EMULATOR."));
			return true;
		}

		GuiTask::Options options;
		options.label = lines[0];
		options.log = lines[1];
		options.reinstall = true;
		options.command = { retrobox, "--update-emulator", emulator };
		window->pushGui(new GuiTask(window, options));
		return true;
	}
}
