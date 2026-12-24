#include "guis/GuiThemeInstaller.h"

#include "LocaleES.h"
#include "Settings.h"
#include "Window.h"
#include "guis/GuiLoading.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "views/ViewController.h"

GuiThemeInstaller::GuiThemeInstaller(Window* window)
	: GuiDownloader(window, _("THEMES DOWNLOADER"), _("SELECT THEMES TO INSTALL/REMOVE"), true, ContentInstaller::CONTENT_THEME_INSTALL, ContentInstaller::CONTENT_THEME_UNINSTALL)
{
	addTab(_("All"));
	addTab(_("Installed"));
	addTab(_("Available"));
	addBackButton();
}

static bool isCurrentTheme(const BatoceraTheme& theme)
{
	const std::string current = Utils::String::toLower(Settings::getInstance()->getString("ThemeSet"));
	return current == Utils::String::toLower(Utils::FileSystem::getFileName(theme.url)) || current == Utils::String::toLower(theme.name);
}

void GuiThemeInstaller::OnContentInstalled(int contentType, std::string contentName, bool success)
{
	GuiDownloader::OnContentInstalled(contentType, contentName, success);

	if (contentType != ContentInstaller::CONTENT_THEME_INSTALL && contentType != ContentInstaller::CONTENT_THEME_UNINSTALL)
		return;

	// the one that is in use has changed: everything is made again with it
	for (const auto& theme : mThemes)
		if (theme.name == contentName && isCurrentTheme(theme))
		{
			Window* window = mWindow;
			window->postToUiThread([window]
			{
				GuiSettings::closeAll(window);
				ViewController::get()->reloadAllGames(window);
			});
			break;
		}
}

void GuiThemeInstaller::load(Reload what)
{
	if (what == Reload::DOWNLOAD)
	{
		mWindow->pushGui(new GuiLoading<std::vector<BatoceraTheme>>(mWindow, _("PLEASE WAIT"),
			[](auto /*gui*/) { return ApiSystem::getInstance()->getBatoceraThemesList(); },
			[this](std::vector<BatoceraTheme> themes)
			{
				mThemes = themes;
				loadList();
			}));
		return;
	}

	if (what == Reload::STATE)
		for (auto& theme : mThemes)
			theme.isInstalled = ApiSystem::getInstance()->isThemeInstalled(theme.name, theme.url);

	loadList();
}

void GuiThemeInstaller::loadList()
{
	beginList();

	for (bool recommended : { true, false })
	{
		mMenu.addGroup(recommended ? _("RECOMMENDED THEMES") : _("MORE THEMES"), true, false);

		for (const auto& theme : mThemes)
		{
			if (theme.name.empty() || theme.isRecommended != recommended || (getTabIndex() == 1 && !theme.isInstalled) || (getTabIndex() == 2 && theme.isInstalled))
				continue;

			Content content;
			content.id = theme.name;
			content.name = Utils::String::replace(theme.name, "_", " ");
			content.about = theme.url;
			content.picture = theme.image;
			content.installed = theme.isInstalled;
			content.fixed = isCurrentTheme(theme);

			if (content.fixed)
				content.details = _U("\uf05A  ") + _("CURRENT THEME") + "  ";
			content.details += _U("\uf007  ") + theme.author;
			if (theme.size > 0)
				content.details += _U("  \uf019  ") + std::to_string(theme.size) + "Mb";

			if (!theme.lastUpdate.empty())
			{
				content.details += _U("\r\n\uf073  ") + theme.lastUpdate + "  ";
				for (int i = 0; i < theme.upToDate; i++)
					content.details += _U("\uf006 ");
			}
			content.details += _U("\r\n\uf0AC  ") + theme.url;

			addContent(content, true);
		}

		mMenu.removeLastRowIfGroup(false); // (nothing in it)
	}

	endList();
}

void GuiThemeInstaller::remove(const Content& theme)
{
	const auto result = ApiSystem::getInstance()->uninstallBatoceraTheme(theme.id);
	mWindow->displayNotificationMessage(_U("\uF019 ") + (result.second == 0 ? theme.id + " : " + _("THEME UNINSTALLED SUCCESSFULLY") : _("AN ERROR OCCURRED") + ": " + result.first));
}
