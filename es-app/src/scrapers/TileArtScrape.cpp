#include "scrapers/TileArtScrape.h"

#include <algorithm>
#include <mutex>
#include <chrono>
#include <memory>
#include <thread>

#include "FileData.h"
#include "LocaleES.h"
#include "MediaLibrary.h"
#include "Paths.h"
#include "SystemPicker.h"
#include "Window.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiSettings.h"
#include "guis/GuiSteamGridDbPicker.h"
#include "scrapers/Scraper.h"
#include "scrapers/SteamGridDBApi.h"
#include "scrapers/ThreadedScraper.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

// What the name of a picture of the person for a tile starts with, and then when it was saved: a new one is not taken
// for the one that was read before
static const std::string OWN_PICTURE = "custom";

// What a file of the media of a game is: the name after the prefix of the game, without the extension
static std::string kindOf(const std::string& file, const std::string& prefix)
{
	const std::string name = file.substr(prefix.size());
	return name.substr(0, name.rfind('.'));
}

// The pictures of a game whose kind "wanted" says so
static std::vector<std::string> pictures(const std::string& prefix, const std::function<bool(const std::string&)>& wanted)
{
	std::vector<std::string> ret;
	for (const std::string& file : MediaLibrary::files(prefix))
		if (Utils::FileSystem::isImage(file) && wanted(kindOf(file, prefix)))
			ret.push_back(file);

	return ret;
}

// (the other pictures of a game are the ones of its gamelist)
static bool isOwnKind(const std::string& kind)
{
	return kind == "icon" || kind == "banner" || kind == "hero" || kind == "cover" || kind == "screenshot" || kind == "media" ||
		Utils::String::startsWith(kind, OWN_PICTURE);
}

namespace
{
	using SteamGridDB::AssetKind;

	// What the name of the file says about the picture
	const char* suffixOf(AssetKind kind)
	{
		switch (kind)
		{
		case AssetKind::Icon: return "icon";
		case AssetKind::Hero: return "banner";
		case AssetKind::Grid: return "cover";
		case AssetKind::Logo: return "logo";
		}

		return "picture";
	}

	std::string titleOf(AssetKind kind)
	{
		switch (kind)
		{
		case AssetKind::Icon: return _("ICON");
		case AssetKind::Hero: return _("BANNER");
		case AssetKind::Grid: return _("BOX ART");
		case AssetKind::Logo: return _("LOGO");
		}

		return "";
	}

	void showError(Window* window, const std::string& message)
	{
		window->pushGui(new GuiMsgBox(window, message));
	}

	struct Choice
	{
		std::string id;
		std::string label;
		std::string description;
	};

	// A menu of options; "onChoose" gets the id of the one picked (nothing happens on back)
	void showChoices(Window* window, const std::string& title, const std::vector<Choice>& choices, const std::function<void(const std::string&)>& onChoose)
	{
		auto menu = new GuiSettings(window, title);

		for (size_t i = 0; i < choices.size(); i++)
		{
			const std::string id = choices[i].id;

			menu->addWithDescription(choices[i].label, choices[i].description, nullptr, [menu, id, onChoose]
			{
				// closing the menu destroys this function and what it captured: what is needed afterwards is copied
				const std::string picked = id;
				const auto callback = onChoose;

				menu->close();
				callback(picked);
			}, "", i == 0, true);
		}

		window->pushGui(menu);
	}

	// The scrape of one game
	struct Flow
	{
		Window* window = nullptr;
		FileData* game = nullptr;
		SteamGridDB::Game found;
		std::string only; // "icon" or "banner" when only that kind is wanted (the apps): "" for any
		std::function<void(const std::string&)> onSaved;
	};

	typedef std::shared_ptr<Flow> FlowPtr;

	struct Fetched
	{
		std::vector<SteamGridDB::Asset> icons, heroes, covers;
		std::string error;
	};

	void download(const FlowPtr& flow, AssetKind kind, const SteamGridDB::Asset& asset)
	{
		const std::string prefix = MediaLibrary::prefix(flow->game);
		const std::string suffix = suffixOf(kind);
		std::string extension = Utils::FileSystem::getLowerExtension(asset.url);
		if (extension.size() < 2 || extension.size() > 5)
			extension = ".png";

		// the one it replaces, whatever its extension
		Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(prefix + "x"));
		for (const std::string& file : pictures(prefix, [&suffix](const std::string& name) { return name == suffix; }))
			Utils::FileSystem::removeFile(file);

		const std::string url = asset.url, target = prefix + suffix + extension;

		flow->window->pushGui(new GuiLoading<std::string>(flow->window, _("DOWNLOADING"),
			[url, target](IGuiLoadingHandler*)
			{
				ImageDownloadHandle handle(url, target, 0, 0);
				while (handle.status() == ASYNC_IN_PROGRESS)
					std::this_thread::sleep_for(std::chrono::milliseconds(50));

				const std::string saved = handle.getImageFileName();
				return handle.status() == ASYNC_DONE && Utils::FileSystem::exists(saved) ? saved : std::string();
			},
			[flow](std::string saved)
			{
				if (saved.empty())
				{
					showError(flow->window, _("THE IMAGE COULD NOT BE DOWNLOADED"));
					return;
				}

				flow->onSaved(saved);
			}));
	}

	void pick(const FlowPtr& flow, AssetKind kind, const std::vector<SteamGridDB::Asset>& assets)
	{
		flow->window->pushGui(new GuiSteamGridDbPicker(flow->window, titleOf(kind), SteamGridDB::describeGame(flow->found), kind, assets,
			[flow, kind](GuiSteamGridDbPicker::Result result, const SteamGridDB::Asset& picked)
			{
				if (result == GuiSteamGridDbPicker::Result::Picked)
					download(flow, kind, picked);
			}));
	}

	// The kinds of picture there are for the game: icons and heroes; box art where there are no icons
	void offer(const FlowPtr& flow, const Fetched& fetched)
	{
		struct Kind
		{
			AssetKind kind;
			const std::vector<SteamGridDB::Asset>* assets;
		};

		std::vector<Kind> kinds;
		if (!fetched.icons.empty())
			kinds.push_back({ AssetKind::Icon, &fetched.icons });
		else if (!fetched.covers.empty())
			kinds.push_back({ AssetKind::Grid, &fetched.covers });

		if (!fetched.heroes.empty())
			kinds.push_back({ AssetKind::Hero, &fetched.heroes });

		if (kinds.empty())
		{
			showError(flow->window, _("NO PICTURES FOUND IN STEAMGRIDDB"));
			return;
		}

		if (kinds.size() == 1)
		{
			pick(flow, kinds[0].kind, *kinds[0].assets);
			return;
		}

		// (the lists live as long as the menu does not matter: they are copied for what comes after)
		auto lists = std::make_shared<std::vector<std::pair<AssetKind, std::vector<SteamGridDB::Asset>>>>();
		std::vector<Choice> choices;
		for (size_t i = 0; i < kinds.size(); i++)
		{
			lists->push_back(std::make_pair(kinds[i].kind, *kinds[i].assets));
			choices.push_back({ std::to_string(i), titleOf(kinds[i].kind), std::to_string(kinds[i].assets->size()) });
		}

		showChoices(flow->window, _("WHICH KIND OF PICTURE"), choices, [flow, lists](const std::string& id)
		{
			const auto& chosen = (*lists)[std::stoi(id)];
			pick(flow, chosen.first, chosen.second);
		});
	}

	void fetchPictures(const FlowPtr& flow)
	{
		const std::string gameId = flow->found.id;
		const std::string only = flow->only;

		flow->window->pushGui(new GuiLoading<Fetched>(flow->window, _("SEARCHING") + " " + _("PICTURES"),
			[gameId, only](IGuiLoadingHandler*)
			{
				Fetched fetched;
				std::string error;

				if (only != "banner")
				{
					SteamGridDB::fetchAssets(AssetKind::Icon, gameId, fetched.icons, error);
					if (!error.empty())
					{
						fetched.error = error;
						return fetched;
					}
				}

				if (only != "icon")
				{
					SteamGridDB::fetchAssets(AssetKind::Hero, gameId, fetched.heroes, error);
					if (!error.empty())
					{
						fetched.error = error;
						return fetched;
					}
				}

				// box art stands in for the icons that are not there (not for the apps: they have an icon and a banner, nothing else)
				if (only.empty() && fetched.icons.empty())
					SteamGridDB::fetchAssets(AssetKind::Grid, gameId, fetched.covers, error);

				return fetched;
			},
			[flow](Fetched fetched)
			{
				if (!fetched.error.empty())
				{
					showError(flow->window, fetched.error);
					return;
				}

				offer(flow, fetched);
			}));
	}
}

std::string TileArtScrape::mediaDir(const std::string& systemName)
{
	// (what is scraped is in the folder of the data, which is the one of the person: where the themes and the music
	// are, and what a file manager gets at. On Android it is not the folder of the app: it is in the storage, and it
	// goes with the games when it is copied)
#ifdef __ANDROID__
	const std::string base = Paths::getDataPath() + "/";
#else
	const std::string base = Paths::getFrontendPath() + "/";
#endif

	// (what was kept in "pictures" is where the media are now, once)
	// (asked for by several threads: the others wait until it is moved)
	static std::once_flag moved;
	std::call_once(moved, [&base]
	{
		if (Utils::FileSystem::isDirectory(base + "pictures") && !Utils::FileSystem::exists(base + "media"))
			rename((base + "pictures").c_str(), (base + "media").c_str());
	});

	return base + "media/" + systemName;
}

// The first file of the game with one of the suffixes, in the order given
static std::string findPicture(const std::string& prefix, const std::vector<std::string>& suffixes)
{
	for (const std::string& suffix : suffixes)
		for (const std::string& file : pictures(prefix, [&suffix](const std::string& kind) { return kind == suffix; }))
			return file;

	return "";
}

static std::string findKind(const std::string& prefix, const std::string& kind)
{
	if (kind == "icon")
		return findPicture(prefix, { "icon" });

	if (kind == "banner")
		return findPicture(prefix, { "banner", "hero" });

	// what the scrapers of games leave: a screenshot, the physical media (the cartridge, the disc) and the hero
	if (kind == "screenshot" || kind == "media" || kind == "hero")
		return findPicture(prefix, { kind });

	return "";
}

std::string TileArtScrape::picturePath(FileData* game, const std::string& kind)
{
	return game == nullptr ? "" : findKind(MediaLibrary::prefix(game), kind);
}

std::string TileArtScrape::picturePath(const std::string& systemName, const std::string& gamePath, const std::string& kind)
{
	return findKind(MediaLibrary::prefix(systemName, gamePath), kind);
}

std::string TileArtScrape::currentMedia(FileData* game, MetaDataId id)
{
	const std::string kind = frontendMediaKind(id);
	return kind.empty() ? game->getMetadata(id) : picturePath(game, kind);
}

// Where a picture that comes from "source" goes in the media of a game, with what its name says of it
static std::string copyPicture(FileData* game, const std::string& suffix, const std::string& source)
{
	const std::string target = MediaLibrary::prefix(game) + suffix + Utils::FileSystem::getLowerExtension(source);

	Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(target));
	return target == source || Utils::FileSystem::copyFile(source, target) ? target : "";
}

std::string TileArtScrape::savePicture(FileData* game, const std::string& source)
{
	const std::string saved = copyPicture(game, OWN_PICTURE + std::to_string(time(nullptr)), source);
	if (!saved.empty()) // (the one that was there goes)
		for (const std::string& file : pictures(MediaLibrary::prefix(game), [](const std::string& kind) { return Utils::String::startsWith(kind, OWN_PICTURE); }))
			if (file != saved)
				Utils::FileSystem::removeFile(file);

	return saved;
}

void TileArtScrape::removePictures(FileData* game)
{
	if (game != nullptr)
		MediaLibrary::removeFiles(pictures(MediaLibrary::prefix(game), isOwnKind));
}

std::vector<TileArtScrape::Picture> TileArtScrape::savedPictures(FileData* game)
{
	std::vector<Picture> ret;
	if (game == nullptr)
		return ret;

	const std::string prefix = MediaLibrary::prefix(game);

	// (the pictures of the scrapers of games are not for the tiles)
	for (const std::string& file : ::pictures(prefix, [](const std::string& kind) { return isOwnKind(kind) && kind != "screenshot" && kind != "media"; }))
	{
		const std::string kind = kindOf(file, prefix);
		const bool own = Utils::String::startsWith(kind, OWN_PICTURE);
		ret.push_back({ own ? _("YOUR PICTURE") : Utils::String::toUpper(kind) + " (STEAMGRIDDB)", file });
	}

	return ret;
}

void TileArtScrape::start(Window* window, FileData* game, const std::function<void(const std::string& path)>& onSaved, const std::string& only)
{
	if (game == nullptr || ThreadedScraper::blocks(window))
		return;

	if (!SteamGridDB::hasApiKey())
	{
		showError(window, _("SteamGridDB API key is missing. Set it in Scraper -> Accounts."));
		return;
	}

	auto flow = std::make_shared<Flow>();
	flow->window = window;
	flow->game = game;
	flow->only = only;
	flow->onSaved = onSaved;

	const std::string term = SteamGridDB::getSearchTerm(game, "");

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

			if (found.games.size() == 1)
			{
				flow->found = found.games.front();
				fetchPictures(flow);
				return;
			}

			// homonyms and editions: the year and the stores tell them apart
			auto games = std::make_shared<std::vector<SteamGridDB::Game>>(found.games);

			std::vector<Choice> choices;
			for (size_t i = 0; i < games->size(); i++)
				choices.push_back({ std::to_string(i), Utils::String::toUpper((*games)[i].name), SteamGridDB::describeGame((*games)[i]) });

			showChoices(window, _("WHICH ONE IS IT?"), choices, [flow, games](const std::string& id)
			{
				flow->found = (*games)[std::stoi(id)];
				fetchPictures(flow);
			});
		}));
}

// ---------------------------------------------------------------------------------------------
// the apps: an icon and a banner, from SteamGridDB or from a file, and nothing from the scrapers of games

namespace
{
	// Puts a picture of the person in the media folder as the icon or banner of the app (the one that was there goes)
	std::string saveFromFile(FileData* app, const std::string& kind, const std::string& source)
	{
		const std::string target = copyPicture(app, kind, source);
		if (target.empty())
			return "";

		// whatever else there was for it (another extension, or a hero downloaded for the tiles)
		for (const std::string& file : pictures(MediaLibrary::prefix(app), [&kind](const std::string& name) { return name == kind || (kind == "banner" && name == "hero"); }))
			if (file != target)
				Utils::FileSystem::removeFile(file);

		return target;
	}
}

void TileArtScrape::scrapeApp(Window* window, FileData* app, const std::function<void()>& onDone)
{
	if (app == nullptr)
		return;

	const auto describe = [app](const std::string& kind)
	{
		return picturePath(app, kind).empty() ? _("NOT SAVED") : _("SAVED");
	};

	const std::vector<Choice> kinds = {
		{ "icon", _("ICON"), describe("icon") },
		{ "banner", _("BANNER"), describe("banner") }
	};

	showChoices(window, _("SCRAPE APP"), kinds, [window, app, onDone](const std::string& kind)
	{
		const std::vector<Choice> sources = {
			{ "steamgriddb", "STEAMGRIDDB", "" },
			{ "file", _("FROM A FILE"), "" }
		};

		showChoices(window, kind == "icon" ? _("ICON") : _("BANNER"), sources, [window, app, onDone, kind](const std::string& source)
		{
			const auto saved = [onDone](const std::string&)
			{
				if (onDone)
					onDone();
			};

			if (source == "steamgriddb")
			{
				start(window, app, saved, kind);
				return;
			}

			SystemPicker::image(window, kind == "icon" ? _("CHOOSE THE ICON") : _("CHOOSE THE BANNER"), "", [window, app, kind, saved](const std::string& path)
			{
				const std::string target = saveFromFile(app, kind, path);
				if (target.empty())
					showError(window, _("THE IMAGE COULD NOT BE SAVED"));
				else
					saved(target);
			});
		});
	});
}
