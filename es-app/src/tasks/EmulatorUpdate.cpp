#include "tasks/EmulatorUpdate.h"

#include "InputManager.h"
#include "LocaleES.h"
#include "Window.h"
#include "guis/GuiMsgBox.h"
#include "utils/StringUtil.h"

#ifdef __ANDROID__
#include "ContentInstaller.h"
#include "platform/android/AndroidBridge.h"
#include "systems/SystemsConfigFiles.h"

namespace
{
#ifdef __aarch64__
	const char* const ABI = "arm64-v8a";
#else
	const char* const ABI = "armeabi-v7a";
#endif

	// The app of an emulator: the one that is installed, or else the first one that is for this device. Its command says which
	// ones it can be ("-n package/activity"). Without an url there is nothing to install it from
	SystemsConfig::Apk apkOf(const std::string& emulator, bool& installed)
	{
		const SystemsConfig::Config& config = SystemsConfigFiles::config();
		const SystemsConfig::Emulator* found = config.findEmulator(emulator);

		SystemsConfig::Apk first;
		installed = false;
		for (const std::string& command : found != nullptr ? found->alternatives() : std::vector<std::string>())
		{
			const std::string package = Utils::String::extractString(command, " -n ", "/", false);
			const auto it = config.apks.find(package);
			const SystemsConfig::Apk apk = it != config.apks.cend() ? it->second : SystemsConfig::Apk();

			installed = AndroidBridge::run("android-installed " + package) == 0;
			if (installed)
				return apk;

			if (first.url.empty() && (apk.abi.empty() || apk.abi == ABI))
				first = apk;
		}

		return first;
	}
}

bool EmulatorUpdate::handleLaunch(Window* window, const std::string& emulator, int chordTime, const std::function<void(bool)>& finished)
{
	bool installed;
	const SystemsConfig::Apk apk = apkOf(emulator, installed);
	if (window == nullptr || apk.url.empty() || (installed && !InputManager::getInstance()->waitReinstallChord(chordTime)))
		return false;

	const auto say = [&apk](const std::string& text) { return Utils::String::replace(text, "%s", apk.name); };
	const auto close = [finished] { finished(false); };

	const std::string content = apk.package + " " + apk.url + " " + apk.name;
	if (ContentInstaller::IsInQueue(ContentInstaller::CONTENT_APK_INSTALL, content))
	{
		window->pushGui(new GuiMsgBox(window, say(_("DOWNLOADING %s...")), _("OK"), close, ICON_INFORMATION));
		return true;
	}

	window->pushGui(new GuiMsgBox(window, say(installed ? _("Install %s again? It will be updated.") : _("%s is not installed. Install it now?")),
		_("YES"), [window, content, close] { ContentInstaller::Enqueue(window, ContentInstaller::CONTENT_APK_INSTALL, content); close(); },
		_("NO"), close));
	return true;
}
#else

#include "ApiSystem.h"
#include "Log.h"
#include "views/ViewController.h"
#include "utils/FileSystemUtil.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <sys/wait.h>
#include <vector>

namespace
{
	const int EXIT_NO_INSTALLER = 3; // (and, for a missing emulator, that there is nothing to offer)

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

	void say(Window* window, const std::string& text, const std::function<void(bool)>& finished)
	{
		window->pushGui(new GuiMsgBox(window, text, _("OK"), [finished] { finished(false); }, ICON_ERROR));
	}

	// The emulators there was nothing to offer for, with their executable (none: Retrobox has no installer for it).
	// Asking starts Python, so it is only asked again when the executable is gone
	std::map<std::string, std::string>& known()
	{
		static std::map<std::string, std::string> emulators;
		return emulators;
	}

	bool nothingToOffer(const std::string& emulator)
	{
		const auto it = known().find(emulator);
		return it != known().cend() && (it->second.empty() || Utils::FileSystem::isRegularFile(it->second));
	}

	// L1+R1 held: the emulator is offered to be updated, and the game is not started
	bool updateEmulator(Window* window, const std::string& retrobox, const std::string& emulator, const std::function<void(bool)>& finished)
	{
		LOG(LogInfo) << "The update chord is held: updating the emulator '" << emulator << "' instead of launching";

		if (!isPlainName(emulator))
		{
			say(window, _("Its emulator is unknown, so it can't be updated."), finished);
			return true;
		}

		std::vector<std::string> lines;
		int status = -1;
		const std::string quoted = Utils::FileSystem::getEscapedPath(retrobox);
		if (!runCommand(quoted + " --update-emulator-info " + emulator + " 2>/dev/null", lines, status))
		{
			say(window, _("Retrobox could not be asked about this emulator."), finished);
			return true;
		}

		if (status == EXIT_NO_INSTALLER)
		{
			say(window, Utils::String::replace(_("Retrobox has no installer for %s, so it can't be updated."), "%s", emulator), finished);
			return true;
		}

		if (status != 0 || lines.size() < 2 || lines[0].empty() || lines[1].empty())
		{
			LOG(LogError) << "'retrobox --update-emulator-info " << emulator << "' ended with status " << status;
			say(window, _("Retrobox could not be asked about this emulator."), finished);
			return true;
		}

		TaskView::Options options;
		options.label = lines[0];
		options.log = lines[1];
		options.reinstall = true;
		options.command = { retrobox, "--update-emulator", emulator };
		options.onClose = [finished](int) { finished(false); };
		ViewController::get()->openTask(options);
		return true;
	}

	// The emulator is missing: it is offered to be installed, and the game starts once it is
	bool installEmulator(Window* window, const std::string& retrobox, const std::string& emulator, const std::function<void(bool)>& finished)
	{
		// anything odd means there is nothing to offer: the launch goes on, and fails its usual way
		if (!isPlainName(emulator) || nothingToOffer(emulator))
			return false;

		std::vector<std::string> lines;
		int status = -1;
		const std::string quoted = Utils::FileSystem::getEscapedPath(retrobox);
		if (!runCommand(quoted + " --emulator-install-info " + emulator + " 2>/dev/null", lines, status))
			return false;

		if (status != 0)
		{
			// it is installed (its executable is printed), or Retrobox has no installer for it. Other: it could not tell
			if (status == EXIT_NO_INSTALLER)
				known()[emulator] = lines.empty() ? "" : lines[0];
			else
				LOG(LogWarning) << "'retrobox --emulator-install-info " << emulator << "' ended with status " << status;

			return false;
		}

		if (lines.size() < 3 || lines[0].empty() || lines[1].empty() || lines[2].empty())
			return false;

		LOG(LogInfo) << "The emulator '" << emulator << "' is missing: offering to install it";

		TaskView::Options options;
		options.label = lines[0];
		options.log = lines[1];
		options.command = { retrobox, "--install-emulator", lines[2] };
		options.onClose = [finished](int result) { finished(result == TaskView::EXIT_INSTALLED); };
		ViewController::get()->openTask(options);
		return true;
	}
}

namespace EmulatorUpdate
{
	bool handleLaunch(Window* window, const std::string& emulator, int chordTime, const std::function<void(bool)>& finished)
	{
		if (window == nullptr)
			return false;

		// no Retrobox, nothing to offer
		const std::string retrobox = retroboxScript("retrobox");
		if (!Utils::FileSystem::isRegularFile(retrobox))
			return false;

		if (InputManager::getInstance()->waitReinstallChord(chordTime))
			return updateEmulator(window, retrobox, emulator, finished);

		return installEmulator(window, retrobox, emulator, finished);
	}
}
#endif
