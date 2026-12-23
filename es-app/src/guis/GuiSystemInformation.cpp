#include "GuiSystemInformation.h"
#include "SystemConf.h"
#include "components/SwitchComponent.h"
#include "ThemeData.h"
#include "ApiSystem.h"
#include "guis/GuiLoading.h"

void GuiSystemInformation::show(Window* window)
{
	const SystemInfo::Driver driver = Renderer::getDriverInformation();

	window->pushGui(new GuiLoading<std::vector<SystemInfo::Group>>(window, _("PLEASE WAIT"),
		[driver](auto gui) { return SystemInfo::read(driver); },
		[window](std::vector<SystemInfo::Group> groups) { window->pushGui(new GuiSystemInformation(window, groups)); }));
}

GuiSystemInformation::GuiSystemInformation(Window* window, const std::vector<SystemInfo::Group>& groups) : GuiSettings(window, _("INFORMATION").c_str())
{
	auto theme = ThemeData::getMenuTheme();
	std::shared_ptr<Font> font = theme->Text.font;
	unsigned int color = theme->Text.color;

	bool warning = ApiSystem::getInstance()->isFreeSpaceLimit();

	for (const auto& group : groups)
	{
		addGroup(_(group.title.c_str()));

		for (const auto& row : group.rows)
			addWithLabel(_(row.first.c_str()), std::make_shared<TextComponent>(window, row.second, font, color), false,
				row.first == "RETROSTATION" ? std::function<void()>([this] { versionPressed(); }) : nullptr);
	}

	addGroup(_("STORAGE"));

#ifdef BATOCERA
	addWithLabel(_("VERSION"), std::make_shared<TextComponent>(window, ApiSystem::getInstance()->getVersion(), font, color));
#endif
	addWithLabel(_("USER DISK USAGE"), std::make_shared<TextComponent>(window, ApiSystem::getInstance()->getFreeSpaceUserInfo(), font, warning ? 0xFF0000FF : color));

	const std::string systemDisk = ApiSystem::getInstance()->getFreeSpaceSystemInfo();
	if (!systemDisk.empty())
		addWithLabel(_("SYSTEM DISK USAGE"), std::make_shared<TextComponent>(window, systemDisk, font, color));

	#ifndef WIN32
		std::string path = "/media";
		for (const auto & entry : Utils::FileSystem::getDirContent(path)) {
			if (entry != "/media/SHARE" && entry != "/media/BATOCERA") {
				addWithLabel(_("DISK USAGE") + " " + entry, std::make_shared<TextComponent>(window, ApiSystem::getInstance()->getFreeSpaceInfo(entry), font, warning ? 0xFF0000FF : color));
			}
		}
	#endif

	std::vector<std::string> infos = ApiSystem::getInstance()->getSystemInformations();
	if (infos.size() > 0)
	{
		addGroup(_("SYSTEM"));

		for (auto info : infos)
		{
			std::vector<std::string> tokens = Utils::String::split(info, ':');
			if (tokens.size() >= 2)
			{
				// concatenat the ending words
				std::string vname;
				for (unsigned int i = 1; i < tokens.size(); i++)
				{
					if (i > 1)
					{
						if (tokens.at(0).find("NETWORK IP ADDRESS"))
							vname += ":";
						else
							vname += " ";
					}
					vname += tokens.at(i);
				}

				addWithLabel(_(tokens.at(0).c_str()), std::make_shared<TextComponent>(window, vname, font, color));
			}
		}
	}

	addGroup(_("VIDEO DRIVER"));
	for (auto info : Renderer::getDriverInformation())
		addWithLabel(_(info.first.c_str()), std::make_shared<TextComponent>(window, info.second, font, color));
}

void GuiSystemInformation::versionPressed()
{
	Window* window = mWindow;
	const bool shown = Settings::getInstance()->getBool("DeveloperOptions");

	const int left = 7 - ++mVersionPresses;
	if (left == 3)
		window->displayNotificationMessage(shown ? _("PRESS 3 MORE TIMES TO HIDE THE DEVELOPER OPTIONS") : _("PRESS 3 MORE TIMES TO SHOW THE DEVELOPER OPTIONS"));
	if (left > 0)
		return;

	Settings::getInstance()->setBool("DeveloperOptions", !shown);
	Settings::getInstance()->saveFile();
	window->displayNotificationMessage(shown ? _("THE DEVELOPER OPTIONS ARE HIDDEN") : _("THE DEVELOPER OPTIONS ARE NOW IN THE SYSTEM SETTINGS"));

	// (the system settings under this one are the ones of before)
	window->postToUiThread([window] { closeAll(window); });
}
