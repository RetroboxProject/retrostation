#ifdef __ANDROID__

#include "guis/GuiAndroidSetup.h"

#include "AndroidEmulators.h"
#include "LocaleES.h"
#include "Log.h"
#include "Paths.h"
#include "RomsFolder.h"
#include "SystemPicker.h"
#include "Settings.h"
#include "Window.h"
#include "components/SwitchComponent.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "platform/android/AndroidBridge.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/HomeView.h"
#include "views/ViewController.h"

#include <SDL_system.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <unistd.h>

namespace
{
	const char* const CONFIRMED = "AndroidSetup"; // the setting
	const int CHECK_TIME = 1000; // ms between two looks at what the user has given

	struct Permission
	{
		const char* name; // (the one of Permissions.kt)
		std::string title;
		std::string reason;
	};

	std::vector<Permission> permissions()
	{
		return
		{
			{ "files", _("ACCESS TO ALL THE FILES"), _("Android only lets the two folders below be read with it") },
			{ "home", _("HOME APP"), _("The home button of the device comes back here, from any emulator") },
			{ "power", _("STAY OPEN AND POWER MENU"), _("The frontend stays open behind a game, and the power button of the dock shows the power menu of Android. It is in the accessibility settings") },
			{ "usage", _("USAGE ACCESS"), _("To know how long each game was played") },
			{ "running", _("SEE WHAT IS OPEN"), _("To know which game is open and resume it, without root. It is given from a computer") },
			{ "updates", _("INSTALL UPDATES"), _("The new versions are installed from the frontend itself") },
			{ "notifications", _("NOTIFICATIONS"), _("To follow the downloads from Android, and to know when they end") },
		};
	}

	bool isGiven(const std::string& permission)
	{
		return AndroidBridge::run("android-permission " + permission) == 0;
	}

	void askFor(Window* window, const std::string& permission)
	{
		if (permission == "running") // (Android has no screen for it)
		{
			window->pushGui(new GuiMsgBox(window, _("Connect the device to a computer with adb and run this there, only once:") +
				"\n\nadb shell pm grant org.retrobox.retrostation android.permission.DUMP"
				"\nadb shell pm grant org.retrobox.retrostation android.permission.PACKAGE_USAGE_STATS", _("OK"), nullptr, ICON_INFORMATION));
			return;
		}

		if (AndroidBridge::run("android-permission " + permission + " ask") != 0)
			window->pushGui(new GuiMsgBox(window, _("THE SETTINGS OF THE SYSTEM COULD NOT BE OPENED"), _("OK"), nullptr, ICON_ERROR));
	}

	// The names of what is not there, in one text
	std::string missing()
	{
		std::vector<std::string> names;
		for (const auto& permission : permissions())
			if (!isGiven(permission.name))
				names.push_back(permission.name);

		if (RomsFolder::current().empty())
			names.push_back("roms");

		return Utils::String::join(names, ",");
	}

	// There is an "su" to ask for root with: it is not run, as the root manager would ask the user
	bool hasRoot()
	{
		const char* path = getenv("PATH");
		const auto folders = Utils::String::split(path != nullptr ? path : "", ':');
		return std::any_of(folders.cbegin(), folders.cend(), [](const std::string& folder) { return access((folder + "/su").c_str(), F_OK) == 0; });
	}

	void setRootMode(bool enabled)
	{
		if (!Settings::getInstance()->setBool("AndroidRootMode", enabled))
			return;

		Settings::getInstance()->saveFile();
		AndroidEmulators::rootModeChanged();
		HomeView::invalidate(true); // (the tile of what is open is only there if it is seen)
	}

	void toggleRootMode(Window* window)
	{
		if (Settings::getInstance()->getBool("AndroidRootMode"))
		{
			setRootMode(false);
			return;
		}

		// (it waits for what the user answers to the root manager)
		window->pushGui(new GuiLoading<bool>(window, _("ASKING FOR ROOT ACCESS..."),
			[](IGuiLoadingHandler*) { return AndroidBridge::run("android-root-test") == 0; },
			[window](bool given)
			{
				if (given)
					setRootMode(true);
				else
					window->pushGui(new GuiMsgBox(window, _("THE ROOT ACCESS WAS NOT GIVEN"), _("OK"), nullptr, ICON_ERROR));
			}));
	}

	// The data that there is goes to the new folder too, over nothing (the old one stays as it was)
	void setDataFolder(Window* window, const std::string& folder, bool atStart)
	{
		const std::string from = Paths::getDataPath();
		if (folder == from)
			return;

		window->pushGui(new GuiLoading<bool>(window, _("PREPARING THE DATA FOLDER..."),
			[from, folder](IGuiLoadingHandler*)
			{
				if (Utils::String::startsWith(folder, from + "/")) // (it cannot be copied into itself)
					return false;

				std::error_code error;
				for (const char* name : { "themes", "music", "wallpapers" })
					std::filesystem::create_directories(folder + "/" + name, error);

				if (!error && Utils::FileSystem::isDirectory(from))
					std::filesystem::copy(from, folder, std::filesystem::copy_options::recursive | std::filesystem::copy_options::skip_existing, error);

				if (error)
					LOG(LogError) << "Setup: the data folder " << folder << " cannot be used: " << error.message();
				return !error;
			},
			[window, folder, atStart](bool done)
			{
				if (!done)
				{
					window->pushGui(new GuiMsgBox(window, _("THAT FOLDER CANNOT BE USED:") + "\n" + folder, _("OK"), nullptr, ICON_ERROR));
					return;
				}

				Settings::getInstance()->setString("DataFolder", folder);
				Settings::getInstance()->saveFile();
				GuiAndroidSetup::useDataFolder(folder);
				if (!atStart) // (nothing is loaded yet then)
					window->postToUiThread([window] { ViewController::reloadAllGames(window, true); });
			}));
	}

	// The folders are given as a path, that can only be read with the first permission
	void withFiles(Window* window, const std::function<void()>& action)
	{
		if (isGiven("files"))
			action();
		else
			window->pushGui(new GuiMsgBox(window, _("THE ACCESS TO ALL THE FILES IS NEEDED FIRST"), _("OK"), [window] { askFor(window, "files"); }));
	}
}

void GuiAndroidSetup::useDataFolder(const std::string& folder)
{
	if (!folder.empty())
		Paths::setDataPath(folder);

	// (what the frontend makes for itself is not where the data is: it is in the folder of the app, --root, which does not
	// change from here. What the versions that had it all together left there comes to the data)
	const std::string& data = Paths::getDataPath();
	const std::string& root = Paths::getFrontendPath();
	if (root != data)
		for (const auto& folder : { std::make_pair("media", "media"), std::make_pair("pictures", "media"), std::make_pair("themes", "themes"),
			std::make_pair("music", "music"), std::make_pair("wallpapers", "wallpapers") })
			Utils::FileSystem::moveInto(root + "/" + folder.first, data + "/" + folder.second);

	const std::string mark = data + "/.nomedia";
	if (Utils::FileSystem::isDirectory(data) && !Utils::FileSystem::exists(mark))
	{
		Utils::FileSystem::writeAllText(mark, "");
		AndroidBridge::run("android-scan \"" + data + "\""); // (what the gallery had of it goes away)
	}
}

bool GuiAndroidSetup::checkDetection(Window* window)
{
	if (isGiven("running"))
		return true;

	window->displayNotificationMessage(_("The open game is not detected: the permission to see what is open is missing. It is in Permissions and folders"));
	return false;
}

// Since Android 13 the accessibility of an app that does not come from a store cannot be turned on until the user allows it in the
// info of the app, where the option only shows up after the first refusal. Root can allow it
void GuiAndroidSetup::askForPowerMenu(Window* window)
{
	const bool allowed = SDL_GetAndroidSDKVersion() < 33 ||
		(Settings::getInstance()->getBool("AndroidRootMode") && AndroidBridge::run("android-allow-restricted") == 0);

	const std::string text = _("TURN ON THE RETROSTATION SERVICE IN ACCESSIBILITY");
	const auto open = [window] { askFor(window, "power"); };
	if (allowed)
		window->pushGui(new GuiMsgBox(window, text, _("OK"), open, _("CANCEL"), nullptr));
	else
		window->pushGui(new GuiMsgBox(window, text + ".\n\n" + _("If Android refuses it, go to the info of the app, press the three dots and allow the restricted settings. Then try again."),
			_("ACCESSIBILITY"), open, _("APP INFO"), [window] { askFor(window, "info"); }, _("CANCEL"), nullptr));
}

void GuiAndroidSetup::openIfNeeded(Window* window)
{
	const std::string confirmed = Settings::getInstance()->getString(CONFIRMED);
	const auto known = Utils::String::split(confirmed, ',');
	const auto names = Utils::String::split(missing(), ',', true);
	// Once it was set up, only for what the frontend cannot do without. The rest comes and goes: Android takes the accessibility (the
	// power menu) away from an app that is forced to stop
	// (the notifications are asked once too to who set it up before they were there)
	const auto isNeeded = [&known](const std::string& name) { return (name == "files" || name == "roms" || name == "notifications") && std::find(known.cbegin(), known.cend(), name) == known.cend(); };
	if (!confirmed.empty() && std::none_of(names.cbegin(), names.cend(), isNeeded))
		return;

	LOG(LogInfo) << "Setup: missing " << missing() << ", confirmed " << confirmed;
	prepareStart(window);
	window->pushGui(new GuiAndroidSetup(window, true));
}

GuiAndroidSetup::GuiAndroidSetup(Window* window, bool atStart)
	: GuiWelcome(window, atStart, _("PERMISSIONS AND FOLDERS"))
{
	fill();
}

// All that the rows show
std::string GuiAndroidSetup::state() const
{
	return missing() + "|" + RomsFolder::current() + "|" + Settings::getInstance()->getString("DataFolder") + "|" + (hasRoot() ? "root" : "") +
		(Settings::getInstance()->getBool("AndroidRootMode") ? "+" : "-");
}

void GuiAndroidSetup::fill()
{
	Window* window = mWindow;
	const int cursor = mMenu.getCursorIndex();
	mShown = state();
	mMenu.clear();

	// (a switch only shows how it stands: the row does what is needed to change it)
	const auto addRow = [this, cursor](const std::string& title, const std::string& text, const std::shared_ptr<GuiComponent>& shown, const std::function<void()>& action)
	{
		mMenu.addWithDescription(title, text, shown, action, "", mMenu.size() == cursor, true);
	};

	mMenu.addGroup(_("PERMISSIONS"));
	for (const auto& permission : permissions())
	{
		const std::string name = permission.name;
		addRow(permission.title, permission.reason, std::make_shared<SwitchComponent>(window, isGiven(name)), [window, name]
		{
			if (name == "power" && !isGiven(name))
				askForPowerMenu(window);
			else
				askFor(window, name);
		});
	}

	if (hasRoot())
		addRow(_("ROOT MODE"), _("To know which game is open, to resume it and to close it. The home screen follows on the next start"),
			std::make_shared<SwitchComponent>(window, Settings::getInstance()->getBool("AndroidRootMode")), [window] { toggleRootMode(window); });
	else
		addRow(_("ROOT MODE"), _("This device has no root access. It is not needed: it is only to close the open games from here"), nullptr, nullptr);

	mMenu.addGroup(_("FOLDERS"));

	const bool atStart = mAtStart;
	const std::string roms = RomsFolder::current();
	addRow(_("ROMS FOLDER"), roms.empty() ? _("NOT SET") : roms, makeArrow(window), [window, atStart]
	{
		// (at the start there are no games to load again: they come later)
		withFiles(window, [window, atStart] { RomsFolder::choose(window, atStart ? std::function<void()>([] {}) : nullptr); });
	});

	const std::string data = Settings::getInstance()->getString("DataFolder");
	addRow(_("DATA FOLDER"), _("Music, themes and wallpapers") + "\n" + (data.empty() ? _("Inside the app") : data), makeArrow(window), [window, data, atStart]
	{
		withFiles(window, [window, data, atStart]
		{
			SystemPicker::folder(window, _("DATA FOLDER"), data, [window, atStart](const std::string& folder) { setDataFolder(window, folder, atStart); });
		});
	});
}

void GuiAndroidSetup::confirm()
{
	// (never empty: that is a frontend that was not set up yet)
	Settings::getInstance()->setString(CONFIRMED, "done," + missing());
	Settings::getInstance()->saveFile();
	close();
}

void GuiAndroidSetup::update(int deltaTime)
{
	mSinceCheck += deltaTime;
	if (mSinceCheck >= CHECK_TIME)
	{
		mSinceCheck = 0;
		if (state() != mShown)
			fill();
	}

	GuiWelcome::update(deltaTime); // (it may be the end of it)
}

#endif // __ANDROID__
