#include "services/MobileConfigServer.h"

#include "httplib.h"

#include "LocaleES.h"
#include "Log.h"
#include "RetroAchievements.h"
#include "Settings.h"
#include "SystemConf.h"
#include "ThreadedHasher.h"
#include "Window.h"
#include "resources/ResourceManager.h"
#include "scrapers/SteamGridDBApi.h"

#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/x509v3.h>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <future>
#include <map>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace
{
	// How long the UI thread has to answer what a request asks of it
	const std::chrono::seconds UI_TIMEOUT(5);

	// The longest text of a field
	const size_t MAX_VALUE_LENGTH = 256;

	enum class Store { Settings, SystemConf };
	enum class Kind { Switch, Text, Secret };

	// What the page can set: its name in the page, where it is kept and how it is edited
	struct FieldDef
	{
		const char* name;
		Store store;
		const char* key;
		Kind kind;
	};

	const std::vector<FieldDef>& fieldDefs()
	{
		static const std::vector<FieldDef> defs =
		{
			{ "retroachievements.enabled",  Store::SystemConf, "global.retroachievements",          Kind::Switch },
			{ "retroachievements.username", Store::SystemConf, "global.retroachievements.username", Kind::Text },
			{ "retroachievements.password", Store::SystemConf, "global.retroachievements.password", Kind::Secret },
			{ "screenscraper.username",     Store::Settings,   "ScreenScraperUser",                 Kind::Text },
			{ "screenscraper.password",     Store::Settings,   "ScreenScraperPass",                 Kind::Secret },
			{ "igdb.client_id",             Store::Settings,   "IGDBClientID",                      Kind::Text },
			{ "igdb.client_secret",         Store::Settings,   "IGDBSecret",                        Kind::Secret },
			{ "steamgriddb.api_key",        Store::Settings,   SteamGridDB::API_KEY_SETTING,        Kind::Secret }
		};

		return defs;
	}

	const FieldDef* findField(const std::string& name)
	{
		for (const FieldDef& def : fieldDefs())
			if (name == def.name)
				return &def;

		return nullptr;
	}

	std::string readValue(const FieldDef& def)
	{
		return def.store == Store::Settings ? Settings::getInstance()->getString(def.key) : SystemConf::getInstance()->get(def.key);
	}

	// Returns whether it changed
	bool writeValue(const FieldDef& def, const std::string& value)
	{
		if (readValue(def) == value)
			return false;

		if (def.store == Store::Settings)
			Settings::getInstance()->setString(def.key, value);
		else
			SystemConf::getInstance()->set(def.key, value);

		return true;
	}

	std::string randomHex(size_t bytes)
	{
		std::vector<unsigned char> data(bytes);
		if (RAND_bytes(data.data(), (int)data.size()) != 1)
			return "";

		static const char* const digits = "0123456789abcdef";
		std::string hex;
		for (unsigned char b : data)
		{
			hex += digits[b >> 4];
			hex += digits[b & 15];
		}

		return hex;
	}

	// A comparison that takes the same time wherever the texts differ
	bool sameToken(const std::string& a, const std::string& b)
	{
		if (a.size() != b.size())
			return false;

		unsigned char diff = 0;
		for (size_t i = 0; i < a.size(); i++)
			diff |= (unsigned char)(a[i] ^ b[i]);

		return diff == 0;
	}

	// A text a person typed: nothing in it that is not a letter, a digit, a sign or a space
	bool validText(const std::string& text)
	{
		if (text.size() > MAX_VALUE_LENGTH)
			return false;

		return std::none_of(text.begin(), text.end(), [](char c) { return (unsigned char)c < 0x20 || c == 0x7F; });
	}

	// A self-signed certificate for this address and a key, both made now and only for this opening
	bool makeCertificate(const std::string& address, X509*& certificate, EVP_PKEY*& key)
	{
		certificate = nullptr;
		key = nullptr;

		EVP_PKEY_CTX* context = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
		if (context == nullptr)
			return false;

		bool ok = EVP_PKEY_keygen_init(context) > 0 &&
			EVP_PKEY_CTX_set_ec_paramgen_curve_nid(context, NID_X9_62_prime256v1) > 0 &&
			EVP_PKEY_keygen(context, &key) > 0;
		EVP_PKEY_CTX_free(context);
		if (!ok || key == nullptr)
			return false;

		certificate = X509_new();
		if (certificate == nullptr)
			return false;

		const std::string serial = randomHex(8);
		BIGNUM* number = nullptr;
		BN_hex2bn(&number, serial.c_str());
		if (number != nullptr)
		{
			BN_to_ASN1_INTEGER(number, X509_get_serialNumber(certificate));
			BN_free(number);
		}

		X509_set_version(certificate, 2);
		X509_gmtime_adj(X509_getm_notBefore(certificate), -3600);
		X509_gmtime_adj(X509_getm_notAfter(certificate), 24 * 3600);
		X509_set_pubkey(certificate, key);

		// (a name of our own: X509_get_subject_name is const in the newest OpenSSL)
		X509_NAME* name = X509_NAME_new();
		X509_NAME_add_entry_by_txt(name, "O", MBSTRING_ASC, (const unsigned char*)"Retrobox", -1, -1, 0);
		X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC, (const unsigned char*)"Retrobox", -1, -1, 0);
		X509_set_subject_name(certificate, name);
		X509_set_issuer_name(certificate, name);
		X509_NAME_free(name);

		// the name browsers check: the address itself
		X509V3_CTX extensions;
		X509V3_set_ctx_nodb(&extensions);
		X509V3_set_ctx(&extensions, certificate, certificate, nullptr, nullptr, 0);
		const std::string alternative = "IP:" + address;
		X509_EXTENSION* san = X509V3_EXT_conf_nid(nullptr, &extensions, NID_subject_alt_name, alternative.c_str());
		if (san != nullptr)
		{
			X509_add_ext(certificate, san, -1);
			X509_EXTENSION_free(san);
		}

		return X509_sign(certificate, key, EVP_sha256()) > 0;
	}

	std::string toJson(const rapidjson::Value& value)
	{
		rapidjson::StringBuffer buffer;
		rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
		value.Accept(writer);
		return buffer.GetString();
	}

	std::string errorJson(const std::string& message)
	{
		rapidjson::Document doc(rapidjson::kObjectType);
		auto& a = doc.GetAllocator();
		doc.AddMember("ok", false, a);
		doc.AddMember("error", rapidjson::Value(message.c_str(), a), a);
		return toJson(doc);
	}

	std::string pageText(const std::string& path)
	{
		const ResourceData data = ResourceManager::getInstance()->getFileData(path);
		return data.ptr && data.length > 0 ? std::string((const char*)data.ptr.get(), data.length) : std::string();
	}
}

// What the server and its requests share. The requests run in the server's threads and may outlive the screen that
// made it for a moment, so nothing here points to it: Window is only used in the UI thread, and only while `alive`.
struct MobileConfigState
{
	Window* window = nullptr;
	std::string token;
	std::atomic<bool> alive{ true };
	std::function<void(int)> onApplied; // only in the UI thread
};

namespace
{
	// Runs `work` in the UI thread and waits for what it returns. False if the screen is gone or the UI is not answering.
	template <typename T>
	bool onUiThread(const std::shared_ptr<MobileConfigState>& state, const std::function<T()>& work, T& result)
	{
		auto promise = std::make_shared<std::promise<T>>();
		std::future<T> future = promise->get_future();

		state->window->postToUiThread([work, promise, state]
		{
			// (the screen is closed by now: nothing is done)
			if (!state->alive.load())
				promise->set_exception(std::make_exception_ptr(std::runtime_error("closed")));
			else
				promise->set_value(work());
		});

		for (int waited = 0; waited < (int)UI_TIMEOUT.count() * 20; waited++)
		{
			if (!state->alive.load())
				return false;

			if (future.wait_for(std::chrono::milliseconds(50)) == std::future_status::ready)
			{
				try { result = future.get(); }
				catch (...) { return false; }
				return true;
			}
		}

		return false;
	}

	rapidjson::Value text(rapidjson::Document::AllocatorType& a, const std::string& value)
	{
		return rapidjson::Value(value.c_str(), (rapidjson::SizeType)value.size(), a);
	}

	// What the page shows: the texts, and what can be set with what it has now (never a secret: only whether it has one)
	std::string describeConfig()
	{
		rapidjson::Document doc(rapidjson::kObjectType);
		auto& a = doc.GetAllocator();

		rapidjson::Value ui(rapidjson::kObjectType);
		ui.AddMember("title", text(a, _("Configure from your phone")), a);
		ui.AddMember("apply", text(a, _("Save & apply")), a);
		ui.AddMember("cancel", text(a, _("Cancel")), a);
		ui.AddMember("changes", text(a, _("Unapplied changes")), a);
		ui.AddMember("applied", text(a, _("Applied")), a);
		ui.AddMember("nothing", text(a, _("There is nothing to apply.")), a);
		ui.AddMember("applying", text(a, _("Applying...")), a);
		ui.AddMember("isSet", text(a, _("Set")), a);
		ui.AddMember("notSet", text(a, _("Not set")), a);
		ui.AddMember("keep", text(a, _("Leave empty to keep it")), a);
		ui.AddMember("clear", text(a, _("Clear")), a);
		ui.AddMember("cleared", text(a, _("Will be cleared")), a);
		ui.AddMember("undo", text(a, _("Undo")), a);
		ui.AddMember("closed", text(a, _("The page is closed: open the screen of the code again.")), a);
		ui.AddMember("error", text(a, _("The changes were not applied")), a);
		doc.AddMember("ui", ui, a);

		rapidjson::Value sections(rapidjson::kArrayType);

		auto field = [&](const char* name, const std::string& label, const std::string& help)
		{
			const FieldDef* def = findField(name);
			rapidjson::Value f(rapidjson::kObjectType);
			f.AddMember("name", text(a, name), a);
			f.AddMember("label", text(a, label), a);
			f.AddMember("help", text(a, help), a);

			if (def->kind == Kind::Switch)
			{
				f.AddMember("type", "switch", a);
				f.AddMember("value", SystemConf::getInstance()->getBool(def->key), a);
			}
			else if (def->kind == Kind::Secret)
			{
				f.AddMember("type", "secret", a);
				f.AddMember("set", !readValue(*def).empty(), a);
			}
			else
			{
				f.AddMember("type", "text", a);
				f.AddMember("value", text(a, readValue(*def)), a);
			}

			return f;
		};

		auto group = [&](const std::string& title, std::vector<rapidjson::Value>& fields)
		{
			rapidjson::Value g(rapidjson::kObjectType);
			g.AddMember("title", text(a, title), a);
			rapidjson::Value list(rapidjson::kArrayType);
			for (rapidjson::Value& f : fields)
				list.PushBack(f, a);
			g.AddMember("fields", list, a);
			return g;
		};

		auto section = [&](const char* id, const std::string& title, std::vector<rapidjson::Value>& groups)
		{
			rapidjson::Value s(rapidjson::kObjectType);
			s.AddMember("id", text(a, id), a);
			s.AddMember("title", text(a, title), a);
			rapidjson::Value list(rapidjson::kArrayType);
			for (rapidjson::Value& g : groups)
				list.PushBack(g, a);
			s.AddMember("groups", list, a);
			sections.PushBack(s, a);
		};

		// Accounts
		{
			std::vector<rapidjson::Value> fields, groups;
			fields.push_back(field("retroachievements.enabled", _("Enable RetroAchievements"), _("The account is checked when you apply.")));
			fields.push_back(field("retroachievements.username", _("Username"), ""));
			fields.push_back(field("retroachievements.password", _("Password"), ""));
			groups.push_back(group("RetroAchievements", fields));
			section("accounts", _("Accounts"), groups);
		}

		// Scrapers
		{
			std::vector<rapidjson::Value> groups;

			std::vector<rapidjson::Value> screenscraper;
			screenscraper.push_back(field("screenscraper.username", _("Username"), ""));
			screenscraper.push_back(field("screenscraper.password", _("Password"), ""));
			groups.push_back(group("ScreenScraper", screenscraper));

			std::vector<rapidjson::Value> igdb;
			igdb.push_back(field("igdb.client_id", _("Client ID"), ""));
			igdb.push_back(field("igdb.client_secret", _("Client secret"), ""));
			groups.push_back(group("IGDB", igdb));

			std::vector<rapidjson::Value> steamgriddb;
			steamgriddb.push_back(field("steamgriddb.api_key", _("API key"), _("In your SteamGridDB profile, under Preferences, API.")));
			groups.push_back(group("SteamGridDB", steamgriddb));

			section("scrapers", _("Scrapers"), groups);
		}

		doc.AddMember("sections", sections, a);
		return toJson(doc);
	}

	// What the page asked for, checked
	struct Changes
	{
		std::map<std::string, std::string> values; // a text, or "1" and "0" for a switch
		std::vector<std::string> cleared;          // the secrets to empty
	};

	// Reads the body of /api/apply. Returns what is wrong, or nothing.
	std::string parseChanges(const std::string& body, Changes& changes)
	{
		rapidjson::Document doc;
		doc.Parse(body.c_str());
		if (doc.HasParseError() || !doc.IsObject())
			return "The request is not valid";

		if (doc.HasMember("changes") && doc["changes"].IsObject())
		{
			for (auto it = doc["changes"].MemberBegin(); it != doc["changes"].MemberEnd(); ++it)
			{
				const FieldDef* def = findField(it->name.GetString());
				if (def == nullptr)
					return "Unknown setting";

				if (def->kind == Kind::Switch)
				{
					if (!it->value.IsBool())
						return "The value is not valid";

					changes.values[def->name] = it->value.GetBool() ? "1" : "0";
				}
				else
				{
					if (!it->value.IsString() || !validText(it->value.GetString()))
						return "The value is not valid";

					// a secret left empty is not a change
					if (def->kind == Kind::Secret && std::string(it->value.GetString()).empty())
						continue;

					changes.values[def->name] = it->value.GetString();
				}
			}
		}

		if (doc.HasMember("clear") && doc["clear"].IsArray())
		{
			for (auto& item : doc["clear"].GetArray())
			{
				const FieldDef* def = item.IsString() ? findField(item.GetString()) : nullptr;
				if (def == nullptr || def->kind != Kind::Secret)
					return "Unknown setting";

				changes.cleared.push_back(def->name);
			}
		}

		return "";
	}

	// What RetroAchievements will have once the changes are applied, and whether its account has to be checked first
	struct AccountPlan
	{
		bool enabled = false;
		bool check = false;
		std::string username;
		std::string password;
	};

	std::string newValueOf(const char* name, const Changes& changes)
	{
		if (std::find(changes.cleared.begin(), changes.cleared.end(), name) != changes.cleared.end())
			return "";

		auto found = changes.values.find(name);
		return found != changes.values.end() ? found->second : readValue(*findField(name));
	}

	AccountPlan planAccount(const Changes& changes)
	{
		AccountPlan plan;
		const bool wasEnabled = SystemConf::getInstance()->getBool("global.retroachievements");

		auto enabled = changes.values.find("retroachievements.enabled");
		plan.enabled = enabled != changes.values.end() ? enabled->second == "1" : wasEnabled;
		plan.username = newValueOf("retroachievements.username", changes);
		plan.password = newValueOf("retroachievements.password", changes);

		plan.check = plan.enabled && (!wasEnabled ||
			plan.username != readValue(*findField("retroachievements.username")) ||
			plan.password != readValue(*findField("retroachievements.password")) ||
			SystemConf::getInstance()->get("global.retroachievements.token").empty());

		return plan;
	}

	// In the UI thread: writes the changes, and saves them if there are any. Returns how many settings changed.
	int writeChanges(Window* window, const Changes& changes, const AccountPlan& plan, const std::string& token)
	{
		int count = 0;
		const bool wasEnabled = SystemConf::getInstance()->getBool("global.retroachievements");

		for (const FieldDef& def : fieldDefs())
		{
			const bool cleared = std::find(changes.cleared.begin(), changes.cleared.end(), def.name) != changes.cleared.end();
			auto found = changes.values.find(def.name);
			if (!cleared && found == changes.values.end())
				continue;

			if (def.kind == Kind::Switch)
			{
				if (SystemConf::getInstance()->setBool(def.key, found->second == "1"))
					count++;
			}
			else if (writeValue(def, cleared ? "" : found->second))
				count++;
		}

		// RetroAchievements works with the token its account gave, as in its menu
		if (plan.check)
			SystemConf::getInstance()->set("global.retroachievements.token", token);
		else if (!plan.enabled)
			SystemConf::getInstance()->set("global.retroachievements.token", "");

		if (count > 0)
		{
			Settings::getInstance()->saveFile();
			SystemConf::getInstance()->saveSystemConf();
		}

		if (plan.enabled && !wasEnabled && !ThreadedHasher::isRunning())
			ThreadedHasher::start(window, ThreadedHasher::HASH_CHEEVOS_MD5, false, true);

		return count;
	}

	// The answer to /api/apply. Sets the status of the response when it is not 200.
	std::string applyChanges(const std::shared_ptr<MobileConfigState>& state, const std::string& body, int& status)
	{
		Changes changes;
		const std::string wrong = parseChanges(body, changes);
		if (!wrong.empty())
		{
			status = 400;
			return errorJson(wrong);
		}

		// what RetroAchievements will have, asked in the UI thread: the settings are only touched there
		AccountPlan plan;
		if (!onUiThread<AccountPlan>(state, [changes] { return planAccount(changes); }, plan))
		{
			status = 503;
			return errorJson("busy");
		}

		// its account is checked here, in the thread of the request, not to stop the screen while the network answers
		std::string token;
		if (plan.check)
		{
			if (plan.username.empty() || plan.password.empty())
			{
				status = 422;
				return errorJson(_("Enter the username and the password of RetroAchievements."));
			}

			std::string tokenOrError;
			if (!RetroAchievements::testAccount(plan.username, plan.password, tokenOrError))
			{
				status = 422;
				return errorJson(_("UNABLE TO ACTIVATE RETROACHIEVEMENTS:") + " " + tokenOrError);
			}

			token = tokenOrError;
		}

		int count = 0;
		Window* window = state->window;
		const bool done = onUiThread<int>(state, [state, window, changes, plan, token]
		{
			const int changed = writeChanges(window, changes, plan, token);
			if (state->onApplied)
				state->onApplied(changed);

			return changed;
		}, count);

		if (!done)
		{
			status = 503;
			return errorJson("busy");
		}

		rapidjson::Document doc(rapidjson::kObjectType);
		auto& a = doc.GetAllocator();
		doc.AddMember("ok", true, a);
		doc.AddMember("changed", count, a);
		return toJson(doc);
	}
}

bool MobileConfigServer::isAvailable()
{
#ifdef WIN32
	return false;
#else
	static int available = -1;
	if (available < 0)
	{
		available = 0;

		std::ifstream file("/usr/share/retrobox/components/system-settings/component.ini");
		std::string line;
		while (std::getline(file, line))
		{
			// capabilities = system-settings system-update ... mobile-config
			const size_t equals = line.find('=');
			if (equals == std::string::npos || line.compare(0, 12, "capabilities") != 0)
				continue;

			std::istringstream words(line.substr(equals + 1));
			std::string word;
			while (words >> word)
				if (word == "mobile-config")
					available = 1;
		}
	}

	return available == 1;
#endif
}

MobileConfigServer::MobileConfigServer(Window* window) : mWindow(window), mState(std::make_shared<MobileConfigState>())
{
	mState->window = window;
}

MobileConfigServer::~MobileConfigServer()
{
	stop();
}

void MobileConfigServer::setOnApplied(const std::function<void(int)>& onApplied)
{
	mState->onApplied = onApplied;
}

void MobileConfigServer::stop()
{
	mState->alive = false;
	mState->onApplied = nullptr;

	if (!mServer)
		return;

	// the listening socket closes now; the thread (and a request that is in flight, which may be waiting for the network) is
	// left to finish by itself, and takes the server with it
	mServer->stop();
	std::thread([server = std::move(mServer), thread = std::move(mThread)]() mutable
	{
		if (thread.joinable())
			thread.join();

		server.reset();
	}).detach();

	mUrl.clear();
}

std::string MobileConfigServer::start(const std::string& address)
{
	if (mServer)
		return "";

	mState->token = randomHex(16);
	if (mState->token.empty())
		return "No secure random numbers";

	X509* certificate = nullptr;
	EVP_PKEY* key = nullptr;
	if (!makeCertificate(address, certificate, key))
	{
		X509_free(certificate);
		EVP_PKEY_free(key);
		return "The certificate could not be made";
	}

	std::unique_ptr<httplib::SSLServer> server(new httplib::SSLServer(certificate, key));
	X509_free(certificate);
	EVP_PKEY_free(key);

	if (!server->is_valid())
		return "The secure server could not start";

	server->set_keep_alive_max_count(1); // the page does not stay connected: closing the screen leaves nothing behind
	server->set_read_timeout(5, 0);
	server->set_write_timeout(5, 0);
	server->set_payload_max_length(64 * 1024);
	server->new_task_queue = [] { return new httplib::ThreadPool(2); };

	std::shared_ptr<MobileConfigState> state = mState;

	auto authorized = [state](const httplib::Request& req)
	{
		std::string given = req.get_header_value("X-Token");
		if (given.empty())
			given = req.get_param_value("t");

		return sameToken(given, state->token);
	};

	auto secure = [](httplib::Response& res)
	{
		res.set_header("Cache-Control", "no-store");
		res.set_header("X-Content-Type-Options", "nosniff");
		res.set_header("Referrer-Policy", "no-referrer");
		res.set_header("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; img-src data:");
	};

	auto page = [authorized, secure](const httplib::Request& req, httplib::Response& res)
	{
		secure(res);
		if (!authorized(req))
		{
			res.status = 403;
			res.set_content("<!doctype html><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\">"
				"<body style=\"font-family:sans-serif;padding:2em\"><h2>Retrobox</h2>"
				"<p>This page is not open any more. Scan the code on the screen again.</p>", "text/html; charset=utf-8");
			return;
		}

		const std::string html = pageText(":/mobileconfig/index.html");
		if (html.empty())
		{
			res.status = 500;
			res.set_content("The page is missing.", "text/plain");
			return;
		}

		res.set_content(html, "text/html; charset=utf-8");
	};

	server->Get("/", page);
	server->Get("/index.html", page);

	server->Get("/api/config", [state, authorized, secure](const httplib::Request& req, httplib::Response& res)
	{
		secure(res);
		if (!authorized(req))
		{
			res.status = 403;
			res.set_content(errorJson("forbidden"), "application/json");
			return;
		}

		std::string json;
		const bool answered = onUiThread<std::string>(state, [] { return describeConfig(); }, json);
		if (!answered)
		{
			res.status = 503;
			res.set_content(errorJson("busy"), "application/json");
			return;
		}

		res.set_content(json, "application/json");
	});

	server->Post("/api/apply", [state, authorized, secure](const httplib::Request& req, httplib::Response& res)
	{
		secure(res);
		if (!authorized(req))
		{
			res.status = 403;
			res.set_content(errorJson("forbidden"), "application/json");
			return;
		}

		res.status = 200;
		res.set_content(applyChanges(state, req.body, res.status), "application/json");
	});

	// the port is bound here, not in the thread, so a port that is taken is known at once
	if (!server->bind_to_port(address.c_str(), PORT))
		return "The port " + std::to_string(PORT) + " is taken or the network is not there";

	mServer = std::move(server);
	httplib::Server* running = mServer.get();
	mThread = std::thread([running] { running->listen_after_bind(); });

	mUrl = "https://" + (address.find(':') != std::string::npos ? "[" + address + "]" : address) + ":" + std::to_string(PORT) + "/index.html?t=" + mState->token;
	LOG(LogInfo) << "MobileConfigServer: serving on port " << PORT;
	return "";
}
