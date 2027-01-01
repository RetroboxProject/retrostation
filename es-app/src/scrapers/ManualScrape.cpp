#include "scrapers/ManualScrape.h"

#include "scrapers/TileArtScrape.h"

#include <chrono>
#include <memory>
#include <thread>

#include "FileData.h"
#include "Gamelist.h"
#include "LocaleES.h"
#include "Settings.h"
#include "Window.h"
#include "guis/GuiGameScraper.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiSettings.h"
#include "guis/GuiSteamGridDbPicker.h"
#include "views/ViewController.h"
#include "scrapers/ScrapePlan.h"
#include "scrapers/SteamGridDBApi.h"
#include "scrapers/ThreadedScraper.h"
#include "utils/FileSystemUtil.h"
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

	std::string getKindTitle(AssetKind kind)
	{
		switch (kind)
		{
		case AssetKind::Grid: return _("BOX ART");
		case AssetKind::Hero: return _("IMAGE");
		case AssetKind::FrontHero: return _("HERO");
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
		std::function<void()> onEnd;

		// Every screen of the scrape holds the chain: when it goes away, the scrape is over, whatever way it ended
		~Chain()
		{
			if (onEnd)
				window->postToUiThread(onEnd);
		}
	};

	typedef std::shared_ptr<Chain> ChainPtr;

	// (the message box holds the chain too: the scrape is over when it is closed)
	void showError(const ChainPtr& chain, const std::string& message)
	{
		chain->window->pushGui(new GuiMsgBox(chain->window, message, _("OK"), [chain] { }));
	}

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

	void pickImage(const FlowPtr& flow, AssetKind kind, const SteamGridDB::Asset& picked)
	{
		flow->picked.urls[SteamGridDB::getMetadataId(kind)] = ScraperSearchItem(picked.url);
		flow->picked.importIds.insert(SteamGridDB::getMetadataId(kind));
		askNextImage(flow);
	}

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
					showError(flow->chain, _("THE IMAGES COULD NOT BE DOWNLOADED"));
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
					showError(flow->chain, fetched.error);
					return;
				}

				// Nothing for this one: not worth an interruption, go on with the rest
				if (fetched.assets.empty())
				{
					askNextImage(flow);
					return;
				}

				// When asking about doubts only, a single picture is none
				if (fetched.assets.size() == 1 && flow->chain->onEnd)
				{
					pickImage(flow, kind, fetched.assets.front());
					return;
				}

				window->pushGui(new GuiSteamGridDbPicker(window, getKindTitle(kind), SteamGridDB::describeGame(flow->game),
					kind, fetched.assets,
					[flow, kind](GuiSteamGridDbPicker::Result result, const SteamGridDB::Asset& picked)
					{
						switch (result)
						{
						case GuiSteamGridDbPicker::Result::Picked:
							pickImage(flow, kind, picked);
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

		// Asked after a multi-game scrape, what the game has is kept unless that scrape was to replace it
		const ScraperSearchParams& params = flow->chain->params;
		const bool keep = flow->chain->onEnd && !(params.overWriteMedias && Settings::getInstance()->getBool("ScrapeOverWrite"));

		for (auto kind : SteamGridDB::getAllKinds())
		{
			const MetaDataId id = SteamGridDB::getMetadataId(kind);
			if (flow->owned.count(id) != 0 && !(keep && Utils::FileSystem::exists(TileArtScrape::currentMedia(params.game, id))))
				flow->kinds.push_back(kind);
		}

		askNextImage(flow);
	}

	void runImageProvider(ChainPtr chain)
	{
		Window* window = chain->window;

		if (!SteamGridDB::hasApiKey())
		{
			showError(chain, _("SteamGridDB API key is missing. Set it in Scraper -> Accounts."));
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
					showError(flow->chain, found.error);
					return;
				}

				if (found.games.empty())
				{
					showError(flow->chain, _("NOTHING FOUND IN STEAMGRIDDB FOR") + " \"" + term + "\"");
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

void ManualScrape::start(Window* window, const ScraperSearchParams& params, const DoneFunc& onDone,
	const std::vector<std::string>& providers, const std::function<void()>& onEnd)
{
	auto chain = std::make_shared<Chain>();
	chain->window = window;
	chain->params = params;
	chain->params.isManualScrape = true;
	chain->onDone = onDone;
	chain->onEnd = onEnd;

	if (ThreadedScraper::blocks(window))
		return;

	if (ScrapePlan::isEmpty())
	{
		showError(chain, _("Nothing to scrape: choose a source for at least one resource"));
		return;
	}

	// The scrapers read their options from the settings
	ScrapePlan::applyLegacySettings();

	chain->providers = providers.empty() ? ScrapePlan::getProviders(params.system) : providers;

	if (chain->providers.empty())
	{
		showError(chain, _("NONE OF THE SCRAPERS CHOSEN KNOWS THIS SYSTEM"));
		return;
	}

	runNextProvider(chain);
}

void ManualScrape::save(FileData* game, const ScraperSearchResult& result)
{
	result.importInto(game);
	game->getMetadata().setScrapeDate(result.scraper);
	updateGamelist(game->getSourceFileData()->getSystem());
	ViewController::get()->onFileChanged(game, FILE_METADATA_CHANGED);
}

void ManualScrape::ask(Window* window, const Questions& questions, size_t index)
{
	if (index >= questions->size())
		return;

	const auto next = [window, questions, index] { ask(window, questions, index + 1); };

	ScraperSearchParams params = (*questions)[index].params;
	const std::string text = _("SEVERAL CANDIDATES FOUND") + " (" + std::to_string(index + 1) + "/" + std::to_string(questions->size()) + ")\n\n" + params.getGameName();

	window->pushGui(new GuiMsgBox(window, text,
		_("CHOOSE"), [window, questions, index, next]
		{
			const Question& question = (*questions)[index];
			FileData* game = question.params.game;

			start(window, question.params, [game](const ScraperSearchResult& result) { save(game, result); }, question.providers, next);
		},
		_("SKIP"), next,
		_("STOP"), nullptr));
}
