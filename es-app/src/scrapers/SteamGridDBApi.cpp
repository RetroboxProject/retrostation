#include "scrapers/SteamGridDBApi.h"

#include <algorithm>
#include <ctime>

#include <rapidjson/document.h>

#include "FileData.h"
#include "LocaleES.h"
#include "Log.h"
#include "Settings.h"
#include "utils/StringUtil.h"

namespace SteamGridDB
{
	const char* const API_KEY_SETTING = "SteamGridDBApiKey";

	namespace
	{
		const char* const API_URL = "https://www.steamgriddb.com/api/v2";

		// Pictures offered per kind: the best rated ones are enough to choose from
		const size_t MAX_ASSETS = 36;

		// Vertical (2:3) grids, the proportion of a game box
		const char* const COVER_DIMENSIONS = "600x900,342x482,660x930";

		// Animated images (webm, apng, gif) are not supported by the gamelist views
		const char* const COMMON_FILTERS = "types=static&nsfw=false&humor=false";

		const char* getEndpoint(AssetKind kind)
		{
			switch (kind)
			{
			case AssetKind::Hero:
			case AssetKind::FrontHero: return "heroes";
			case AssetKind::Logo: return "logos";
			case AssetKind::Icon: return "icons";
			default: return "grids";
			}
		}

		std::string getString(const rapidjson::Value& object, const char* name)
		{
			if (object.HasMember(name) && object[name].IsString())
				return object[name].GetString();

			return "";
		}

		int getInt(const rapidjson::Value& object, const char* name)
		{
			if (object.HasMember(name) && object[name].IsInt())
				return object[name].GetInt();

			return 0;
		}

		// Parses the common envelope: {"success": true, "data": [...]}
		bool parseEnvelope(const std::string& json, rapidjson::Document& doc, std::string& error)
		{
			doc.Parse(json.c_str());
			if (doc.HasParseError() || !doc.IsObject())
			{
				error = "SteamGridDB: INVALID RESPONSE";
				return false;
			}

			if (doc.HasMember("success") && doc["success"].IsBool() && !doc["success"].GetBool())
			{
				error = "SteamGridDB: REQUEST REFUSED";
				if (doc.HasMember("errors") && doc["errors"].IsArray() && doc["errors"].Size() > 0 && doc["errors"][0].IsString())
					error = std::string("SteamGridDB: ") + doc["errors"][0].GetString();

				return false;
			}

			if (!doc.HasMember("data") || !doc["data"].IsArray())
			{
				error = "SteamGridDB: INVALID RESPONSE";
				return false;
			}

			return true;
		}

		bool isStaticImage(const rapidjson::Value& item)
		{
			std::string mime = Utils::String::toLower(getString(item, "mime"));
			return mime.empty() || mime == "image/png" || mime == "image/jpeg";
		}

		// Runs a GET request and returns the body ("" with an error message on failure; a 404 is "no results")
		bool get(const std::string& url, std::string& body, std::string& error)
		{
			HttpReqOptions options = requestOptions();
			HttpReq request(url, &options);
			request.wait();

			switch (request.status())
			{
			case HttpReq::REQ_SUCCESS:
				body = request.getContent();
				return true;

			case HttpReq::REQ_404_NOTFOUND:
				body = "{\"success\":true,\"data\":[]}";
				return true;

			case HttpReq::REQ_401_FORBIDDEN:
			case HttpReq::REQ_403_BADLOGIN:
				error = _("STEAMGRIDDB REJECTED THE API KEY");
				return false;

			default:
				error = "SteamGridDB: " + request.getErrorMsg();
				return false;
			}
		}
	}

	const std::vector<AssetKind>& getAllKinds()
	{
		static const std::vector<AssetKind> kinds = { AssetKind::Grid, AssetKind::Hero, AssetKind::FrontHero, AssetKind::Icon, AssetKind::Logo };
		return kinds;
	}

	MetaDataId getMetadataId(AssetKind kind)
	{
		switch (kind)
		{
		case AssetKind::Hero: return MetaDataId::Image;
		case AssetKind::FrontHero: return MetaDataId::FrontHero;
		case AssetKind::Logo: return MetaDataId::Marquee;
		case AssetKind::Icon: return MetaDataId::Icon;
		default: return MetaDataId::Thumbnail;
		}
	}

	bool getKind(MetaDataId id, AssetKind& kind)
	{
		for (auto candidate : getAllKinds())
		{
			if (getMetadataId(candidate) == id)
			{
				kind = candidate;
				return true;
			}
		}

		return false;
	}

	bool hasApiKey()
	{
		return !Utils::String::trim(Settings::getInstance()->getString(API_KEY_SETTING)).empty();
	}

	HttpReqOptions requestOptions()
	{
		HttpReqOptions options;
		options.customHeaders.push_back("Authorization: Bearer " + Utils::String::trim(Settings::getInstance()->getString(API_KEY_SETTING)));
		options.customHeaders.push_back("Accept: application/json");
		options.verifySsl = true; // the API key travels in the request
		options.acceptCompressed = true;
		options.quietErrors = true;
		return options;
	}

	std::string searchUrl(const std::string& term)
	{
		return std::string(API_URL) + "/search/autocomplete/" + HttpReq::urlEncode(term);
	}

	std::string assetsUrl(AssetKind kind, const std::string& gameId)
	{
		std::string url = std::string(API_URL) + "/" + getEndpoint(kind) + "/game/" + HttpReq::urlEncode(gameId) + "?" + COMMON_FILTERS;
		if (kind == AssetKind::Grid)
			url += std::string("&dimensions=") + COVER_DIMENSIONS;

		return url;
	}

	bool parseGames(const std::string& json, std::vector<Game>& games, std::string& error)
	{
		rapidjson::Document doc;
		if (!parseEnvelope(json, doc, error))
			return false;

		for (const auto& item : doc["data"].GetArray())
		{
			if (!item.IsObject() || !item.HasMember("id") || !item["id"].IsInt())
				continue;

			Game game;
			game.id = std::to_string(item["id"].GetInt());
			game.name = getString(item, "name");
			if (game.name.empty())
				continue;

			if (item.HasMember("verified") && item["verified"].IsBool())
				game.verified = item["verified"].GetBool();

			if (item.HasMember("release_date") && item["release_date"].IsInt64())
			{
				time_t stamp = (time_t) item["release_date"].GetInt64();
				struct tm date;
				if (gmtime_r(&stamp, &date) != nullptr)
					game.year = date.tm_year + 1900;
			}

			if (item.HasMember("types") && item["types"].IsArray())
				for (const auto& type : item["types"].GetArray())
					if (type.IsString())
						game.types.push_back(type.GetString());

			// The same game can be listed twice
			if (std::none_of(games.cbegin(), games.cend(), [&game](const Game& g) { return g.id == game.id; }))
				games.push_back(game);
		}

		return true;
	}

	bool parseAssets(const std::string& json, std::vector<Asset>& assets, std::string& error)
	{
		rapidjson::Document doc;
		if (!parseEnvelope(json, doc, error))
			return false;

		for (const auto& item : doc["data"].GetArray())
		{
			if (!item.IsObject() || !isStaticImage(item))
				continue;

			Asset asset;
			asset.url = getString(item, "url");
			if (asset.url.empty())
				continue;

			asset.thumbUrl = getString(item, "thumb");
			if (asset.thumbUrl.empty())
				asset.thumbUrl = asset.url;

			asset.id = std::to_string(getInt(item, "id"));
			asset.width = getInt(item, "width");
			asset.height = getInt(item, "height");
			asset.score = getInt(item, "upvotes") - getInt(item, "downvotes");

			if (item.HasMember("author") && item["author"].IsObject())
				asset.author = getString(item["author"], "name");

			assets.push_back(asset);
		}

		// Best rated first
		std::stable_sort(assets.begin(), assets.end(), [](const Asset& a, const Asset& b) { return a.score > b.score; });

		if (assets.size() > MAX_ASSETS)
			assets.resize(MAX_ASSETS);

		return true;
	}

	bool searchGames(const std::string& term, std::vector<Game>& games, std::string& error)
	{
		games.clear();

		std::string body;
		if (!get(searchUrl(term), body, error))
			return false;

		if (!parseGames(body, games, error))
			return false;

		rankGames(games, term);
		return true;
	}

	bool fetchAssets(AssetKind kind, const std::string& gameId, std::vector<Asset>& assets, std::string& error)
	{
		assets.clear();

		std::string body;
		if (!get(assetsUrl(kind, gameId), body, error) || !parseAssets(body, assets, error))
			return false;

		// Few retro games have vertical grids: fall back to any size rather than offering nothing
		if (assets.empty() && kind == AssetKind::Grid)
		{
			std::string url = std::string(API_URL) + "/grids/game/" + HttpReq::urlEncode(gameId) + "?" + COMMON_FILTERS;
			if (!get(url, body, error) || !parseAssets(body, assets, error))
				return false;
		}

		return true;
	}

	std::string normalizeName(const std::string& name)
	{
		std::string key;
		for (unsigned char c : Utils::String::toLower(name))
			if (std::isalnum(c) || c >= 0x80)
				key.push_back((char) c);

		return key;
	}

	void rankGames(std::vector<Game>& games, const std::string& searched)
	{
		const std::string wanted = normalizeName(searched);
		std::stable_partition(games.begin(), games.end(), [&wanted](const Game& g) { return normalizeName(g.name) == wanted; });
	}

	std::string describeGame(const Game& game)
	{
		std::string text = game.year > 0 ? std::to_string(game.year) : _("UNKNOWN YEAR");

		if (!game.types.empty())
		{
			std::string stores;
			for (const auto& type : game.types)
				stores += (stores.empty() ? "" : ", ") + Utils::String::toUpper(type);

			text += "  -  " + stores;
		}

		return text;
	}

	std::string getSearchTerm(FileData* game, const std::string& nameOverride)
	{
		if (!nameOverride.empty())
			return nameOverride;

		return game->getCleanName();
	}
}
