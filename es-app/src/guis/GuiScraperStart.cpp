#include "guis/GuiScraperStart.h"
#include "components/OptionListComponent.h"
#include "components/SwitchComponent.h"
#include "guis/GuiMsgBox.h"
#include "views/ViewController.h"
#include "FileData.h"
#include "SystemData.h"
#include "scrapers/ThreadedScraper.h"
#include "scrapers/ScrapePlan.h"
#include "scrapers/SteamGridDBApi.h"
#include "utils/StringUtil.h"
#include "LocaleES.h"
#include "GuiLoading.h"
#include "views/gamelist/IGameListView.h"

GuiScraperStart::GuiScraperStart(Window* window)
	: GuiSettings(window, _("SCRAPER"), true)
{
	addTab(_("SCRAPE"));
	addTab(_("RESOURCES"));
	addTab(_("ACCOUNTS"));
	setOnTabIndexChanged([&] { loadActivePage(); });

	loadActivePage();

	onFinalize([] { Settings::getInstance()->saveFile(); });

	if (Renderer::ScreenSettings::fullScreenMenus())
		mMenu.setPosition((Renderer::getScreenWidth() - mMenu.getSize().x()) / 2, (Renderer::getScreenHeight() - mMenu.getSize().y()) / 2);
	else
		mMenu.setPosition((mSize.x() - mMenu.getSize().x()) / 2, Renderer::getScreenHeight() * 0.15f);
}

void GuiScraperStart::loadActivePage()
{	
	save();
	clearSaveFuncs();

	mMenu.clear();
	mMenu.clearButtons();

	switch (this->getTabIndex())
	{
	case 0:
		loadScrapPage();
		break;
	case 1:
		loadResourcesPage();
		break;
	case 2:
		loadAccountsPage();
		break;
	}

	mMenu.addButton(_("BACK"), _("go back"), [this] { close(); });
}

void GuiScraperStart::loadScrapPage() 
{
	mOverwriteMedias = true;

	// What is checked and where it is scraped from is decided in the resources tab
	const std::set<MetaDataId> media = ScrapePlan::getSelectedMedia();
	const std::string dateName = ScrapePlan::getScrapeDateName();

	addGroup(_("FILTERS"));

	int mediaIdx = Settings::ScraperMediaFilter();
	if (mediaIdx < 0 || mediaIdx > 2)
		mediaIdx = 1;

	mFilters = std::make_shared< OptionListComponent<FilterFunc> >(mWindow, _("GAMES TO SCRAPE FOR"), false);
	mFilters->add(_("ALL"), [](FileData*) -> bool { return true; }, mediaIdx == 0);
	mFilters->add(_("GAMES MISSING ANY MEDIA"), [this, media](FileData* g) -> bool { mOverwriteMedias = false; return ScrapePlan::hasMissingMedia(g, media); }, mediaIdx == 1);
	mFilters->add(_("GAMES MISSING ALL MEDIA"), [this, media](FileData* g) -> bool { mOverwriteMedias = true; return !ScrapePlan::hasAnyMedia(g, media); }, mediaIdx == 2);
	addWithLabel(_("GAMES TO SCRAPE FOR"), mFilters);

	// Date filter
	auto now = Utils::Time::now();
	auto isOlderThan = [now](const std::string& scraper, FileData* f, int days)
	{
		auto date = f->getMetadata().getScrapeDate(scraper);
		if (date == nullptr || !date->isValid())
			return true;

		return date->getTime() <= (now - (days * 86400));
	};

	int idx = Settings::RecentlyScrappedFilter();
	if (idx < 0 || idx > 6)
		idx = 3;

	mDateFilters = std::make_shared< OptionListComponent<FilterFunc> >(mWindow, _("IGNORE RECENTLY SCRAPED GAMES"), false);
	mDateFilters->add(_("NO"), [](FileData*) -> bool { return true; }, idx == 0);
	mDateFilters->add(_("LAST DAY"), [dateName, isOlderThan](FileData* g) -> bool { return isOlderThan(dateName, g, 1); }, idx == 1);
	mDateFilters->add(_("LAST WEEK"), [dateName, isOlderThan](FileData* g) -> bool { return isOlderThan(dateName, g, 7); }, idx == 2);
	mDateFilters->add(_("LAST 15 DAYS"), [dateName, isOlderThan](FileData* g) -> bool { return isOlderThan(dateName, g, 15); }, idx == 3);
	mDateFilters->add(_("LAST MONTH"), [dateName, isOlderThan](FileData* g) -> bool { return isOlderThan(dateName, g, 31); }, idx == 4);
	mDateFilters->add(_("LAST 3 MONTHS"), [dateName, isOlderThan](FileData* g) -> bool { return isOlderThan(dateName, g, 90); }, idx == 5);
	mDateFilters->add(_("LAST YEAR"), [dateName, isOlderThan](FileData* g) -> bool { return isOlderThan(dateName, g, 365); }, idx == 6);
	addWithLabel(_("IGNORE RECENTLY SCRAPED GAMES"), mDateFilters);

	addSaveFunc([this]
	{
		Settings::setScraperMediaFilter(mFilters->getSelectedIndex());
		Settings::setRecentlyScrappedFilter(mDateFilters->getSelectedIndex());
	});

	// System filter
	std::string currentSystem;

	if (ViewController::get()->getState().viewing == ViewController::GAME_LIST)
	{
		auto uiSystem = ViewController::get()->getState().getSystem();
		if (uiSystem != nullptr)
		{
			if (uiSystem->isGroupSystem())
			{
				auto gl = ViewController::get()->getGameListView(uiSystem, false);
				if (gl != nullptr && gl->getCursor() != nullptr)
					uiSystem = gl->getCursor()->getSourceFileData()->getSystem();
			}

			if (uiSystem != nullptr)
				currentSystem = uiSystem->getName();
		}
	}

	mSystems = std::make_shared<OptionListComponent<SystemData*>>(mWindow, _("SYSTEMS INCLUDED"), true);

	for (auto system : SystemData::sSystemVector)
		if (system->isGameSystem() && !system->isCollection() && !system->hasPlatformId(PlatformIds::PLATFORM_IGNORE) && ScrapePlan::supportsSystem(system))
			mSystems->add(system->getFullName(), system, currentSystem.empty() ? !system->getPlatformIds().empty() : system->getName() == currentSystem && !system->getPlatformIds().empty());

	addWithLabel(_("SYSTEMS INCLUDED"), mSystems);

	mMenu.clearButtons();
	mMenu.addButton(_("SCRAPE NOW"), _("START"), std::bind(&GuiScraperStart::pressedStart, this));
}

// One row per resource of the game: where it is scraped from, or none. A resource that only one scraper
// can provide shows just that scraper (and none); the pictures of ScreenScraper come in several kinds.
void GuiScraperStart::loadResourcesPage() 
{
	ScrapeResource::Group group = ScrapeResource::Group::Text;
	bool first = true;

	for (const auto& resource : ScrapePlan::getResources())
	{
		const std::vector<ScrapeSource> sources = ScrapePlan::getSources(resource);
		if (sources.empty())
			continue;

		if (first || resource.group != group)
		{
			group = resource.group;
			first = false;

			switch (group)
			{
			case ScrapeResource::Group::Text: addGroup(_("GAME DATA")); break;
			case ScrapeResource::Group::Pictures: addGroup(_("PICTURES")); break;
			case ScrapeResource::Group::Extras: addGroup(_("EXTRA MEDIA")); break;
			}
		}

		const std::string selected = ScrapePlan::getSelected(resource).value;

		auto list = std::make_shared<OptionListComponent<std::string>>(mWindow, resource.label, false);
		list->add(_("NONE"), "", selected.empty());

		for (const auto& source : sources)
			list->add(source.label, source.value, source.value == selected);

		if (!list->hasSelection())
			list->selectFirstItem();

		addWithLabel(resource.label, list);
		addSaveFunc([resource, list] { ScrapePlan::setSelected(resource, list->getSelected()); });
	}

	addGroup(_("OPTIONS"));
	addScraperOptions();
}

// Options that are not a resource: how the scrapers behave
void GuiScraperStart::addScraperOptions()
{
	bool hasRegion = false;
	bool hasShortTitle = false;

	for (const auto& entry : Scraper::scrapers)
	{
		hasRegion |= entry.second->isMediaSupported(Scraper::ScraperMediaSource::Region);
		hasShortTitle |= entry.second->isMediaSupported(Scraper::ScraperMediaSource::ShortTitle);
	}

	if (hasRegion)
	{
		std::string region = Settings::getInstance()->getString("ScraperRegion");
		auto regionCtrl = std::make_shared< OptionListComponent<std::string> >(mWindow, _("PREFERED REGION"), false);
		regionCtrl->addRange({ { _("AUTO"), "" }, { "EUROPE", "eu" },  { "USA", "us" }, { "JAPAN", "jp" } , { "WORLD", "wor" } }, region);

		if (!regionCtrl->hasSelection())
			regionCtrl->selectFirstItem();

		addWithLabel(_("PREFERED REGION"), regionCtrl);
		addSaveFunc([regionCtrl] { Settings::getInstance()->setString("ScraperRegion", regionCtrl->getSelected()); });
	}

	if (hasShortTitle)
		addSwitch(_("SHORT NAME"), "ScrapeShortTitle", true);

	addSwitch(_("OVERWRITE NAMES"), "ScrapeNames", true);
	addSwitch(_("OVERWRITE DESCRIPTIONS"), "ScrapeDescription", true);
	addSwitch(_("OVERWRITE MEDIAS"), "ScrapeOverWrite", true);
}

void GuiScraperStart::loadAccountsPage() 
{
	addGroup(_("SCREENSCRAPER"));
	addInputTextConfigRow(_("USERNAME"), "ScreenScraperUser", false, true);
	addInputTextConfigRow(_("PASSWORD"), "ScreenScraperPass", true, true);

	addGroup(_("IGDB"));
	addInputTextConfigRow(_("CLIENT ID"), "IGDBClientID", false, true);
	addInputTextConfigRow(_("CLIENT SECRET"), "IGDBSecret", true, true);

	addGroup(_("STEAMGRIDDB"));
	addInputTextConfigRow(_("API KEY"), SteamGridDB::API_KEY_SETTING, true, true);
}

void GuiScraperStart::pressedStart()
{
	std::vector<SystemData*> systems = mSystems->getSelectedObjects();
	for(auto system : systems)
	{
		if (system->getPlatformIds().empty())
		{
			mWindow->pushGui(new GuiMsgBox(mWindow, 
				_("WARNING: SOME OF YOUR SELECTED SYSTEMS DO NOT HAVE A PLATFORM SET. RESULTS MAY BE FOR DIFFERENT SYSTEMS!\nCONTINUE ANYWAY?"),  
				_("YES"), std::bind(&GuiScraperStart::start, this),  
				_("NO"), nullptr)); 

			return;
		}
	}

	start();
}

void GuiScraperStart::start()
{
	if (ThreadedScraper::isRunning())
	{
		Window* window = mWindow;

		mWindow->pushGui(new GuiMsgBox(mWindow,
			_("SCRAPING IS RUNNING. DO YOU WANT TO STOP IT?"),
			_("YES"), [this, window] { ThreadedScraper::stop(); },
			_("NO"), nullptr));

		return;
	}

	mWindow->pushGui(new GuiLoading<std::queue<ScraperSearchParams>>(mWindow, _("PLEASE WAIT"),
		[this](IGuiLoadingHandler* gui)
		{
			return getSearches(mSystems->getSelectedObjects(), mFilters->getSelected(), mDateFilters->getSelected(), gui);
		},
		[this](std::queue<ScraperSearchParams> searches)
		{
			if (searches.empty())
				mWindow->pushGui(new GuiMsgBox(mWindow, _("NO GAMES FIT THAT CRITERIA.")));
			else
			{
				ThreadedScraper::start(mWindow, searches);
				close();
			}
		}));
}

std::queue<ScraperSearchParams> GuiScraperStart::getSearches(std::vector<SystemData*> systems, FilterFunc mediaSelector, FilterFunc dateSelector, IGuiLoadingHandler* handler)
{
	std::queue<ScraperSearchParams> queue;

	int pos = 1;
	for (auto system : systems)
	{		
		if (systems.size() > 0 && handler != nullptr)
		{
			int percent = (pos * 100) / systems.size();
			handler->setText(_("PLEASE WAIT") + " " + std::to_string(percent) + "%");
		}

		auto games = system->getRootFolder()->getFilesRecursive(GAME);
		for(auto game : games)
		{
			if (game->isRemote()) // RomM game not downloaded yet : RomM already provides its metadata
				continue;

			if (dateSelector(game) && mediaSelector(game))
			{
				ScraperSearchParams search;
				search.game = game;
				search.system = system;
				search.overWriteMedias = mOverwriteMedias;

				queue.push(search);
			}
		}

		pos++;
	}

	return queue;
}

bool GuiScraperStart::input(InputConfig* config, Input input)
{
	bool consumed = GuiSettings::input(config, input);
	if (consumed)
		return true;

	if (input.value != 0 && config->isMappedTo(BUTTON_BACK, input))
	{
		close();
		return true;
	}

	if (config->isMappedTo("start", input) && input.value != 0)
	{
		// close everything
		Window* window = mWindow;
		while (window->peekGui() && window->peekGui() != ViewController::get())
			delete window->peekGui();
	}

	return false;
}

std::vector<HelpPrompt> GuiScraperStart::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt(BUTTON_BACK, _("BACK")));
	prompts.push_back(HelpPrompt("start", _("CLOSE")));
	return prompts;
}
