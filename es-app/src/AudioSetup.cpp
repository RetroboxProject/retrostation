#include "AudioSetup.h"

#include "utils/StringUtil.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace
{
	// Something of the server, as pactl lists it: "Card #49", then its fields with a tab before them, and with two the lines of
	// the fields that have several
	struct Item
	{
		std::string kind; // "Card"
		std::string index; // "49"
		std::map<std::string, std::string> fields;
		std::map<std::string, std::vector<std::string>> lists;

		std::string field(const std::string& name) const
		{
			const auto it = fields.find(name);
			return it != fields.cend() ? it->second : "";
		}

		const std::vector<std::string>& list(const std::string& name) const
		{
			static const std::vector<std::string> none;
			const auto it = lists.find(name);
			return it != lists.cend() ? it->second : none;
		}

		// (key = "value")
		std::string property(const std::string& key) const
		{
			for (const std::string& line : list("Properties"))
				if (Utils::String::startsWith(line, key + " = \""))
					return line.substr(key.size() + 4, line.size() - key.size() - 5);
			return "";
		}
	};

	// (not in JSON: it says "(null)" for every name with a letter that is not ASCII, and this has them all in UTF-8)
	std::vector<Item> ask()
	{
		std::vector<Item> items(1); // (the first one is what the server says of itself)
#if !WIN32
		std::string text;
		if (FILE* pipe = popen("export LC_ALL=C.UTF-8; { pactl info && pactl list sinks && pactl list sources && pactl list cards; } 2>/dev/null", "r"))
		{
			char part[4096];
			while (size_t size = fread(part, 1, sizeof(part), pipe))
				text.append(part, size);
			pclose(pipe);
		}

		std::string field;
		for (const std::string& line : Utils::String::split(text, '\n', true))
		{
			const size_t depth = line.find_first_not_of('\t');
			if (depth == std::string::npos)
				continue;

			if (depth >= 2)
			{
				items.back().lists[field].push_back(line.substr(depth));
				continue;
			}

			const size_t number = line.find(" #");
			if (depth == 0 && number != std::string::npos && line.find(':') == std::string::npos)
			{
				items.emplace_back();
				items.back().kind = line.substr(0, number);
				items.back().index = line.substr(number + 2);
				continue;
			}

			const size_t colon = line.find(':');
			field = line.substr(depth, colon - depth);
			if (colon != std::string::npos)
				items.back().fields[field] = Utils::String::trim(line.substr(colon + 1));
		}
#endif
		return items;
	}

	// The server does not say which card an output is of: they have the same device
	bool isOf(const Item& output, const Item& card)
	{
		auto same = [&](const char* key) { const std::string value = output.property(key); return !value.empty() && value == card.property(key); };

		return output.property("device.id") == card.index || // PipeWire
			same("alsa.card") || same("bluez.path"); // PulseAudio
	}

	bool run(const std::string& command)
	{
		return system((command + " >/dev/null 2>&1").c_str()) == 0;
	}

	// The best ones first. Without the ones that are not plugged in, and "off": there would be no way back from it
	//
	//   output:analog-stereo: Analog Stereo Output (sinks: 1, sources: 0, priority: 6500, available: yes)
	AudioSetup::Choices profilesOf(const Item& card, const std::string& active)
	{
		std::vector<std::pair<int, std::pair<std::string, std::string>>> found;
		for (const std::string& line : card.list("Profiles"))
		{
			const size_t colon = line.find(": "), details = line.rfind(" (");
			if (colon == std::string::npos || details == std::string::npos || details < colon + 2)
				continue;

			const std::string name = line.substr(0, colon), more = line.substr(details);
			if (name != active && (name == "off" || more.find("available: no)") != std::string::npos))
				continue;

			const size_t priority = more.find("priority: ");
			found.push_back({ priority != std::string::npos ? -atoi(more.c_str() + priority + 10) : 0, { name, line.substr(colon + 2, details - colon - 2) } });
		}
		std::sort(found.begin(), found.end());

		AudioSetup::Choices profiles;
		for (const auto& entry : found)
			profiles.push_back(entry.second);
		return profiles;
	}
}

AudioSetup AudioSetup::read()
{
	const std::vector<Item> items = ask();

	AudioSetup setup;
	setup.output = items.front().field("Default Sink");
	setup.input = items.front().field("Default Source");

	const Item* current = nullptr;
	for (const Item& item : items)
	{
		const std::pair<std::string, std::string> choice(item.field("Name"), item.field("Description"));
		if (item.kind == "Sink")
		{
			setup.outputs.push_back(choice);
			if (choice.first == setup.output)
				current = &item;
		}
		else if (item.kind == "Source" && item.field("Monitor of Sink") == "n/a") // (the others are what sounds in an output)
		{
			setup.inputs.push_back(choice);
			if (choice.first == setup.input) // front-left: 65536 / 100% / 0.00 dB, ...
			{
				const std::string volume = item.field("Volume");
				const size_t slash = volume.find('/');
				setup.inputVolume = item.field("Mute") != "yes" && slash != std::string::npos ? atoi(volume.c_str() + slash + 1) : 0;
			}
		}
		else if (item.kind == "Card" && current != nullptr && setup.card.empty() && isOf(*current, item))
		{
			setup.card = item.field("Name");
			setup.profile = item.field("Active Profile");
			setup.profiles = profilesOf(item, setup.profile);
		}
	}
	return setup;
}

bool AudioSetup::canRecord() const
{
	return !inputs.empty() || std::any_of(profiles.cbegin(), profiles.cend(),
		[](const std::pair<std::string, std::string>& choice) { return choice.first.find("input:") != std::string::npos; });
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

bool AudioSetup::setInput(const std::string& name)
{
	return run("pactl set-default-source '" + name + "'") &&
		run("pactl list short source-outputs | while read -r id rest; do pactl move-source-output \"$id\" '" + name + "'; done");
}

bool AudioSetup::setInputVolume(const std::string& name, int percent)
{
	return run("pactl set-source-mute '" + name + "' 0; pactl set-source-volume '" + name + "' " + std::to_string(percent) + "%");
}
