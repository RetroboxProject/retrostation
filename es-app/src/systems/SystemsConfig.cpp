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

	// The first of these children that is there (the files of the desktop call some of them another way)
	std::string childText(pugi::xml_node parent, const char* first, const char* second)
	{
		const std::string found = childText(parent, first);
		return found.empty() ? childText(parent, second) : found;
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

	// What its games can be: one line, one per line, or separated by commas, with the point
	std::vector<std::string> extensionsOf(pugi::xml_node entry)
	{
		std::vector<std::string> extensions;

		for (pugi::xml_node node : entry.children("extension"))
		{
			std::string text = node.text().as_string();
			std::replace(text.begin(), text.end(), ',', ' ');

			std::istringstream words(text);
			std::string word;
			while (words >> word)
			{
				word = lower(trim(word));
				if (word.empty() || word == ".")
					continue;

				if (word[0] != '.')
					word.insert(word.begin(), '.');

				if (std::find(extensions.cbegin(), extensions.cend(), word) == extensions.cend())
					extensions.push_back(word);
			}
		}

		return extensions;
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

	void readConsoles(const Layer& layer, Read& read, const Config& known, std::vector<std::string>& warnings)
	{
		pugi::xml_document doc;
		if (!parse(doc, layer, warnings))
			return;

		// (the one of the file that applies last is the whole list)
		for (pugi::xml_node entry : entriesOf(doc, "types"))
		{
			std::istringstream text(entry.text().as_string());
			read.types.assign(std::istream_iterator<std::string>(text), std::istream_iterator<std::string>());
		}

		for (pugi::xml_node entry : entriesOf(doc, "system"))
		{
			const std::string name = childText(entry, "name");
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

			Console console;
			console.name = name;
			console.fullName = childText(entry, "fullname");
			console.manufacturer = childText(entry, "manufacturer");
			console.type = lower(childText(entry, "type", "hardware"));
			console.platform = childText(entry, "platform");
			console.theme = childText(entry, "theme");
			console.group = childText(entry, "group");
			console.extensions = extensionsOf(entry);

			const std::string release = childText(entry, "release");
			console.release = release.empty() ? 0 : atoi(release.c_str());

			if (console.fullName.empty())
				console.fullName = name;

			if (console.platform.empty())
				console.platform = name;

			if (console.theme.empty())
				console.theme = name;

			// ("portable" is how the systems have always called the handhelds: handheld is accepted too)
			if (console.type == "handheld")
				console.type = "portable";

			// the emulators that play it: <emulators><emulator name="x" default="true"/></emulators>
			pugi::xml_node list = entry.child("emulators");
			if (!list)
				list = entry;

			for (pugi::xml_node node : list.children("emulator"))
			{
				std::string emulator = trim(node.attribute("name").as_string());
				if (emulator.empty())
					emulator = trim(node.text().as_string());

				if (emulator.empty())
					continue;

				if (!known.supports(emulator))
				{
					warnings.push_back(layer.path + ": " + name + " names the emulator " + emulator
						+ ", which is not in emulators.xml (or cannot be started): it is left out");
					continue;
				}

				if (std::find(console.emulators.cbegin(), console.emulators.cend(), emulator) != console.emulators.cend())
					continue;

				console.emulators.push_back(emulator);

				if (yes(node.attribute("default").as_string()) || yes(childText(node, "default")))
					console.defaultEmulator = emulator;
			}

			// (a console can also say which one is the default apart: <default>x_libretro</default>)
			const std::string wanted = childText(entry, "default");
			if (!wanted.empty() && std::find(console.emulators.cbegin(), console.emulators.cend(), wanted) != console.emulators.cend())
				console.defaultEmulator = wanted;

			if (!console.defaultEmulator.empty() && std::find(console.emulators.cbegin(), console.emulators.cend(), console.defaultEmulator) == console.emulators.cend())
				console.defaultEmulator.clear();

			if (console.emulators.empty())
			{
				warnings.push_back(layer.path + ": " + name + " has no emulator that can be started here: it is left out");
				continue;
			}

			if (console.extensions.empty())
				warnings.push_back(layer.path + ": " + name + " has no <extension>: the games of its folder are not found");

			if (read.consoles.find(name) == read.consoles.end())
				read.consoleOrder.push_back(name);

			read.consoles[name] = console;
			read.consoleDeleted[name] = false;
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

		// ---- the emulators, first: the consoles name them ----
		for (const Layer& layer : emulatorSorted)
			readEmulators(layer, read, out.warnings);

		Config known;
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

			known.emulators.push_back(emulator);
		}

		// (by what is shown, which is the name when there is no label)
		std::stable_sort(known.emulators.begin(), known.emulators.end(), [](const Emulator& left, const Emulator& right)
		{
			const std::string a = lower(left.label), b = lower(right.label);
			return a == b ? left.name < right.name : a < b;
		});

		out.emulators = known.emulators;

		out.apks = read.apks;

		// ---- the consoles ----
		for (const Layer& layer : consoleSorted)
			readConsoles(layer, read, known, out.warnings);

		out.types = read.types;

		for (const std::string& name : read.consoleOrder)
		{
			if (read.consoleDeleted[name])
				continue;

		{
			Console& console = read.consoles[name];

			// (the one that is used when none was marked is the first that the file says: it is kept)
			if (console.defaultEmulator.empty())
				console.defaultEmulator = console.emulators.front();

			// (what a console offers goes in the same order as the emulators)
			std::vector<std::string> sorted;
			for (const Emulator& emulator : out.emulators)
				if (std::find(console.emulators.cbegin(), console.emulators.cend(), emulator.name) != console.emulators.cend())
					sorted.push_back(emulator.name);

			console.emulators = sorted;
			out.consoles.push_back(console);
		}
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

		std::vector<std::string> words(const std::string& text)
		{
			std::istringstream stream(text);
			return { std::istream_iterator<std::string>(stream), std::istream_iterator<std::string>() };
		}

		void set(pugi::xml_node parent, const char* name, const std::string& value)
		{
			if (!value.empty())
				parent.append_child(name).text().set(value.c_str());
		}
	}

	std::string toXml(const Console& console)
	{
		pugi::xml_document doc;

		pugi::xml_node entry = doc.append_child("system");
		set(entry, "name", console.name);
		set(entry, "fullname", console.fullName);
		set(entry, "manufacturer", console.manufacturer);
		if (console.release > 0)
			set(entry, "release", std::to_string(console.release));
		set(entry, "type", console.type);
		set(entry, "platform", console.platform);
		set(entry, "theme", console.theme);
		set(entry, "group", console.group);

		std::string extensions;
		for (const std::string& extension : console.extensions)
			extensions += (extensions.empty() ? "" : " ") + extension;
		set(entry, "extension", extensions);

		pugi::xml_node emulators = entry.append_child("emulators");
		for (const std::string& name : console.emulators)
		{
			pugi::xml_node emulator = emulators.append_child("emulator");
			emulator.append_attribute("name").set_value(name.c_str());

			if (name == console.preferred())
				emulator.append_attribute("default").set_value("true");
		}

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
