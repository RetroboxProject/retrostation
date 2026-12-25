#include "AudioSetup.h"

#include <rapidjson/document.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace
{
	typedef rapidjson::Value Json;

	rapidjson::Document ask(const std::string& what)
	{
		std::string text;
#if !WIN32
		if (FILE* pipe = popen(("LC_NUMERIC=C pactl --format=json " + what + " 2>/dev/null").c_str(), "r"))
		{
			char part[4096];
			while (size_t size = fread(part, 1, sizeof(part), pipe))
				text.append(part, size);
			pclose(pipe);
		}
#endif
		rapidjson::Document answer;
		answer.Parse(text.c_str());
		return answer;
	}

	std::string text(const Json& object, const char* key, const std::string& otherwise = "")
	{
		auto it = object.FindMember(key);
		return it != object.MemberEnd() && it->value.IsString() ? it->value.GetString() : otherwise;
	}

	std::string property(const Json& object, const char* key)
	{
		auto it = object.FindMember("properties");
		return it != object.MemberEnd() && it->value.IsObject() ? text(it->value, key) : "";
	}

	// The server does not say which card an output is of: they have the same device
	bool isOf(const Json& output, const Json& card)
	{
		auto same = [&](const char* key) { const std::string value = property(output, key); return !value.empty() && value == property(card, key); };

		auto index = card.FindMember("index");
		return (index != card.MemberEnd() && index->value.IsUint() && property(output, "device.id") == std::to_string(index->value.GetUint())) || // PipeWire
			same("alsa.card") || same("bluez.path"); // PulseAudio
	}

	bool run(const std::string& command)
	{
		return system((command + " >/dev/null 2>&1").c_str()) == 0;
	}
}

AudioSetup AudioSetup::read()
{
	AudioSetup setup;

	const auto outputs = ask("list sinks");
	const auto info = ask("info");
	if (!outputs.IsArray() || !info.IsObject())
		return setup;

	setup.output = text(info, "default_sink_name");

	const Json* current = nullptr;
	for (const auto& output : outputs.GetArray())
	{
		const std::string name = text(output, "name");
		setup.outputs.push_back({ name, text(output, "description", name) });
		if (name == setup.output)
			current = &output;
	}

	if (current == nullptr)
		return setup;

	const auto cards = ask("list cards");
	if (!cards.IsArray())
		return setup;

	for (const auto& card : cards.GetArray())
	{
		auto list = card.FindMember("profiles");
		if (!isOf(*current, card) || list == card.MemberEnd() || !list->value.IsObject())
			continue;

		setup.card = text(card, "name");
		setup.profile = text(card, "active_profile");

		// The best ones first. Without the ones that are not plugged in, and "off": there would be no way back from it
		std::vector<std::pair<int, std::pair<std::string, std::string>>> found;
		for (const auto& entry : list->value.GetObject())
		{
			const std::string name = entry.name.GetString();
			auto available = entry.value.FindMember("available");
			if (name != setup.profile && (name == "off" || (available != entry.value.MemberEnd() && available->value.IsFalse())))
				continue;

			auto priority = entry.value.FindMember("priority");
			found.push_back({ priority != entry.value.MemberEnd() && priority->value.IsInt() ? -priority->value.GetInt() : 0, { name, text(entry.value, "description", name) } });
		}

		std::sort(found.begin(), found.end());
		for (const auto& entry : found)
			setup.profiles.push_back(entry.second);
		break;
	}

	return setup;
}

bool AudioSetup::setOutput(const std::string& name)
{
	return run("pactl set-default-sink '" + name + "'") &&
		run("pactl list short sink-inputs | while read -r id rest; do pactl move-sink-input \"$id\" '" + name + "'; done");
}

bool AudioSetup::setProfile(const std::string& name) const
{
	return run("pactl set-card-profile '" + card + "' '" + name + "'");
}
