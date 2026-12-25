#include "tasks/SystemUpdate.h"

#include "ApiSystem.h"
#include "ContentInstaller.h"
#include "EmulationStation.h"
#include "GameSession.h"
#include "HttpReq.h"
#include "LocaleES.h"
#include "Log.h"
#include "Settings.h"
#include "SystemConf.h"
#include "SystemInfo.h"
#include "Window.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/TaskView.h"
#include "views/ViewController.h"

#include <rapidjson/document.h>

#include <cstdlib>
#include <sstream>
#include <thread>

namespace
{
	bool allowPrereleases()
	{
		return SystemConf::getInstance()->get("updates.allow_prereleases") == "1";
	}

	// ---------------------------------------------------------------------------------------------
	// is there something new?

	struct News
	{
		bool read = false;     // false: GitHub could not be asked
		std::string versions;  // a line for each package that has a new version, with the old one and the new one
	};

	// Compares versions number by number (0.1 is 0.1.0, and 0.1.0.20261222204902 is above both)
	bool isNewer(const std::string& version, const std::string& than)
	{
		const std::vector<std::string> left = Utils::String::split(version, '.'), right = Utils::String::split(than, '.');
		for (size_t i = 0; i < std::max(left.size(), right.size()); i++)
		{
			const long long a = i < left.size() ? atoll(left[i].c_str()) : 0, b = i < right.size() ? atoll(right[i].c_str()) : 0;
			if (a != b)
				return a > b;
		}
		return false;
	}

	// The highest version of a package in the releases of its repository: its files are <package>_<version>_<...><suffix>.
	// A .deb has the revision of its distribution too (0.1-1deb13), which is the same version for every one of them
	bool latestVersion(const std::string& package, bool prereleases, std::string& latest)
	{
#if defined(__ANDROID__) && defined(__aarch64__)
		const std::string suffix = "_android_arm64.apk";
#elif defined(__ANDROID__)
		const std::string suffix = "_android_armhf.apk";
#else
		const std::string suffix = ".deb";
#endif
		const char* api = getenv("RETROBOX_GITHUB_API"); // (as in retrobox-update)

		HttpReqOptions options;
		options.verifySsl = true;
		HttpReq request(std::string(api != nullptr ? api : "https://api.github.com") + "/repos/RetroboxProject/" + package + "/releases?per_page=30", &options);
		if (!request.wait())
		{
			LOG(LogWarning) << "SystemUpdate: cannot read the releases of " << package << ": " << request.getErrorMsg();
			return false;
		}

		rapidjson::Document releases;
		releases.Parse(request.getContent().c_str());
		if (releases.HasParseError() || !releases.IsArray())
			return false;

		const std::string prefix = package + "_";
		for (const auto& release : releases.GetArray())
		{
			if (!release.IsObject() || !release.HasMember("assets") || !release["assets"].IsArray())
				continue;

			if (!prereleases && release.HasMember("prerelease") && release["prerelease"].IsTrue())
				continue;

			for (const auto& asset : release["assets"].GetArray())
			{
				if (!asset.IsObject() || !asset.HasMember("name") || !asset["name"].IsString())
					continue;

				const std::string name = asset["name"].GetString();
				if (!Utils::String::startsWith(name, prefix) || !Utils::String::endsWith(name, suffix))
					continue;

				const std::string version = name.substr(prefix.size(), name.find_first_of("_-", prefix.size()) - prefix.size());
				if (latest.empty() || isNewer(version, latest))
					latest = version;
			}
		}

		return true;
	}

	News readNews(bool prereleases)
	{
		std::vector<std::pair<std::string, std::string>> installed = { { "retrostation", PROGRAM_VERSION_STRING } };
		if (!SystemInfo::retroboxVersion().empty())
			installed.insert(installed.begin(), std::make_pair("retrobox-core", SystemInfo::retroboxVersion()));

		News news;
		for (const auto& package : installed)
		{
			std::string latest;
			if (!latestVersion(package.first, prereleases, latest))
				return News();

			LOG(LogInfo) << "SystemUpdate: " << package.first << " " << package.second << ", the last one is " << (latest.empty() ? "none" : latest);
			if (!latest.empty() && isNewer(latest, package.second))
				news.versions += "\n" + package.first + ": " + package.second + " > " + latest;
		}

		news.read = true;
		return news;
	}

	// ---------------------------------------------------------------------------------------------
	// the update

	const char* const NXD_UPDATE = "/usr/bin/nxd-update";

	std::string environment(const char* name)
	{
		const char* value = getenv(name);
		return value == nullptr ? "" : value;
	}

	std::string inPath(const std::string& name)
	{
		std::stringstream paths(environment("PATH"));
		std::string dir;
		while (std::getline(paths, dir, ':'))
		{
			if (dir.empty())
				continue;

			const std::string candidate = dir + "/" + name;
			if (Utils::FileSystem::isRegularFile(candidate))
				return candidate;
		}
		return "";
	}

	// The command that updates the system, or none when this machine has no way of doing it here
	std::vector<std::string> command()
	{
		// The updater is only offered in Retrobox's system sessions, never on an ordinary Linux desktop.
		if (!Utils::Platform::isRetroboxSession())
			return {};

		std::vector<std::string> result;
		if (Utils::FileSystem::isRegularFile(NXD_UPDATE))
		{
			if (inPath("pkexec").empty())
			{
				LOG(LogInfo) << "SystemUpdate: nxd-update without pkexec: no system update";
				return {};
			}
			result = { "pkexec", "--disable-internal-agent", NXD_UPDATE };
		}
		else
		{
			const std::string updater = inPath("retrobox-update");
			if (updater.empty())
				return {};
			result = { updater };
		}

		if (allowPrereleases())
			result.push_back("--allow-prereleases");
		return result;
	}

	// Where the output of the update is saved
	std::string logFile()
	{
		std::string state = environment("RETROBOX_STATEDIR");
		if (state.empty())
		{
			std::string base = environment("XDG_STATE_HOME");
			if (base.empty())
				base = environment("HOME") + "/.local/state";
			state = base + "/retrobox";
		}
		return state + "/logs/update.log";
	}

	void start(Window* window)
	{
#ifdef __ANDROID__
		ContentInstaller::Enqueue(window, ContentInstaller::CONTENT_APP_UPDATE, allowPrereleases() ? "1" : "0");
#else
		TaskView::Options options;
		options.label = "Retrobox";
		options.command = command();
		options.log = logFile();
		options.update = true;
		options.confirmed = true;
		ViewController::get()->openTask(options);
#endif
	}

	std::string newVersionText()
	{
#ifdef __ANDROID__
		return _("THERE IS A NEW VERSION OF RETROSTATION");
#else
		return _("THERE IS A NEW VERSION OF RETROBOX");
#endif
	}

	void offer(Window* window, const std::string& text, const std::string& yes)
	{
		window->pushGui(new GuiMsgBox(window, text, yes, [window] { start(window); }, _("NOT NOW"), nullptr, ICON_INFORMATION));
	}
}

bool SystemUpdate::available()
{
#ifdef __ANDROID__
	return true;
#else
	return !command().empty();
#endif
}

void SystemUpdate::check(Window* window)
{
	const bool prereleases = allowPrereleases();
	window->pushGui(new GuiLoading<News>(window, _("LOOKING FOR UPDATES"),
		[prereleases](auto gui) { return readNews(prereleases); },
		[window](News news)
		{
			if (!news.versions.empty())
				offer(window, newVersionText() + "\n" + news.versions, _("UPDATE"));
			else if (!news.read)
				window->pushGui(new GuiMsgBox(window, _("THE RELEASES COULD NOT BE READ. TRY AGAIN LATER"), _("OK"), nullptr, ICON_ERROR));
			else
#ifdef __ANDROID__
				window->pushGui(new GuiMsgBox(window, _("RETROSTATION IS UP TO DATE"), _("OK"), nullptr, ICON_INFORMATION));
#else
				// (the updater also brings the emulators and the packages of the system, which are not looked at here)
				offer(window, _("Retrobox is up to date. Do you want to update the rest of the system?"), _("UPDATE"));
#endif
		}));
}

void SystemUpdate::checkAtStart(Window* window)
{
	if (!Settings::getInstance()->getBool("CheckUpdatesAtStart") || !available())
		return;

	// Not with the watchers of NetworkThread: the interface waits for them, and GitHub can take a while to answer
	const bool prereleases = allowPrereleases();
	std::thread([window, prereleases]
	{
		News news;
		for (int i = 0; i < 5 && !news.read; i++)
		{
			std::this_thread::sleep_for(std::chrono::seconds(i == 0 ? 5 : 60)); // (the network may not be there yet)
			news = readNews(prereleases);
		}

		if (news.versions.empty())
			return;

		window->postToUiThread([window, news]
		{
			// (never over a game or a menu)
			if (GameSession::isActive() || window->peekGui() != ViewController::get())
				window->displayNotificationMessage(_U("\uF019  ") + newVersionText());
			else
				offer(window, newVersionText() + "\n" + news.versions, _("UPDATE"));
		});
	}).detach();
}
