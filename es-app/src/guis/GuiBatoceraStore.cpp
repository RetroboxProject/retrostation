#include "guis/GuiBatoceraStore.h"

#include "LocaleES.h"
#include "Settings.h"
#include "SystemData.h"
#include "Window.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiTextEditPopup.h"
#include "guis/GuiTextEditPopupKeyboard.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <set>

GuiBatoceraStore::GuiBatoceraStore(Window* window)
	: GuiDownloader(window, _("CONTENT DOWNLOADER"), _("SELECT CONTENT TO INSTALL/REMOVE"), true, ContentInstaller::CONTENT_STORE_INSTALL, ContentInstaller::CONTENT_STORE_UNINSTALL),
	mArchitecture(ApiSystem::getInstance()->getRunningArchitecture())
{
	mMenu.addButton(_("SEARCH"), _("SEARCH"), [this] { showSearch(); });
	mMenu.addButton(_("REFRESH"), _("REFRESH"), [this] { loadPackages(Update::PACKAGE_LIST); });
	mMenu.addButton(_("UPDATE INSTALLED CONTENT"), _("UPDATE INSTALLED CONTENT"), [this] { loadPackages(Update::INSTALLED); });
	addBackButton();
}

static bool sortPackagesByGroup(PacmanPackage& sys1, PacmanPackage& sys2)
{
	if (sys1.group == sys2.group)
		return Utils::String::compareIgnoreCase(sys1.description, sys2.description) < 0;		

	return sys1.group.compare(sys2.group) < 0;
}

std::vector<PacmanPackage> GuiBatoceraStore::queryPackages(std::vector<std::string>* errors)
{
	auto systemNames = SystemData::getKnownSystemNames();
	auto packages = ApiSystem::getInstance()->getBatoceraStorePackages(errors);

	std::vector<PacmanPackage> copy;
	for (auto& package : packages)
	{
		if (package.group.empty())
			package.group = _("MISC");
		else
		{
			if (Utils::String::startsWith(package.group, "sys-"))
			{
				auto sysName = package.group.substr(4);

				auto itSys = systemNames.find(sysName);
				if (itSys == systemNames.cend())
					continue;

				package.group = Utils::String::toUpper(itSys->second);
			}
			else
				package.group = _(Utils::String::toUpper(package.group).c_str());
		}

		copy.push_back(package);
	}

	std::sort(copy.begin(), copy.end(), sortPackagesByGroup);
	return copy;
}

void GuiBatoceraStore::load(Reload what)
{
	if (what == Reload::DOWNLOAD)
	{
		loadPackages(Update::NOTHING);
		return;
	}

	if (what == Reload::STATE)
		mPackages = queryPackages();

	loadList(what == Reload::STATE);
}

void GuiBatoceraStore::loadPackages(Update update)
{
	// a repository that can't be read (the server is down or blocked) is said, not just empty
	auto errors = std::make_shared<std::vector<std::string>>();

	mWindow->pushGui(new GuiLoading<std::vector<PacmanPackage>>(mWindow, _("PLEASE WAIT"),
		[update, errors](auto /*gui*/)
		{
			if (update == Update::PACKAGE_LIST)
				ApiSystem::getInstance()->refreshBatoceraStorePackageList();
			else if (update == Update::INSTALLED)
				ApiSystem::getInstance()->updateBatoceraStorePackageList();

			return queryPackages(errors.get());
		},
		[this, update, errors](std::vector<PacmanPackage> packages)
		{
			mPackages = packages;
			loadList(update == Update::NOTHING);

			if (!errors->empty())
				mWindow->pushGui(new GuiMsgBox(mWindow, Utils::String::join(*errors, "\n"), _("OK"), nullptr));
		}));
}

bool GuiBatoceraStore::isForThisMachine(const PacmanPackage& package) const
{
	return mArchitecture.empty() || package.arch.empty() || package.arch == "any" || package.arch == mArchitecture;
}

void GuiBatoceraStore::loadList(bool keepCursor)
{
	if (mRepositories.empty())
	{
		std::set<std::string> repositories;
		for (const auto& package : mPackages)
			if (isForThisMachine(package))
				repositories.insert(package.repository);

		mRepositories.assign(repositories.cbegin(), repositories.cend());
		for (const auto& repository : mRepositories)
			addTab(repository);
	}

	beginList(keepCursor);

	const std::string repository = mRepositories.empty() ? "" : mRepositories[std::min((size_t)std::max(0, getTabIndex()), mRepositories.size() - 1)];
	const bool pictures = std::any_of(mPackages.cbegin(), mPackages.cend(), [](const PacmanPackage& package) { return !package.preview_url.empty(); });
	const PacmanPackage* previous = nullptr;

	for (const auto& package : mPackages)
	{
		if (package.name.empty() || !isForThisMachine(package) || package.repository != repository || (!mTextFilter.empty() && !Utils::String::containsIgnoreCase(package.name, mTextFilter)))
			continue;

		if (previous == nullptr || previous->group != package.group)
			mMenu.addGroup(package.group, false, false);
		previous = &package;

		Content content;
		content.id = package.name;
		content.name = package.description;
		content.about = package.description;
		content.picture = package.preview_url;
		content.installed = package.isInstalled();
		content.details = _U("\uf0C5  ") + package.name + _U("  \uf085  ") + package.available_version + (pictures ? "\r\n" : "  ") + _U("\uf007  ") + package.packager;
		if (!package.repository.empty() && package.repository != "batocera")
			content.details += _U("  \uf114  ") + package.repository;
		if (package.installed_size > 0 || package.download_size > 0)
			content.details += _U("  \uf0A0  ") + Utils::FileSystem::kiloBytesToString(package.installed_size > 0 ? package.installed_size : package.download_size);

		addContent(content, pictures);
	}

	endList();
}

void GuiBatoceraStore::remove(const Content& package)
{
	mWindow->displayNotificationMessage(_U("\uF014 ") + _("UNINSTALLATION ADDED TO QUEUE"));
	ContentInstaller::Enqueue(mWindow, ContentInstaller::CONTENT_STORE_UNINSTALL, package.id);
}

bool GuiBatoceraStore::input(InputConfig* config, Input input)
{
	if (config->isMappedTo("y", input) && input.value != 0)
	{
		showSearch();
		return true;
	}

	return GuiDownloader::input(config, input);
}

void GuiBatoceraStore::showSearch()
{
	auto updateVal = [this](const std::string& newVal)
	{
		mTextFilter = newVal;
		reload(Reload::LIST);
	};

	if (Settings::getInstance()->getBool("UseOSK"))
		mWindow->pushGui(new GuiTextEditPopupKeyboard(mWindow, _("SEARCH"), mTextFilter, updateVal, false));
	else
		mWindow->pushGui(new GuiTextEditPopup(mWindow, _("SEARCH"), mTextFilter, updateVal, false));
}

std::vector<HelpPrompt> GuiBatoceraStore::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts = GuiDownloader::getHelpPrompts();
	prompts.push_back(HelpPrompt("y", _("SEARCH"), [this] { showSearch(); }));
	return prompts;
}
