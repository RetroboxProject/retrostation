#include "scrapers/ManualScrape.h"

#include <chrono>
#include <memory>
#include <thread>

#include "FileData.h"
#include "LocaleES.h"
#include "Settings.h"
#include "Window.h"
#include "guis/GuiGameScraper.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiSettings.h"
#include "guis/GuiSteamGridDbPicker.h"
#include "scrapers/ScrapePlan.h"
#include "scrapers/SteamGridDBApi.h"
#include "utils/StringUtil.h"

namespace
{
	using SteamGridDB::AssetKind;

	const char* const STEAMGRIDDB = "SteamGridDB";

	struct Choice
	{
		std::string id;
		std::string label;
		std::string description;
	};

	// A menu of options with a description each; "onChoose" receives the id of the one picked, nothing happens on back
	void showChoices(Window* window, const std::string& title, const std::vector<Choice>& choices, const std::string& defaultId,
		const std::function<void(const std::string&)>& onChoose)
	{
		auto menu = new GuiSettings(window, title);

		for (const auto& choice : choices)
		{
			const std::string id = choice.id;

			menu->addWithDescription(choice.label, choice.description, nullptr, [menu, id, onChoose]
			{
				// Closing the menu destroys this very function and everything it captured: keep what is needed afterwards
				const std::string picked = id;
				const auto callback = onChoose;

				menu->close();
				callback(picked);
			}, "", id == defaultId, true);
		}

		window->pushGui(menu);
	}

	void showError(Window* window, const std::string& message)
	{
		window->pushGui(new GuiMsgBox(window, message));
	}

	std::string getKindTitle(AssetKind kind)
	{
		switch (kind)
		{
		case AssetKind::Grid: return _("BOX ART");
		case AssetKind::Hero: return _("IMAGE");
		case AssetKind::Logo: return _("LOGO");
		case AssetKind::Icon: return _("ICON");
		}

		return "";
	}

	// The scrape in progress: the scrapers of the plan run one after the other and add what they bring to "result"
	struct Chain
	{
		Window* window = nullptr;
		ScraperSearchParams params;
		std::vector<std::string> providers;
		size_t next = 0;
		std::string identifiedName; // name the game has in the scraper that identified it
		ScraperSearchResult result;
		ManualScrape::DoneFunc onDone;
	};

	typedef std::shared_ptr<Chain> ChainPtr;

	void runNextProvider(ChainPtr chain);

	// The scraper brought its part: go on with the next one
	void providerDone(ChainPtr chain, const ScraperSearchResult& part)
	{
		if (chain->identifiedName.empty())
			chain->identifiedName = part.mdl.getName();

		chain->result.merge(part);
		runNextProvider(chain);
	}

	// ---------------------------------------------------------------------------------------------------------------------
	// SteamGridDB: game list (when there is more than one) -> grid of images per resource -> download
	// ---------------------------------------------------------------------------------------------------------------------

	struct ImageFlow
	{
		ChainPtr chain;
		std::set<MetaDataId> owned;
		std::vector<AssetKind> kinds;
		size_t next = 0;
		SteamGridDB::Game game;
		ScraperSearchResult picked;
	};

	typedef std::shared_ptr<ImageFlow> FlowPtr;

	void askNextImage(FlowPtr flow);

	// Downloads the picked images, replacing the ones the game had
	void downloadImages(FlowPtr flow)
	{
		if (!flow->picked.hasMedia())
		{
			runNextProvider(flow->chain);
			return;
		}

		flow->chain->window->pushGui(new GuiLoading<ScraperSearchResult>(flow->chain->window, _("DOWNLOADING"),
			[flow](IGuiLoadingHandler*)
			{
				ScraperSearchParams params = flow->chain->params;
				params.forceOverwrite = true;

				auto handle = flow->picked.resolveMetaDataAssets(params);
				while (handle->status() == ASYNC_IN_PROGRESS)
					std::this_thread::sleep_for(std::chrono::milliseconds(50));

				ScraperSearchResult resolved = handle->getResult();
				if (handle->status() == ASYNC_ERROR)
					resolved.importIds.clear(); // marks the failure

				return resolved;
			},
			[flow](ScraperSearchResult resolved)
			{
				if (resolved.importIds.empty())
				{
					showError(flow->chain->window, _("THE IMAGES COULD NOT BE DOWNLOADED"));
					return;
				}

				providerDone(flow->chain, resolved);
			}));
	}

	// One resource: fetch the candidates, show the grid, remember the pick, go on with the next one
	void askNextImage(FlowPtr flow)
	{
		if (flow->next >= flow->kinds.size())
		{
			downloadImages(flow);
			return;
		}

		const AssetKind kind = flow->kinds[flow->next++];
		Window* window = flow->chain->window;

		struct Fetched
		{
			std::vector<SteamGridDB::Asset> assets;
			std::string error;
		};

		window->pushGui(new GuiLoading<Fetched>(window, _("SEARCHING") + " " + getKindTitle(kind),
			[flow, kind](IGuiLoadingHandler*)
			{
				Fetched fetched;
				SteamGridDB::fetchAssets(kind, flow->game.id, fetched.assets, fetched.error);
				return fetched;
			},
			[flow, kind, window](Fetched fetched)
			{
				if (!fetched.error.empty())
				{
					showError(window, fetched.error);
					return;
				}

				// Nothing for this one: not worth an interruption, go on with the rest
				if (fetched.assets.empty())
				{
					askNextImage(flow);
					return;
				}

				window->pushGui(new GuiSteamGridDbPicker(window, getKindTitle(kind), SteamGridDB::describeGame(flow->game),
					kind, fetched.assets,
					[flow, kind](GuiSteamGridDbPicker::Result result, const SteamGridDB::Asset& picked)
					{
						switch (result)
						{
						case GuiSteamGridDbPicker::Result::Picked:
							flow->picked.urls[SteamGridDB::getMetadataId(kind)] = ScraperSearchItem(picked.url);
							flow->picked.importIds.insert(SteamGridDB::getMetadataId(kind));
							askNextImage(flow);
							break;

						case GuiSteamGridDbPicker::Result::Skipped:
							askNextImage(flow);
							break;

						case GuiSteamGridDbPicker::Result::Cancelled:
							break;
						}
					}));
			}));
	}

	// Game found: the images of every resource that the plan takes from SteamGridDB
	void startPicking(FlowPtr flow, const SteamGridDB::Game& game)
	{
		flow->game = game;
		flow->picked = ScraperSearchResult(STEAMGRIDDB);
		flow->picked.mdl.set(MetaDataId::Name, game.name);

		for (auto kind : SteamGridDB::getAllKinds())
			if (flow->owned.count(SteamGridDB::getMetadataId(kind)) != 0)
				flow->kinds.push_back(kind);

		askNextImage(flow);
	}

	void runImageProvider(ChainPtr chain)
	{
		Window* window = chain->window;

		if (!SteamGridDB::hasApiKey())
		{
			showError(window, _("SteamGridDB API key is missing. Set it in Scraper -> Accounts."));
			return;
		}

		auto flow = std::make_shared<ImageFlow>();
		flow->chain = chain;
		flow->owned = ScrapePlan::getOwned(STEAMGRIDDB);

		// The game identified by another scraper is searched with the name it has there, unless the user searched by hand
		std::string nameOverride = chain->params.nameOverride;
		if (nameOverride.empty())
			nameOverride = chain->identifiedName;

		const std::string term = SteamGridDB::getSearchTerm(chain->params.game, nameOverride);

		struct Found
		{
			std::vector<SteamGridDB::Game> games;
			std::string error;
		};

		window->pushGui(new GuiLoading<Found>(window, _("SEARCHING") + " STEAMGRIDDB",
			[term](IGuiLoadingHandler*)
			{
				Found found;
				SteamGridDB::searchGames(term, found.games, found.error);
				SteamGridDB::rankGames(found.games, term);
				return found;
			},
			[flow, term, window](Found found)
			{
				if (!found.error.empty())
				{
					showError(window, found.error);
					return;
				}

				if (found.games.empty())
				{
					showError(window, _("NOTHING FOUND IN STEAMGRIDDB FOR") + " \"" + term + "\"");
					return;
				}

				// A single candidate needs no question
				if (found.games.size() == 1)
				{
					startPicking(flow, found.games.front());
					return;
				}

				// Homonyms and editions: the subtitle (year and stores) tells them apart
				auto games = std::make_shared<std::vector<SteamGridDB::Game>>(found.games);

				std::vector<Choice> choices;
				for (size_t i = 0; i < games->size(); i++)
					choices.push_back({ std::to_string(i), Utils::String::toUpper((*games)[i].name), SteamGridDB::describeGame((*games)[i]) });

				showChoices(window, _("WHICH ONE IS IT?"), choices, "0", [flow, games](const std::string& id)
				{
					startPicking(flow, (*games)[std::stoi(id)]);
				});
			}));
	}

	// ---------------------------------------------------------------------------------------------------------------------

	void runNextProvider(ChainPtr chain)
	{
		if (chain->next >= chain->providers.size())
		{
			if (!chain->result.importIds.empty())
			{
				chain->result.scraper = ScrapePlan::getScrapeDateName();
				chain->onDone(chain->result);
			}

			return;
		}

		const std::string provider = chain->providers[chain->next++];

		if (provider == STEAMGRIDDB)
		{
			runImageProvider(chain);
			return;
		}

		// A scraper that identifies the game: the user picks it among the results
		ScraperSearchParams params = chain->params;
		params.scraperFilter = provider;
		params.ownedIds = ScrapePlan::getOwned(provider);

		chain->window->pushGui(new GuiGameScraper(chain->window, params, [chain](const ScraperSearchResult& found)
		{
			providerDone(chain, found);
		}));
	}
}

void ManualScrape::start(Window* window, const ScraperSearchParams& params, const DoneFunc& onDone)
{
	if (ScrapePlan::isEmpty())
	{
		showError(window, _("Nothing to scrape: choose a source for at least one resource"));
		return;
	}

	// The scrapers read their options from the settings
	ScrapePlan::applyLegacySettings();

	auto chain = std::make_shared<Chain>();
	chain->window = window;
	chain->params = params;
	chain->params.isManualScrape = true;
	chain->providers = ScrapePlan::getProviders(params.system);
	chain->onDone = onDone;

	if (chain->providers.empty())
	{
		showError(window, _("NONE OF THE SCRAPERS CHOSEN KNOWS THIS SYSTEM"));
		return;
	}

	runNextProvider(chain);
}
