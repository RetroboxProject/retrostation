#include "SystemsConfig.h"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <iterator>
#include <map>
#include <sstream>

namespace
{
	using SystemsConfig::Config;
	using SystemsConfig::Console;
	using SystemsConfig::Emulator;
	using SystemsConfig::Layer;

	std::string lower(std::string text)
	{
		for (char& c : text)
			c = static_cast<char>(tolower(static_cast<unsigned char>(c)));

		return text;
	}

	std::string trim(const std::string& text)
	{
		size_t from = 0;
		size_t to = text.size();

		while (from < to && isspace(static_cast<unsigned char>(text[from])))
			from++;

		while (to > from && isspace(static_cast<unsigned char>(text[to - 1])))
			to--;

		return text.substr(from, to - from);
	}

	// The text of a child ("" when it is not there)
	std::string childText(pugi::xml_node parent, const char* name)
	{
		pugi::xml_node child = parent.child(name);
		return child ? trim(child.text().as_string()) : "";
	}

	// A field of a console: an attribute, as it is written here, or a child, as in es_systems.cfg and in the data of
	// retrobox-core. What the entry does not say is left as it was
	void readField(pugi::xml_node entry, const char* name, std::string& value)
	{
		if (pugi::xml_attribute attribute = entry.attribute(name))
			value = trim(attribute.as_string());
		else if (entry.child(name))
			value = childText(entry, name);
	}

	bool yes(const std::string& text)
	{
		const std::string value = lower(trim(text));
		return value == "true" || value == "yes" || value == "1";
	}

	bool isDeleted(pugi::xml_node entry)
	{
		if (yes(entry.attribute("deleted").as_string()))
			return true;

		return yes(childText(entry, "deleted"));
	}

	// The words of a list, separated by spaces or lines
	std::vector<std::string> words(const std::string& text)
	{
		std::istringstream stream(text);
		return { std::istream_iterator<std::string>(stream), std::istream_iterator<std::string>() };
	}

	// What its games can be, with the point
	std::vector<std::string> extensionsOf(const std::string& text)
	{
		std::vector<std::string> extensions;
		for (std::string word : words(lower(text)))
		{
			if (word[0] != '.')
				word.insert(word.begin(), '.');

			if (std::find(extensions.cbegin(), extensions.cend(), word) == extensions.cend())
				extensions.push_back(word);
		}

		return extensions;
	}

	// A core of RetroArch needs no entry: its name says it all ("snes9x_libretro")
	const std::string CORE_SUFFIX = "_libretro";

	bool isCore(const std::string& name)
	{
		return name.size() > CORE_SUFFIX.size() && name.compare(name.size() - CORE_SUFFIX.size(), CORE_SUFFIX.size(), CORE_SUFFIX) == 0;
	}

	Emulator coreNamed(const std::string& name)
	{
		Emulator emulator;
		emulator.name = name;
		emulator.core = name.substr(0, name.size() - CORE_SUFFIX.size());
		emulator.label = "RetroArch (" + lower(emulator.core) + ")";
		return emulator;
	}

	bool ordered(const Layer& left, const Layer& right)
	{
		if (left.family != right.family)
			return left.family < right.family;

		// (the drop-ins are applied backwards: the one that comes first in alphabetical order applies last,
		// which is what makes it win; 00-mine.xml beats z.xml)
		return left.name > right.name;
	}

	// What is read from the files, in the order in which the entries appeared, with the ones that were taken
	// out marked (an entry that comes back in a file that applies later is back)
	struct Read
	{
		std::map<std::string, Console> consoles;
		std::vector<std::string> consoleOrder;
		std::map<std::string, bool> consoleDeleted;
		std::vector<std::string> types;

		std::string libretro; // the command of the cores of RetroArch
		std::map<std::string, SystemsConfig::Apk> apks;
		std::map<std::string, Emulator> emulators;
		std::vector<std::string> emulatorOrder;
		std::map<std::string, bool> emulatorDeleted;
	};

	bool parse(pugi::xml_document& doc, const Layer& layer, std::vector<std::string>& warnings)
	{
		const pugi::xml_parse_result result = doc.load_buffer(layer.text.data(), layer.text.size());

		if (!result)
		{
			// (a file that is half written is not a reason to be left without the entries of the others)
			warnings.push_back(layer.path + ": it cannot be read as XML at line " + std::to_string(1 + std::count(layer.text.cbegin(), layer.text.cbegin() + result.offset, '\n'))
				+ " (" + result.description() + "): it is left out");
			return false;
		}

		return true;
	}

	// The entries of a file: the ones of its list, or the one that the file is
	std::vector<pugi::xml_node> entriesOf(pugi::xml_document& doc, const char* entryName)
	{
		std::vector<pugi::xml_node> entries;

		pugi::xml_node root = doc.document_element();
		if (!root)
			return entries;

		if (strcmp(root.name(), entryName) == 0)
		{
			entries.push_back(root);
			return entries;
		}

		for (pugi::xml_node entry : root.children(entryName))
			entries.push_back(entry);

		return entries;
	}

	// The command of <libretro>, for a core
	std::string withCore(std::string command, const std::string& core)
	{
		static const std::string CORE = "%CORE%";
		for (size_t at = command.find(CORE); at != std::string::npos; at = command.find(CORE, at + core.size()))
			command.replace(at, CORE.size(), core);

		return command;
	}

	void readEmulators(const Layer& layer, Read& read, std::vector<std::string>& warnings)
	{
		pugi::xml_document doc;
		if (!parse(doc, layer, warnings))
			return;

		for (pugi::xml_node entry : entriesOf(doc, "libretro"))
			read.libretro = childText(entry, "command");

		for (pugi::xml_node entry : entriesOf(doc, "apk"))
		{
			const std::string package = entry.attribute("package").as_string();
			read.apks[package] = { package, entry.attribute("name").as_string(package.c_str()), entry.attribute("abi").as_string(), trim(entry.text().as_string()) };
		}

		for (pugi::xml_node entry : entriesOf(doc, "emulator"))
		{
			const std::string name = childText(entry, "name");
			if (name.empty())
			{
				warnings.push_back(layer.path + ": an emulator without a name: it is left out");
				continue;
			}

			if (isDeleted(entry))
			{
				read.emulatorDeleted[name] = true;
				continue;
			}

			Emulator emulator;
			emulator.name = name;
			emulator.label = childText(entry, "label");
			emulator.command = childText(entry, "command");
			emulator.core = childText(entry, "core");

			if (emulator.label.empty())
				emulator.label = name;

			// (what starts it is the command, not a package and an activity: an entry without one is of no use)
			if (emulator.command.empty() && emulator.core.empty())
			{
				warnings.push_back(layer.path + ": the emulator " + name + " has no <command> or <core>: it is left out");
				continue;
			}

			if (read.emulators.find(name) == read.emulators.end())
				read.emulatorOrder.push_back(name);

			read.emulators[name] = emulator;
			read.emulatorDeleted[name] = false;
		}
	}

	// A console is joined by its fields: a file only has the ones that it changes
	void readConsoles(const Layer& layer, Read& read, std::vector<std::string>& warnings)
	{
		pugi::xml_document doc;
		if (!parse(doc, layer, warnings))
			return;

		// (the one of the file that applies last is the whole list)
		for (pugi::xml_node entry : entriesOf(doc, "types"))
			read.types = words(entry.text().as_string());

		for (pugi::xml_node entry : entriesOf(doc, "system"))
		{
			std::string name;
			readField(entry, "name", name);
			if (name.empty())
			{
				warnings.push_back(layer.path + ": a console without a name: it is left out");
				continue;
			}

			if (isDeleted(entry))
			{
				read.consoleDeleted[name] = true;
				continue;
			}

			if (read.consoles.find(name) == read.consoles.end())
				read.consoleOrder.push_back(name);

			Console& console = read.consoles[name];
			console.name = name;
			readField(entry, "fullname", console.fullName);
			readField(entry, "manufacturer", console.manufacturer);
			readField(entry, "hardware", console.type);
			readField(entry, "platform", console.platform);
			readField(entry, "theme", console.theme);
			readField(entry, "group", console.group);

			std::string release = std::to_string(console.release);
			readField(entry, "release", release);
			console.release = atoi(release.c_str());

			std::string extensions;
			readField(entry, "extension", extensions);
			if (!extensions.empty())
				console.extensions = extensionsOf(extensions);

			// (the ones of retrobox-core are the emulators of the desktop)
			if (layer.family == SystemsConfig::BASE)
				continue;

			std::string emulators;
			readField(entry, "emulators", emulators);
			if (!emulators.empty())
				console.emulators = words(emulators);

			readField(entry, "default", console.defaultEmulator);

			read.consoleDeleted[name] = false; // (and it is one of the ones to detect)
		}
	}
}

namespace SystemsConfig
{
	std::vector<std::string> Emulator::alternatives() const
	{
		static const std::string SEPARATOR = ";;";
		const std::string text = core.empty() ? command : withCore(command, core);

		std::vector<std::string> found;
		for (size_t from = 0, to = 0; to != std::string::npos; from = to + SEPARATOR.size())
		{
			to = text.find(SEPARATOR, from);
			const std::string one = trim(text.substr(from, to == std::string::npos ? to : to - from));
			if (!one.empty())
				found.push_back(one);
		}

		return found;
	}

	const Console* Config::findConsole(const std::string& name) const
	{
		for (const Console& console : consoles)
			if (console.name == name)
				return &console;

		return nullptr;
	}

	const Emulator* Config::findEmulator(const std::string& name) const
	{
		for (const Emulator& emulator : emulators)
			if (emulator.name == name)
				return &emulator;

		return nullptr;
	}

	bool Config::supports(const std::string& name) const
	{
		const Emulator* emulator = findEmulator(name);
		return emulator != nullptr && !emulator->command.empty();
	}

	bool load(const std::vector<Layer>& consoleLayers, const std::vector<Layer>& emulatorLayers, Config& out, std::string& error)
	{
		out = Config();
		error.clear();

		std::vector<Layer> emulatorSorted = emulatorLayers;
		std::vector<Layer> consoleSorted = consoleLayers;
		std::stable_sort(emulatorSorted.begin(), emulatorSorted.end(), ordered);
		std::stable_sort(consoleSorted.begin(), consoleSorted.end(), ordered);

		Read read;
		for (const Layer& layer : emulatorSorted)
			readEmulators(layer, read, out.warnings);
		for (const Layer& layer : consoleSorted)
			readConsoles(layer, read, out.warnings);

		// ---- the emulators: the ones that have an entry, and the cores that the consoles name ----
		for (const std::string& console : read.consoleOrder)
			for (const std::string& name : read.consoles[console].emulators)
				if (isCore(name) && read.emulators.emplace(name, coreNamed(name)).second)
					read.emulatorOrder.push_back(name);

		for (const std::string& name : read.emulatorOrder)
		{
			if (read.emulatorDeleted[name])
				continue;

			Emulator& emulator = read.emulators[name];
			if (!emulator.core.empty())
			{
				emulator.sharedCommand = read.libretro;
				if (emulator.command.empty()) // (a command of its own goes before the shared one)
					emulator.command = read.libretro;
			}

			out.emulators.push_back(emulator);
		}

		// (by what is shown, which is the name when there is no label)
		std::stable_sort(out.emulators.begin(), out.emulators.end(), [](const Emulator& left, const Emulator& right)
		{
			const std::string a = lower(left.label), b = lower(right.label);
			return a == b ? left.name < right.name : a < b;
		});

		out.apks = read.apks;

		// ---- the consoles ----
		out.types = read.types;

		for (const std::string& name : read.consoleOrder)
		{
			// (one that only retrobox-core has is not for Android)
			const auto deleted = read.consoleDeleted.find(name);
			if (deleted == read.consoleDeleted.cend() || deleted->second)
				continue;

			Console& console = read.consoles[name];
			console.type = lower(console.type);
			for (std::string* text : { &console.fullName, &console.platform, &console.theme })
				if (text->empty())
					*text = name;

			if (console.extensions.empty())
				out.warnings.push_back(name + " has no extension: the games of its folder are not found");

			std::vector<std::string> offered;
			for (const std::string& emulator : console.emulators)
				if (out.supports(emulator))
					offered.push_back(emulator);
				else
					out.warnings.push_back(name + " names the emulator " + emulator + ", which is not in emulators.xml (or cannot be started): it is left out");

			if (offered.empty())
			{
				out.warnings.push_back(name + " has no emulator that can be started here: it is left out");
				continue;
			}

			// (the first one that the file says, when it does not say which one is the default)
			if (std::find(offered.cbegin(), offered.cend(), console.defaultEmulator) == offered.cend())
				console.defaultEmulator = offered.front();

			// (they are offered in the order of the emulators)
			console.emulators.clear();
			for (const Emulator& emulator : out.emulators)
				if (std::find(offered.cbegin(), offered.cend(), emulator.name) != offered.cend())
					console.emulators.push_back(emulator.name);

			out.consoles.push_back(console);
		}

		out.warnings.shrink_to_fit();
		return true;
	}

	namespace
	{
		// The entry, as it is written in a drop-in (one entry in a file of its own: the one that the screen
		// of the consoles and of the emulators saves)
		std::string saved(pugi::xml_document& doc)
		{
			std::ostringstream text;
			doc.save(text, "\t");
			return text.str() + "\n";
		}

		void set(pugi::xml_node parent, const char* name, const std::string& value)
		{
			if (!value.empty())
				parent.append_child(name).text().set(value.c_str());
		}
	}

	std::string toXml(const Console& console, const Console& base)
	{
		auto joined = [](const std::vector<std::string>& values)
		{
			std::string text;
			for (const std::string& value : values)
				text += (text.empty() ? "" : " ") + value;

			return text;
		};

		pugi::xml_document doc;
		pugi::xml_node entry = doc.append_child("system");
		entry.append_attribute("name").set_value(console.name.c_str());

		auto field = [&](const char* name, const std::string& value, const std::string& before)
		{
			if (value != before)
				entry.append_attribute(name).set_value(value.c_str());
		};

		field("fullname", console.fullName, base.fullName);
		field("manufacturer", console.manufacturer, base.manufacturer);
		field("release", std::to_string(console.release), std::to_string(base.release));
		field("hardware", console.type, base.type);
		field("platform", console.platform, base.platform);
		field("theme", console.theme, base.theme);
		field("group", console.group, base.group);
		field("extension", joined(console.extensions), joined(base.extensions));
		field("emulators", joined(console.emulators), joined(base.emulators));
		field("default", console.defaultEmulator, base.defaultEmulator);

		return saved(doc);
	}

	std::string toXml(const Emulator& emulator)
	{
		pugi::xml_document doc;

		pugi::xml_node entry = doc.append_child("emulator");
		set(entry, "name", emulator.name);
		set(entry, "label", emulator.label);
		set(entry, "core", emulator.core);
		// (the shared one is not written, so that what changes in it gets to this emulator too. Its lines are not
		// compared: a text field can join them. Without a core it is its own, whatever it says)
		if (emulator.core.empty() || words(emulator.command) != words(emulator.sharedCommand))
			set(entry, "command", emulator.command);

		return saved(doc);
	}

	std::string deleted(const std::string& name, bool console)
	{
		pugi::xml_document doc;

		pugi::xml_node entry = doc.append_child(console ? "system" : "emulator");
		set(entry, "name", name);
		set(entry, "deleted", "true");

		return saved(doc);
	}

	std::string version(const Config& config)
	{
		// FNV-1a over everything that changes what es_systems.cfg says: the files are read at the start,
		// and a change in one of them has to make it be made again
		unsigned long long hash = 1469598103934665603ULL;

		auto add = [&hash](const std::string& text)
		{
			for (unsigned char c : text)
			{
				hash ^= c;
				hash *= 1099511628211ULL;
			}

			hash ^= 0x1F;
			hash *= 1099511628211ULL;
		};

		for (const Console& console : config.consoles)
		{
			add(console.name); add(console.fullName); add(console.manufacturer); add(console.type);
			add(console.platform); add(console.theme); add(console.group); add(std::to_string(console.release));
			add(console.preferred());

			for (const std::string& extension : console.extensions)
				add(extension);

			for (const std::string& emulator : console.emulators)
				add(emulator);
		}

		for (const Emulator& emulator : config.emulators)
		{
			add(emulator.name); add(emulator.label); add(emulator.core); add(emulator.command);
		}

		char text[17] = {};
		snprintf(text, sizeof(text), "%016llx", hash);
		return std::string(text);
	}
}
