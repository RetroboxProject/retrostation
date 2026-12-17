// The settings that "configure from your phone" offers (see MobileConfigSchema.h for how they are declared).
//
// Each page is a function that adds its groups to the schema, whatever the menus of the frontend show (they do not decide
// what the phone can set). To offer another setting: a line with its field in a group; another group: another function
// here, named in buildSchema(). The titles and labels are the ones of the menus (the same texts, so already translated).

#include "services/MobileConfigSchema.h"

#include "LocaleES.h"
#include "RetroAchievements.h"
#include "ThreadedHasher.h"
#include "SystemConf.h"
#include "scrapers/SteamGridDBApi.h"

namespace MobileConfig
{
	namespace
	{
		Field text(const std::string& id, Store store, const std::string& key, const std::string& label, const std::string& help = "")
		{
			return Field{ id, Kind::Text, store, key, label, help };
		}

		Field secret(const std::string& id, Store store, const std::string& key, const std::string& label, const std::string& help = "")
		{
			return Field{ id, Kind::Secret, store, key, label, help };
		}

		Field toggle(const std::string& id, Store store, const std::string& key, const std::string& label, const std::string& help = "")
		{
			return Field{ id, Kind::Switch, store, key, label, help };
		}

		// The section of the games: their accounts (RetroAchievements and the scrapers')
		const char* const GAMES = "games";

		// GAMES > RETROACHIEVEMENTS
		void addRetroAchievements(Schema& schema)
		{
			const std::string enabled = "retroachievements.enabled", username = "retroachievements.username", password = "retroachievements.password";
			const char* const tokenKey = "global.retroachievements.token";

			Group& group = schema.group(GAMES, _("GAME SETTINGS"), _("RETROACHIEVEMENTS"));
			group.fields.push_back(toggle(enabled, Store::SystemConf, "global.retroachievements", _("RETROACHIEVEMENTS"), _("The account is checked when you apply.")));
			group.fields.push_back(text(username, Store::SystemConf, "global.retroachievements.username", _("USERNAME")));
			group.fields.push_back(secret(password, Store::SystemConf, "global.retroachievements.password", _("PASSWORD")));
			group.fields.push_back(secret("retroachievements.apikey", Store::SystemConf, "global.retroachievements.apikey", _("WEB API KEY"),
				_("For the profile and the achievements of a game: retroachievements.org, Settings, Keys.")));

			// as its menu does: with the account on, the account is checked when something about it changes (or there is no
			// token), and what it gives is kept; with it off, the token goes
			const bool hadToken = !SystemConf::getInstance()->get(tokenKey).empty();
			group.check = [=](Edit& edit)
			{
				if (!edit.flag(enabled))
				{
					edit.also(Store::SystemConf, tokenKey, "");
					return std::string();
				}

				if (edit.flagBefore(enabled) && !edit.changed(username) && !edit.changed(password) && hadToken)
					return std::string();

				std::string tokenOrError;
				if (!RetroAchievements::testAccount(edit.value(username), edit.value(password), tokenOrError))
					return _("UNABLE TO ACTIVATE RETROACHIEVEMENTS:") + " " + tokenOrError;

				edit.also(Store::SystemConf, tokenKey, tokenOrError);
				return std::string();
			};

			// the games are hashed for it when it is turned on (as in its menu)
			group.applied = [=](Window* window, const Edit& edit)
			{
				if (edit.flag(enabled) && !edit.flagBefore(enabled) && !ThreadedHasher::isRunning())
					ThreadedHasher::start(window, ThreadedHasher::HASH_CHEEVOS_MD5, false, true);
			};
		}

		// GAMES > SCREENSCRAPER, IGDB, STEAMGRIDDB (the accounts of the scraper)
		void addScraperAccounts(Schema& schema)
		{
			Group& screenscraper = schema.group(GAMES, _("GAME SETTINGS"), _("SCREENSCRAPER"));
			screenscraper.fields.push_back(text("screenscraper.username", Store::Settings, "ScreenScraperUser", _("USERNAME")));
			screenscraper.fields.push_back(secret("screenscraper.password", Store::Settings, "ScreenScraperPass", _("PASSWORD")));

			Group& igdb = schema.group(GAMES, _("GAME SETTINGS"), _("IGDB"));
			igdb.fields.push_back(text("igdb.client_id", Store::Settings, "IGDBClientID", _("CLIENT ID")));
			igdb.fields.push_back(secret("igdb.client_secret", Store::Settings, "IGDBSecret", _("CLIENT SECRET")));

			Group& steamgriddb = schema.group(GAMES, _("GAME SETTINGS"), _("STEAMGRIDDB"));
			steamgriddb.fields.push_back(secret("steamgriddb.api_key", Store::Settings, SteamGridDB::API_KEY_SETTING, _("API KEY")));
		}
	}

	Schema buildSchema()
	{
		Schema schema;
		addRetroAchievements(schema);
		addScraperAccounts(schema);
		return schema;
	}
}
