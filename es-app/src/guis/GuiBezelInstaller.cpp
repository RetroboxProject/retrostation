#include "guis/GuiBezelInstaller.h"

#include "LocaleES.h"
#include "SystemConf.h"
#include "SystemData.h"
#include "Window.h"
#include "guis/GuiLoading.h"

GuiBezelInstaller::GuiBezelInstaller(Window* window)
	: GuiDownloader(window, _("THE BEZEL PROJECT"), _("SELECT BEZELS TO INSTALL/REMOVE"), false, ContentInstaller::CONTENT_BEZEL_INSTALL, ContentInstaller::CONTENT_BEZEL_UNINSTALL)
{
	addBackButton();
}

void GuiBezelInstaller::OnContentInstalled(int contentType, std::string contentName, bool success)
{
	if (contentType == ContentInstaller::CONTENT_BEZEL_INSTALL && success)
	{
		auto global = SystemConf::getInstance()->get("global.bezel");

		// When installed, set thebezelproject as default decorations for the system, if the global setting is not set to "AUTO"
		auto current = SystemConf::getInstance()->get(contentName + ".bezel");
		if ((current == "" || current == "AUTO") && global != "" && global != "AUTO")
			SystemConf::getInstance()->set(contentName + ".bezel", "thebezelproject");
	}
	else if (contentType == ContentInstaller::CONTENT_BEZEL_UNINSTALL && success)
	{
		// When uninstalled, set "auto" as default decorations for the system, if it was thebezelproject before
		auto current = SystemConf::getInstance()->get(contentName + ".bezel");
		if (current == "thebezelproject")
			SystemConf::getInstance()->set(contentName + ".bezel", "");
	}

	GuiDownloader::OnContentInstalled(contentType, contentName, success);
}

void GuiBezelInstaller::load(Reload what)
{
	if (what != Reload::DOWNLOAD)
	{
		loadList();
		return;
	}

	mWindow->pushGui(new GuiLoading<std::vector<BatoceraBezel>>(mWindow, _("PLEASE WAIT"),
		[](auto /*gui*/) { return ApiSystem::getInstance()->getBatoceraBezelsList(); },
		[this](std::vector<BatoceraBezel> bezels)
		{
			mBezels = bezels;
			loadList();
		}));
}

void GuiBezelInstaller::loadList()
{
	beginList();

	for (const auto& bezel : mBezels)
	{
		auto system = SystemData::sSystemVector.firstOrDefault([&bezel](SystemData* sys) { return sys->getName() == bezel.name; });
		if (system == nullptr || bezel.name.empty())
			continue;

		Content content;
		content.id = bezel.name;
		content.name = (*system)->getFullName();
		content.details = _U("\uf0AC  ") + bezel.url;
		content.about = bezel.url;
		content.installed = bezel.isInstalled;
		addContent(content, false);
	}

	endList();
}

void GuiBezelInstaller::remove(const Content& bezel)
{
	const auto result = ApiSystem::getInstance()->uninstallBatoceraBezel(bezel.id);
	mWindow->displayNotificationMessage(_U("\uF019 ") + (result.second == 0 ? bezel.id + " : " + _("BEZELS UNINSTALLED SUCCESSFULLY") : _("AN ERROR OCCURRED") + ": " + result.first));
}
