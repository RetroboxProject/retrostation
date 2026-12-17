#pragma once
#ifndef ES_APP_SERVICES_MOBILE_CONFIG_SCHEMA_H
#define ES_APP_SERVICES_MOBILE_CONFIG_SCHEMA_H

#include <functional>
#include <map>
#include <string>
#include <vector>

class Window;

// What "configure from your phone" can set, and how the page and the server treat it, without any HTTP in it.
//
// The settings of the page are DECLARED, not coded: a section (a tab of the page, named as the menu of the frontend that
// has these settings), with groups (the groups or tabs of that menu), with fields, each bound to the setting it edits.
// Adding a setting that is edited as a text, a secret or a switch is one line in MobileConfigPages.cpp; what is special
// about a group (RetroAchievements checks the account before it keeps it) is a hook of that group, not a case in the server.
// A group that its menu does not show is not declared at all (the pages ask the menu: see GuiMenu::showsGameSettings), so
// the page never offers what the frontend hides, and refuses it if a request asks for it.
namespace MobileConfig
{
	enum class Store { Settings, SystemConf }; // es_settings.cfg (Settings) or the system's configuration (SystemConf)
	enum class Kind { Switch, Text, Secret };  // a secret is never sent to the page, only whether it has a value

	struct Field
	{
		std::string id;    // its name in the page: unique in the whole schema
		Kind kind;
		Store store;
		std::string key;   // the setting it edits
		std::string label; // translated
		std::string help;  // translated, may be empty
	};

	// The values of the fields of one group in a request: what they are now and what the page asks. The hooks of the group
	// read it and may ask for more settings to be written (see also()). Switches are "1" and "0". Texts are trimmed: a phone's
	// keyboard likes to add a space.
	class Edit
	{
	public:
		// the value the field will have: what was asked, else what it has
		std::string value(const std::string& id) const;
		bool flag(const std::string& id) const { return value(id) == "1"; }

		// what it has now
		std::string before(const std::string& id) const;
		bool flagBefore(const std::string& id) const { return before(id) == "1"; }

		// asked, and not what it has
		bool changed(const std::string& id) const;
		bool anyChanged() const;

		// A setting of the group that is not one of its fields (a token that the account gave...), written with the
		// rest. Its value is a text; it does not count as a change of the page.
		void also(Store store, const std::string& key, const std::string& value);

		// (for prepare() and commit(); the hooks do not need them)
		std::map<std::string, std::string> mNow;
		std::map<std::string, std::string> mNext;
		struct Extra { Store store; std::string key; std::string value; };
		std::vector<Extra> mExtras;
	};

	struct Group
	{
		std::string title; // translated
		std::vector<Field> fields;

		// Called when the group has changes, away from the UI thread (it may wait for the network, and must not touch the
		// frontend: it has the Edit and whatever it captured when the group was declared). Returns why the changes cannot be
		// applied, or nothing; if any group says no, nothing at all is applied.
		std::function<std::string(Edit&)> check;

		// Called in the UI thread after the group's changes are written, if it had any
		std::function<void(Window*, const Edit&)> applied;
	};

	struct Section
	{
		std::string id;
		std::string title; // translated
		std::vector<Group> groups;
	};

	struct Schema
	{
		std::vector<Section> sections;

		Group& group(const std::string& sectionId, const std::string& sectionTitle, const std::string& groupTitle);
		const Field* find(const std::string& id) const;
	};

	// The settings the frontend offers now (UI thread): the pages in MobileConfigPages.cpp, each only if its menu is shown
	Schema buildSchema();

	// What the page shows (UI thread): its texts, the sections and what each field has (a secret only says whether it is set)
	std::string describe();

	// A request, understood and checked (UI thread): what to do, or why not
	struct Plan
	{
		struct Part
		{
			Group group; // (its fields are not used: it carries the hooks)
			Edit edit;
			std::vector<Field> fields;
		};

		std::vector<Part> parts;
		int status = 200;
		std::string error; // empty if the request is good
	};

	// Reads the body of /api/apply: {"changes": {id: text or bool}, "clear": [ids of secrets]}
	Plan prepare(const std::string& body);

	// Runs the checks of the groups (NOT in the UI thread). Returns why not, or nothing.
	std::string check(Plan& plan);

	// Writes what the plan says, saves and runs the groups' hooks (UI thread). Returns how many settings of the page changed.
	int commit(Window* window, Plan& plan);
}

#endif // ES_APP_SERVICES_MOBILE_CONFIG_SCHEMA_H
