#include "scrapers/TileArtScrape.h"

#include <algorithm>
#include <set>
#include <cstdio>
#include <chrono>
#include <memory>
#include <thread>

#include "FileData.h"
#include "LocaleES.h"
#include "Paths.h"
#include "SystemPicker.h"
#include "Window.h"
#include "guis/GuiLoading.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiSettings.h"
#include "guis/GuiSteamGridDbPicker.h"
#include "scrapers/Scraper.h"
#include "scrapers/SteamGridDBApi.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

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

	// The file the picture is saved in (without the extension, which the download settles)
	std::string targetOf(FileData* game, AssetKind kind)
	{
		return TileArtScrape::mediaDir(game->getSystemName()) + "/" + Utils::FileSystem::getStem(game->getPath()) + "_" + suffixOf(kind);
	}

	void download(const FlowPtr& flow, AssetKind kind, const SteamGridDB::Asset& asset)
	{
		const std::string base = targetOf(flow->game, kind);
		std::string extension = Utils::FileSystem::getLowerExtension(asset.url);
		if (extension.size() < 2 || extension.size() > 5)
			extension = ".png";

		// the one it replaces, whatever its extension
		const std::string dir = Utils::FileSystem::getParent(base);
		const std::string stem = Utils::FileSystem::getStem(base);
		Utils::FileSystem::createDirectory(dir);
		for (const std::string& file : Utils::FileSystem::getDirContent(dir))
			if (Utils::FileSystem::getStem(file) == stem && Utils::FileSystem::isImage(file))
				Utils::FileSystem::removeFile(file);

		const std::string url = asset.url, target = base + extension;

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
	static bool moved = false;
	if (!moved)
	{
		moved = true;
		if (Utils::FileSystem::isDirectory(base + "pictures") && !Utils::FileSystem::exists(base + "media"))
			rename((base + "pictures").c_str(), (base + "media").c_str());
	}

	return base + "media/" + systemName;
}

// The first file of the game with one of the suffixes, in the order given
static std::string findPicture(const std::string& systemName, const std::string& gamePath, const std::vector<std::string>& suffixes)
{
	const std::string dir = TileArtScrape::mediaDir(systemName);
	if (!Utils::FileSystem::isDirectory(dir))
		return "";

	const std::string stem = Utils::FileSystem::getStem(gamePath);
	Utils::FileSystem::stringList list = Utils::FileSystem::getDirContent(dir);
	std::vector<std::string> files(list.begin(), list.end());
	std::sort(files.begin(), files.end());

	for (const std::string& suffix : suffixes)
		for (const std::string& file : files)
			if (Utils::FileSystem::getStem(file) == stem + "_" + suffix && Utils::FileSystem::isImage(file))
				return file;

	return "";
}

std::string TileArtScrape::picturePath(FileData* game, const std::string& kind)
{
	return game == nullptr ? "" : picturePath(game->getSystemName(), game->getPath(), kind);
}

std::string TileArtScrape::picturePath(const std::string& systemName, const std::string& gamePath, const std::string& kind)
{
	if (kind == "icon")
		return findPicture(systemName, gamePath, { "icon" });

	if (kind == "banner")
		return findPicture(systemName, gamePath, { "banner", "hero" });

	// what the scrapers of games leave: a screenshot, the physical media (the cartridge, the disc) and the hero
	if (kind == "screenshot" || kind == "media" || kind == "hero")
		return findPicture(systemName, gamePath, { kind });

	return "";
}

std::string TileArtScrape::currentMedia(FileData* game, MetaDataId id)
{
	const std::string kind = frontendMediaKind(id);
	return kind.empty() ? game->getMetadata(id) : picturePath(game, kind);
}

std::string TileArtScrape::pictureKind(FileData* game, const std::string& path)
{
	if (path.empty())
		return "";

	for (const char* kind : { "icon", "banner" })
		if (picturePath(game, kind) == path)
			return kind;

	return "";
}

// The picture of the person for the tile: <name>_image-<when>, so that a new one is not taken for the one that was read before
static const std::string OWN_PICTURE = "image-";

static void removeOwnPicture(const std::string& dir, const std::string& stem, const std::string& except = "")
{
	for (const std::string& file : Utils::FileSystem::getDirContent(dir))
		if (file != except && Utils::String::startsWith(Utils::FileSystem::getStem(file), stem + "_" + OWN_PICTURE))
			Utils::FileSystem::removeFile(file);
}

// Where a picture that comes from "source" goes in the media of a game, with what its name says of it
static std::string copyPicture(FileData* game, const std::string& suffix, const std::string& source)
{
	const std::string dir = TileArtScrape::mediaDir(game->getSystemName());
	const std::string target = dir + "/" + Utils::FileSystem::getStem(game->getPath()) + "_" + suffix + Utils::FileSystem::getLowerExtension(source);

	Utils::FileSystem::createDirectory(dir);
	return target == source || Utils::FileSystem::copyFile(source, target) ? target : "";
}

std::string TileArtScrape::savePicture(FileData* game, const std::string& source)
{
	const std::string saved = copyPicture(game, OWN_PICTURE + std::to_string(time(nullptr)), source);
	if (!saved.empty())
		removeOwnPicture(Utils::FileSystem::getParent(saved), Utils::FileSystem::getStem(game->getPath()), saved);

	return saved;
}

// The game a file of the media of a system is the picture of (<name>_<kind>), or "" if it is another file
static std::string pictureOwner(const std::string& file)
{
	const std::string name = Utils::FileSystem::getStem(file);
	const size_t mark = name.rfind('_');
	if (mark == std::string::npos || !Utils::FileSystem::isImage(file))
		return "";

	static const std::set<std::string> kinds = { "icon", "banner", "hero", "cover", "screenshot", "media" };

	const std::string kind = name.substr(mark + 1);
	if (kinds.count(kind) == 0 && !Utils::String::startsWith(kind, OWN_PICTURE))
		return "";

	return name.substr(0, mark);
}

// Deletes the pictures of the games of a system that "unwanted" says so
static void removePicturesIf(const std::string& systemName, const std::function<bool(const std::string&)>& unwanted)
{
	const std::string dir = TileArtScrape::mediaDir(systemName);
	if (!Utils::FileSystem::isDirectory(dir))
		return;

	for (const std::string& file : Utils::FileSystem::getDirContent(dir))
	{
		const std::string owner = pictureOwner(file);
		if (!owner.empty() && unwanted(owner))
			Utils::FileSystem::removeFile(file);
	}
}

void TileArtScrape::removePictures(FileData* game)
{
	if (game == nullptr)
		return;

	// other names that start the same ("App" and "App_2") are not touched
	const std::string stem = Utils::FileSystem::getStem(game->getPath());
	removePicturesIf(game->getSystemName(), [stem](const std::string& owner) { return owner == stem; });
}

void TileArtScrape::removeOrphans(const std::string& systemName, const std::set<std::string>& games)
{
	removePicturesIf(systemName, [&games](const std::string& owner) { return games.count(owner) == 0; });
}

std::vector<TileArtScrape::Picture> TileArtScrape::savedPictures(FileData* game)
{
	std::vector<Picture> pictures;
	if (game == nullptr)
		return pictures;

	const std::string dir = mediaDir(game->getSystemName());
	if (!Utils::FileSystem::isDirectory(dir))
		return pictures;

	const std::string prefix = Utils::FileSystem::getStem(game->getPath()) + "_";
	Utils::FileSystem::stringList list = Utils::FileSystem::getDirContent(dir);
	std::vector<std::string> files(list.begin(), list.end());
	std::sort(files.begin(), files.end());

	for (const std::string& file : files)
	{
		const std::string stem = Utils::FileSystem::getStem(file);
		if (stem.compare(0, prefix.size(), prefix) != 0 || !Utils::FileSystem::isImage(file))
			continue;

		// (the pictures of the scrapers of games are not for the tiles)
		const std::string suffix = stem.substr(prefix.size());
		if (suffix == "screenshot" || suffix == "media")
			continue;

		const bool own = Utils::String::startsWith(suffix, OWN_PICTURE);
		pictures.push_back({ own ? _("YOUR PICTURE") : Utils::String::toUpper(suffix) + " (STEAMGRIDDB)", file });
	}

	return pictures;
}

void TileArtScrape::start(Window* window, FileData* game, const std::function<void(const std::string& path)>& onSaved, const std::string& only)
{
	if (game == nullptr)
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
		const std::string stem = Utils::FileSystem::getStem(target);
		for (const std::string& file : Utils::FileSystem::getDirContent(Utils::FileSystem::getParent(target)))
		{
			const std::string name = Utils::FileSystem::getStem(file);
			if (file != target && Utils::FileSystem::isImage(file) && (name == stem || (kind == "banner" && name == Utils::FileSystem::getStem(app->getPath()) + "_hero")))
				Utils::FileSystem::removeFile(file);
		}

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
