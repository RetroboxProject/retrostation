#include "services/MobileConfigSchema.h"

#include "LocaleES.h"
#include "Settings.h"
#include "SystemConf.h"

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <algorithm>
#include <set>

namespace MobileConfig
{
	namespace
	{
		// The longest text of a field
		const size_t MAX_VALUE_LENGTH = 256;

		std::string readField(const Field& field)
		{
			if (field.kind == Kind::Switch)
			{
				const bool on = field.store == Store::Settings ? Settings::getInstance()->getBool(field.key) : SystemConf::getInstance()->getBool(field.key);
				return on ? "1" : "0";
			}

			return field.store == Store::Settings ? Settings::getInstance()->getString(field.key) : SystemConf::getInstance()->get(field.key);
		}

		// Returns whether it changed
		bool writeField(const Field& field, const std::string& value)
		{
			if (readField(field) == value)
				return false;

			if (field.kind == Kind::Switch)
			{
				if (field.store == Store::Settings)
					Settings::getInstance()->setBool(field.key, value == "1");
				else
					SystemConf::getInstance()->setBool(field.key, value == "1");

				return true;
			}

			if (field.store == Store::Settings)
				Settings::getInstance()->setString(field.key, value);
			else
				SystemConf::getInstance()->set(field.key, value);

			return true;
		}

		std::string trim(const std::string& text)
		{
			const char* spaces = " \t";
			const size_t first = text.find_first_not_of(spaces);
			if (first == std::string::npos)
				return "";

			return text.substr(first, text.find_last_not_of(spaces) - first + 1);
		}

		// A text a person typed: no control characters, and not too long
		bool validText(const std::string& text)
		{
			if (text.size() > MAX_VALUE_LENGTH)
				return false;

			return std::none_of(text.begin(), text.end(), [](char c) { return (unsigned char)c < 0x20 || c == 0x7F; });
		}

		rapidjson::Value text(rapidjson::Document::AllocatorType& a, const std::string& value)
		{
			return rapidjson::Value(value.c_str(), (rapidjson::SizeType)value.size(), a);
		}

		std::string toJson(const rapidjson::Value& value)
		{
			rapidjson::StringBuffer buffer;
			rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
			value.Accept(writer);
			return buffer.GetString();
		}

		Plan refuse(int status, const std::string& why)
		{
			Plan plan;
			plan.status = status;
			plan.error = why;
			return plan;
		}
	}

	// ------------------------------------------------------------------ Edit

	std::string Edit::value(const std::string& id) const
	{
		auto next = mNext.find(id);
		return next != mNext.end() ? next->second : before(id);
	}

	std::string Edit::before(const std::string& id) const
	{
		auto now = mNow.find(id);
		return now != mNow.end() ? now->second : "";
	}

	bool Edit::changed(const std::string& id) const
	{
		auto next = mNext.find(id);
		return next != mNext.end() && next->second != before(id);
	}

	bool Edit::anyChanged() const
	{
		return std::any_of(mNext.begin(), mNext.end(), [this](const std::pair<const std::string, std::string>& item) { return item.second != before(item.first); });
	}

	void Edit::also(Store store, const std::string& key, const std::string& value)
	{
		mExtras.push_back({ store, key, value });
	}

	// ---------------------------------------------------------------- Schema

	Group& Schema::group(const std::string& sectionId, const std::string& sectionTitle, const std::string& groupTitle)
	{
		auto section = std::find_if(sections.begin(), sections.end(), [&](const Section& s) { return s.id == sectionId; });
		if (section == sections.end())
		{
			sections.push_back({ sectionId, sectionTitle, {} });
			section = sections.end() - 1;
		}

		section->groups.push_back(Group());
		section->groups.back().title = groupTitle;
		return section->groups.back();
	}

	const Field* Schema::find(const std::string& id) const
	{
		for (const Section& section : sections)
			for (const Group& group : section.groups)
				for (const Field& field : group.fields)
					if (field.id == id)
						return &field;

		return nullptr;
	}

	// -------------------------------------------------------------- the page

	std::string describe()
	{
		const Schema schema = buildSchema();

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
		ui.AddMember("empty", text(a, _("This menu has nothing to set from here.")), a);
		doc.AddMember("ui", ui, a);

		rapidjson::Value sections(rapidjson::kArrayType);
		for (const Section& section : schema.sections)
		{
			rapidjson::Value s(rapidjson::kObjectType);
			s.AddMember("id", text(a, section.id), a);
			s.AddMember("title", text(a, section.title), a);

			rapidjson::Value groups(rapidjson::kArrayType);
			for (const Group& group : section.groups)
			{
				rapidjson::Value g(rapidjson::kObjectType);
				g.AddMember("title", text(a, group.title), a);

				rapidjson::Value fields(rapidjson::kArrayType);
				for (const Field& field : group.fields)
				{
					rapidjson::Value f(rapidjson::kObjectType);
					f.AddMember("name", text(a, field.id), a);
					f.AddMember("label", text(a, field.label), a);
					f.AddMember("help", text(a, field.help), a);

					switch (field.kind)
					{
					case Kind::Switch:
						f.AddMember("type", "switch", a);
						f.AddMember("value", readField(field) == "1", a);
						break;
					case Kind::Secret:
						f.AddMember("type", "secret", a);
						f.AddMember("set", !readField(field).empty(), a);
						break;
					default:
						f.AddMember("type", "text", a);
						f.AddMember("value", text(a, readField(field)), a);
						break;
					}

					fields.PushBack(f, a);
				}

				g.AddMember("fields", fields, a);
				groups.PushBack(g, a);
			}

			s.AddMember("groups", groups, a);
			sections.PushBack(s, a);
		}

		doc.AddMember("sections", sections, a);
		return toJson(doc);
	}

	// -------------------------------------------------------------- a request

	Plan prepare(const std::string& body)
	{
		rapidjson::Document doc;
		doc.Parse(body.c_str());
		if (doc.HasParseError() || !doc.IsObject())
			return refuse(400, "The request is not valid");

		const Schema schema = buildSchema();

		std::map<std::string, std::string> asked; // id -> text, or "1"/"0"
		std::set<std::string> cleared;

		if (doc.HasMember("changes") && doc["changes"].IsObject())
		{
			for (auto it = doc["changes"].MemberBegin(); it != doc["changes"].MemberEnd(); ++it)
			{
				// (what the frontend does not show is not there to be asked for)
				const Field* field = schema.find(it->name.GetString());
				if (field == nullptr)
					return refuse(400, "Unknown setting");

				if (field->kind == Kind::Switch)
				{
					if (!it->value.IsBool())
						return refuse(400, "The value is not valid");

					asked[field->id] = it->value.GetBool() ? "1" : "0";
					continue;
				}

				if (!it->value.IsString() || !validText(it->value.GetString()))
					return refuse(400, "The value is not valid");

				const std::string value = trim(it->value.GetString());

				// a secret left empty is not a change
				if (field->kind != Kind::Secret || !value.empty())
					asked[field->id] = value;
			}
		}

		if (doc.HasMember("clear") && doc["clear"].IsArray())
		{
			for (auto& item : doc["clear"].GetArray())
			{
				const Field* field = item.IsString() ? schema.find(item.GetString()) : nullptr;
				if (field == nullptr || field->kind != Kind::Secret)
					return refuse(400, "Unknown setting");

				cleared.insert(field->id);
				asked[field->id] = "";
			}
		}

		Plan plan;
		for (const Section& section : schema.sections)
		{
			for (const Group& group : section.groups)
			{
				const bool touched = std::any_of(group.fields.begin(), group.fields.end(), [&](const Field& f) { return asked.count(f.id) > 0; });
				if (!touched)
					continue;

				Plan::Part part;
				part.group = group;
				part.fields = group.fields;
				for (const Field& field : group.fields)
				{
					part.edit.mNow[field.id] = readField(field);
					if (asked.count(field.id) > 0)
						part.edit.mNext[field.id] = asked[field.id];
				}

				plan.parts.push_back(part);
			}
		}

		return plan;
	}

	std::string check(Plan& plan)
	{
		for (Plan::Part& part : plan.parts)
		{
			if (!part.group.check || !part.edit.anyChanged())
				continue;

			const std::string why = part.group.check(part.edit);
			if (!why.empty())
				return why;
		}

		return "";
	}

	int commit(Window* window, Plan& plan)
	{
		int count = 0;
		bool wrote = false;

		for (Plan::Part& part : plan.parts)
		{
			for (const Field& field : part.fields)
			{
				if (!part.edit.changed(field.id))
					continue;

				if (writeField(field, part.edit.value(field.id)))
				{
					count++;
					wrote = true;
				}
			}

			for (const Edit::Extra& extra : part.edit.mExtras)
			{
				if (extra.store == Store::Settings)
					wrote = Settings::getInstance()->setString(extra.key, extra.value) || wrote;
				else
					wrote = SystemConf::getInstance()->set(extra.key, extra.value) || wrote;
			}
		}

		if (wrote)
		{
			Settings::getInstance()->saveFile();
			SystemConf::getInstance()->saveSystemConf();
		}

		for (Plan::Part& part : plan.parts)
			if (part.group.applied && part.edit.anyChanged())
				part.group.applied(window, part.edit);

		return count;
	}
}
