#include "scrapers/ManualScrape.h"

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
#include "scrapers/ScrapeMode.h"
#include "scrapers/SteamGridDBApi.h"
#include "utils/StringUtil.h"

namespace
{
	using SteamGridDB::AssetKind;

	// Entry of the "search in all the scrapers" choice: not a ScrapeMode, the usual manual search
	const char* const ALL_SOURCES = "*";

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
				menu->close();
				onChoose(id);
			}, "", id == defaultId, true);
		}

		window->pushGui(menu);
	}

	std::string getKindTitle(AssetKind kind)
	{
		switch (kind)
		{
		case AssetKind::Grid: return _("BOX ART");
		case AssetKind::Logo: return _("LOGO");
		case AssetKind::Icon: return _("ICON");
		}

		return "";
	}

	// Everything the SteamGridDB screens need to go through the steps
	struct ImageFlow
	{
		Window* window = nullptr;
		ScraperSearchParams params;
		std::vector<AssetKind> kinds;
		size_t next = 0;
		SteamGridDB::Game game;
		ScraperSearchResult result;
		std::function<void(bool, const ScraperSearchResult&)> onDone; // (anything picked, result)
	};

	typedef std::shared_ptr<ImageFlow> FlowPtr;

	void askNextImage(FlowPtr flow);

	void showError(Window* window, const std::string& message)
	{
		window->pushGui(new GuiMsgBox(window, message));
	}

	// Downloads the picked images; the result comes back with the files in place
	void downloadImages(FlowPtr flow)
	{
		if (!flow->result.hasMedia())
		{
			flow->onDone(false, flow->result);
			return;
		}

		flow->window->pushGui(new GuiLoading<ScraperSearchResult>(flow->window, _("DOWNLOADING"),
			[flow](IGuiLoadingHandler* gui)
			{
				// Picked by hand: replace whatever the game had
				ScraperSearchParams params = flow->params;
				params.forceOverwrite = true;

				auto handle = flow->result.resolveMetaDataAssets(params);
				while (handle->status() == ASYNC_IN_PROGRESS)
				{
					gui->setText(_("DOWNLOADING") + " " + Utils::String::toUpper(handle->getCurrentItem()));
					std::this_thread::sleep_for(std::chrono::milliseconds(50));
				}

				ScraperSearchResult resolved = handle->getResult();
				if (handle->status() == ASYNC_ERROR)
					resolved.scraper.clear(); // marks the failure

				return resolved;
			},
			[flow](ScraperSearchResult resolved)
			{
				if (resolved.scraper.empty())
				{
					showError(flow->window, _("THE IMAGES COULD NOT BE DOWNLOADED"));
					return;
				}

				flow->onDone(true, resolved);
			}));
	}

	// One kind of image: fetch the candidates, show the grid, remember the pick, go on with the next kind
	void askNextImage(FlowPtr flow)
	{
		if (flow->next >= flow->kinds.size())
		{
			downloadImages(flow);
			return;
		}

		const AssetKind kind = flow->kinds[flow->next++];

		struct Fetched
		{
			std::vector<SteamGridDB::Asset> assets;
			std::string error;
		};

		flow->window->pushGui(new GuiLoading<Fetched>(flow->window, _("SEARCHING") + " " + getKindTitle(kind),
			[flow, kind](IGuiLoadingHandler*)
			{
				Fetched fetched;
				SteamGridDB::fetchAssets(kind, flow->game.id, fetched.assets, fetched.error);
				return fetched;
			},
			[flow, kind](Fetched fetched)
			{
				if (!fetched.error.empty())
				{
					showError(flow->window, fetched.error);
					return;
				}

				// Nothing for this kind: not worth an interruption, go on with the rest
				if (fetched.assets.empty())
				{
					askNextImage(flow);
					return;
				}

				flow->window->pushGui(new GuiSteamGridDbPicker(flow->window, getKindTitle(kind), SteamGridDB::describeGame(flow->game),
					kind, fetched.assets,
					[flow, kind](GuiSteamGridDbPicker::Result result, const SteamGridDB::Asset& picked)
					{
						switch (result)
						{
						case GuiSteamGridDbPicker::Result::Picked:
							flow->result.urls[SteamGridDB::getMetadataId(kind)] = ScraperSearchItem(picked.url);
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

	// Game found: images of every kind that is switched on
	void startPicking(FlowPtr flow, const SteamGridDB::Game& game)
	{
		flow->game = game;
		flow->result = ScraperSearchResult("SteamGridDB");
		flow->result.mediaOnly = true;
		flow->result.mdl.set(MetaDataId::Name, game.name);

		for (auto kind : SteamGridDB::getAllKinds())
			if (SteamGridDB::isEnabled(kind))
				flow->kinds.push_back(kind);

		if (flow->kinds.empty())
		{
			showError(flow->window, _("ALL THE STEAMGRIDDB IMAGES ARE DISABLED IN THE SCRAPER RESOURCES"));
			return;
		}

		askNextImage(flow);
	}

	// SteamGridDB: game search -> (game list when there is more than one) -> grid of images per kind -> download
	void runImageFlow(Window* window, const ScraperSearchParams& params, const std::function<void(bool, const ScraperSearchResult&)>& onDone)
	{
		if (!SteamGridDB::hasApiKey())
		{
			showError(window, _("STEAMGRIDDB API KEY IS MISSING. SET IT IN SCRAPER -> ACCOUNTS."));
			return;
		}

		auto flow = std::make_shared<ImageFlow>();
		flow->window = window;
		flow->params = params;
		flow->onDone = onDone;

		struct Found
		{
			std::vector<SteamGridDB::Game> games;
			std::string error;
		};

		const std::string term = SteamGridDB::getSearchTerm(params.game, params.nameOverride);

		window->pushGui(new GuiLoading<Found>(window, _("SEARCHING") + " STEAMGRIDDB",
			[term](IGuiLoadingHandler*)
			{
				Found found;
				SteamGridDB::searchGames(term, found.games, found.error);
				SteamGridDB::rankGames(found.games, term);
				return found;
			},
			[flow, term](Found found)
			{
				if (!found.error.empty())
				{
					showError(flow->window, found.error);
					return;
				}

				if (found.games.empty())
				{
					showError(flow->window, _("NO GAME FOUND IN STEAMGRIDDB FOR") + " \"" + term + "\"");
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

				showChoices(flow->window, _("SELECT THE GAME"), choices, "0", [flow, games](const std::string& id)
				{
					startPicking(flow, (*games)[std::stoi(id)]);
				});
			}));
	}

	void finish(const ScrapeMode* mode, ScraperSearchResult result, const ManualScrape::DoneFunc& onDone)
	{
		result.importTypes = mode->getImportTypes();
		result.scraper = mode->getScrapeDateName(); // the name the scrape date is recorded under
		onDone(result);
	}

	// The metadata search of a mode, restricted to its scraper and without the media the image scraper provides
	void runMetadataSearch(Window* window, ScraperSearchParams params, const ScrapeMode* mode, const std::function<void(const ScraperSearchResult&)>& onResult)
	{
		params.scraperFilter = Scraper::getScraperName(mode->getMetadataScraper());
		params.skipMedia = mode->getImageScraperMedia();

		window->pushGui(new GuiGameScraper(window, params, onResult));
	}

	void runMode(Window* window, ScraperSearchParams params, const ScrapeMode* mode, const ManualScrape::DoneFunc& onDone)
	{
		// ScreenScraper (or any other metadata scraper), optionally completed with the images
		if (!mode->isImagesOnly())
		{
			const bool withImages = mode->usesImageScraper();

			runMetadataSearch(window, params, mode, [window, params, mode, withImages, onDone](const ScraperSearchResult& metadata)
			{
				if (!withImages)
				{
					finish(mode, metadata, onDone);
					return;
				}

				// The game is identified: the same name is the right one in SteamGridDB, unless the user searched by hand
				ScraperSearchParams imageParams = params;
				if (imageParams.nameOverride.empty() && !metadata.mdl.get(MetaDataId::Name).empty())
					imageParams.nameOverride = metadata.mdl.get(MetaDataId::Name);

				runImageFlow(window, imageParams, [window, mode, metadata, onDone](bool picked, const ScraperSearchResult& images)
				{
					ScraperSearchResult merged = metadata;
					if (picked)
						merged.importMedia(images, mode->getImageScraperMedia());

					finish(mode, merged, onDone);
				});
			});

			return;
		}

		// SteamGridDB alone: the game keeps all its other data
		runImageFlow(window, params, [mode, onDone](bool picked, const ScraperSearchResult& images)
		{
			if (picked)
				finish(mode, images, onDone);
		});
	}

	// Search in every manual scraper, as it always was
	void runAllSources(Window* window, const ScraperSearchParams& params, const ManualScrape::DoneFunc& onDone)
	{
		window->pushGui(new GuiGameScraper(window, params, [onDone](const ScraperSearchResult& result)
		{
			ScraperSearchResult imported = result;

			// Import what the settings ask from the scraper that won the search
			auto mode = ScrapeMode::find(result.scraper);
			if (mode != nullptr)
				imported.importTypes = mode->getImportTypes();

			onDone(imported);
		}));
	}
}

void ManualScrape::start(Window* window, const ScraperSearchParams& params, const DoneFunc& onDone)
{
	const auto& modes = ScrapeMode::getAll();
	const ScrapeMode* current = ScrapeMode::current();

	if (current == nullptr)
	{
		showError(window, _("NO SCRAPER IS AVAILABLE IN THIS BUILD"));
		return;
	}

	ScraperSearchParams search = params;
	search.isManualScrape = true;

	// A single mode, or the user doesn't want to be asked: the one selected in the scraper settings
	if (modes.size() < 2 || !Settings::getInstance()->getBool("ScraperAskMode"))
	{
		runMode(window, search, current, onDone);
		return;
	}

	std::vector<Choice> choices;
	for (const auto& mode : modes)
		choices.push_back({ mode.getId(), mode.getLabel(), mode.getDescription() });

	// Every metadata scraper at once, the way manual scrapes worked before the modes
	choices.push_back({ ALL_SOURCES, _("ALL SOURCES"), _("Search in every enabled scraper and pick the result by hand") });

	showChoices(window, _("SCRAPE"), choices, current->getId(), [window, search, onDone](const std::string& id)
	{
		if (id == ALL_SOURCES)
		{
			runAllSources(window, search, onDone);
			return;
		}

		auto mode = ScrapeMode::find(id);
		if (mode != nullptr)
			runMode(window, search, mode, onDone);
	});
}
