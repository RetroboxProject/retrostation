#include "SystemPicker.h"

#include "LocaleES.h"
#include "Window.h"

#ifdef __ANDROID__
#include "guis/GuiMsgBox.h"
#include "platform/android/AndroidBridge.h"

// What waits for the answer
static std::function<void(int state, const std::string& result)> sWaiting;

static void ask(Window* window, bool picture, const std::string& problem, const std::function<void(const std::string&)>& onChosen)
{
	if (sWaiting != nullptr)
		return;

	AndroidBridge::pickReset();
	if (!AndroidBridge::pickStart(picture))
	{
		window->pushGui(new GuiMsgBox(window, _("THE PICKER OF ANDROID COULD NOT BE OPENED"), _("OK"), nullptr));
		return;
	}

	sWaiting = [window, problem, onChosen](int state, const std::string& result)
	{
		if (state == 2 && !result.empty())
			onChosen(result);
		else if (!result.empty())
			window->pushGui(new GuiMsgBox(window, problem + "\n" + result, _("OK"), nullptr));
		// (empty: the user cancelled)
	};
}

void SystemPicker::folder(Window* window, const std::string& /*title*/, const std::string& /*selected*/, const std::function<void(const std::string&)>& onFolder)
{
	ask(window, false, _("THAT FOLDER CANNOT BE USED:"), onFolder);
}

void SystemPicker::image(Window* window, const std::string& /*title*/, const std::string& /*selected*/, const std::function<void(const std::string&)>& onImage)
{
	ask(window, true, _("THAT IMAGE CANNOT BE USED:"), onImage);
}

void SystemPicker::update()
{
	if (sWaiting == nullptr)
		return;

	const int state = AndroidBridge::pickState();
	if (state == 1)
		return; // the user is still choosing

	const auto waiting = sWaiting;
	sWaiting = nullptr;

	const std::string result = AndroidBridge::pickResult();
	AndroidBridge::pickReset();
	waiting(state, result);
}

#else
#include "Paths.h"
#include "guis/GuiFileBrowser.h"
#include "utils/FileSystemUtil.h"

static void browse(Window* window, const std::string& title, const std::string& folder, const std::string& selected, GuiFileBrowser::FileTypes type, const std::function<void(const std::string&)>& onChosen)
{
	window->pushGui(new GuiFileBrowser(window, folder.empty() ? Paths::getHomePath() : folder, selected, type, [onChosen](const std::string& path)
	{
		if (!path.empty())
			onChosen(path);
	}, title));
}

void SystemPicker::folder(Window* window, const std::string& title, const std::string& selected, const std::function<void(const std::string&)>& onFolder)
{
	browse(window, title, Utils::FileSystem::isDirectory(selected) ? selected : "", selected, GuiFileBrowser::DIRECTORY, onFolder);
}

void SystemPicker::image(Window* window, const std::string& title, const std::string& selected, const std::function<void(const std::string&)>& onImage)
{
	browse(window, title, Utils::FileSystem::exists(selected) ? Utils::FileSystem::getParent(selected) : "", selected, GuiFileBrowser::IMAGES, onImage);
}

void SystemPicker::update() { }
#endif
