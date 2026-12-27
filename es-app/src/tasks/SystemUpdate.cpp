#include "tasks/SystemUpdate.h"

#include "ApiSystem.h"
#include "ContentInstaller.h"
#include "EmulationStation.h"
#include "GameSession.h"
#include "LocaleES.h"
#include "Log.h"
#include "Settings.h"
#include "Window.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "utils/Platform.h"
#include "utils/StringUtil.h"
#include "views/TaskView.h"
#include "views/ViewController.h"

#ifdef __ANDROID__
#include "HttpReq.h"

#include <rapidjson/document.h>
#endif

#include <cstdlib>
#include <thread>

namespace
{
	// ---------------------------------------------------------------------------------------------
	// is there something new?

	struct News
	{
		bool read = false;     // false: whoever knows could not be asked
		std::string versions;  // a line for each package that has a new version, with the old one and the new one
		std::string system;    // and the one of the system: its channel, and how many of its packages have one
	};

#ifdef __ANDROID__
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

	// The highest version of the app in the releases of its repository: its files are retrostation_<version>_android_<...>.apk
	bool latestVersion(bool prereleases, std::string& latest)
	{
#ifdef __aarch64__
		const std::string suffix = "_android_arm64.apk";
#else
		const std::string suffix = "_android_armhf.apk";
#endif

		HttpReqOptions options;
		options.verifySsl = true;
		HttpReq request("https://api.github.com/repos/RetroboxProject/retrostation/releases?per_page=30", &options);
		if (!request.wait())
		{
			LOG(LogWarning) << "SystemUpdate: cannot read the releases: " << request.getErrorMsg();
			return false;
		}

		rapidjson::Document releases;
		releases.Parse(request.getContent().c_str());
		if (releases.HasParseError() || !releases.IsArray())
			return false;

		const std::string prefix = "retrostation_";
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

				const std::string version = name.substr(prefix.size(), name.find('_', prefix.size()) - prefix.size());
				if (latest.empty() || isNewer(version, latest))
					latest = version;
			}
		}

		return true;
	}

	News readNews(bool)
	{
		std::string latest;
		News news;
		news.read = latestVersion(ApiSystem::getInstance()->allowsPrereleases(), latest);
		if (news.read && !latest.empty() && isNewer(latest, PROGRAM_VERSION_STRING))
			news.versions = std::string("\nretrostation: ") + PROGRAM_VERSION_STRING + " > " + latest;
		return news;
	}
#else
	// Retrobox's parts and, on a console, the packages of the machine. With refresh it is what there is right now, else what it knew
	// today
	News readNews(bool refresh)
	{
		News news;
		std::vector<std::string> pending;
		news.read = ApiSystem::getInstance()->getPendingPackages(pending, refresh);
		for (const std::string& line : pending)
		{
			LOG(LogInfo) << "SystemUpdate: pending: " << line;

			const std::vector<std::string> words = Utils::String::split(line, ' ');
			if (words.size() == 4 && words[2] == ">") // retrobox-core 0.10 > 0.11
				news.versions += "\n" + words[0] + ": " + words[1] + " > " + words[3];
			else if (words.size() == 3 && atoi(words[2].c_str()) > 0) // Debian trixie 12
				news.system += "\n" + words[0] + " (" + words[1] + "): " + Utils::String::replace(_("%s packages"), "%s", words[2]);
		}
		return news;
	}
#endif

	// ---------------------------------------------------------------------------------------------
	// the update

#ifndef __ANDROID__
	std::string withRetrobox(const std::string& text) { return Utils::String::replace(text, "%s", "RETROBOX"); }
#endif

	void start(Window* window)
	{
#ifdef __ANDROID__
		ContentInstaller::Enqueue(window, ContentInstaller::CONTENT_APP_UPDATE, ApiSystem::getInstance()->allowsPrereleases() ? "1" : "0");
#else
		TaskView::Options options;
		options.label = "Retrobox";
		options.command = ApiSystem::getInstance()->getUpdateCommand();
		options.log = TaskProcess::logPath("update");
		options.confirmed = true;
		options.update = ApiSystem::getInstance()->hasConsoleSettings();
		if (!options.update)
		{
			options.title = _("UPDATES");
			options.doing = withRetrobox(_("UPDATING %s"));
			options.failed = withRetrobox(_("COULD NOT UPDATE %s"));
			options.onClose = [window](int status)
			{
				if (status == TaskView::EXIT_INSTALLED)
					window->pushGui(new GuiMsgBox(window, _("Retrobox is up to date. Do you want to restart it now, to use what changed?"),
						_("YES"), [] { Utils::Platform::quitES(Utils::Platform::QuitMode::RESTART); }, _("NOT NOW"), nullptr, ICON_INFORMATION));
			};
		}
		ViewController::get()->openTask(options);
#endif
	}

	std::string newVersionText(const News& news)
	{
		if (news.versions.empty())
			return _("THERE ARE UPDATES OF THE SYSTEM");
#ifdef __ANDROID__
		return _("THERE IS A NEW VERSION OF RETROSTATION");
#else
		return _("THERE IS A NEW VERSION OF RETROBOX");
#endif
	}

	void offer(Window* window, const std::string& text, const std::string& yes)
	{
#ifndef __ANDROID__
		if (ApiSystem::getInstance()->getUpdateCommand().empty()) // (it was installed in some other way, and is updated in the same one)
		{
			window->pushGui(new GuiMsgBox(window, text, _("OK"), nullptr, ICON_INFORMATION));
			return;
		}
#endif
		window->pushGui(new GuiMsgBox(window, text, yes, [window] { start(window); }, _("NOT NOW"), nullptr, ICON_INFORMATION));
	}
}

bool SystemUpdate::available()
{
#ifdef __ANDROID__
	return true;
#else
	return ApiSystem::getInstance()->hasConsoleSettings() || ApiSystem::getInstance()->hasRetroboxInstaller();
#endif
}

void SystemUpdate::check(Window* window)
{
	window->pushGui(new GuiLoading<News>(window, _("LOOKING FOR UPDATES"),
		[](auto gui) { return readNews(true); },
		[window](News news)
		{
			if (!news.versions.empty() || !news.system.empty())
				offer(window, newVersionText(news) + "\n" + news.versions + news.system, _("UPDATE"));
			else if (!news.read)
				window->pushGui(new GuiMsgBox(window, _("THE RELEASES COULD NOT BE READ. TRY AGAIN LATER"), _("OK"), nullptr, ICON_ERROR));
			else
#ifdef __ANDROID__
				window->pushGui(new GuiMsgBox(window, _("RETROSTATION IS UP TO DATE"), _("OK"), nullptr, ICON_INFORMATION));
#else
			if (!ApiSystem::getInstance()->hasConsoleSettings())
				window->pushGui(new GuiMsgBox(window, withRetrobox(_("%s IS UP TO DATE")), _("OK"), nullptr, ICON_INFORMATION));
			else // (the machine's own updater can bring something else: nx-debian's)
				offer(window, _("Retrobox is up to date. Do you want to update the rest of the system?"), _("UPDATE"));
#endif
		}));
}

void SystemUpdate::checkAtStart(Window* window)
{
	if (!Settings::getInstance()->getBool("CheckUpdatesAtStart") || !available())
		return;

	// Not with the watchers of NetworkThread: the interface waits for them, and this can take a while to answer
	std::thread([window]
	{
		News news;
		for (int i = 0; i < 5 && !news.read; i++)
		{
			std::this_thread::sleep_for(std::chrono::seconds(i == 0 ? 5 : 60)); // (the network may not be there yet)
			news = readNews(false);
		}

		if (news.versions.empty() && news.system.empty())
			return;

		window->postToUiThread([window, news]
		{
			// (never over a game or a menu)
			if (GameSession::isActive() || window->peekGui() != ViewController::get())
				window->displayNotificationMessage(_U("\uF019  ") + newVersionText(news));
			else
				offer(window, newVersionText(news) + "\n" + news.versions + news.system, _("UPDATE"));
		});
	}).detach();
}
