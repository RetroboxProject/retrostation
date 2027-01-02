#include "SystemsConfig.h"

#include <pugixml.hpp>
#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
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

	// A field of a console. What the entry does not say is left as it was
	void readField(pugi::xml_node entry, const char* name, std::string& value)
	{
		if (entry.child(name))
			value = childText(entry, name);
	}

	bool isTrue(const std::string& text)
	{
		return lower(text) == "true";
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

	// The fields of a file of the user, as the ones of the catalog: the lists are words. What is of Android is under
	// `android` in an emulator, and the rest of the mappings are of the desktop
	void addFields(const YAML::Node& fields, pugi::xml_node entry)
	{
		for (const auto& field : fields)
		{
			const std::string name = field.first.Scalar();
			if (field.second.IsMap())
			{
				if (name == "android")
					addFields(field.second, entry);
				continue;
			}

			std::string text;
			if (field.second.IsScalar())
				text = field.second.Scalar();
			else if (field.second.IsSequence())
				for (const YAML::Node& value : field.second)
					if (value.IsScalar()) // (the ones of a list of something else, as the BIOS files, are not of here)
						text += (text.empty() ? "" : name == "command" ? SystemsConfig::SEPARATOR : " ") + value.Scalar();

			entry.append_child(name.c_str()).text().set(text.c_str());
		}
	}

	// A file of the user has one entry, as the ones of retrobox-core: what it says under its name
	void readYaml(const Layer& layer, const char* entryName, pugi::xml_node list)
	{
		const YAML::Node fields = YAML::Load(layer.text)[layer.name];
		if (!fields.IsMap())
			throw YAML::Exception(YAML::Mark::null_mark(), "it has to be a mapping under '" + layer.name + "'");

		pugi::xml_node entry = list.append_child(entryName);
		entry.append_child("name").text().set(layer.name.c_str());
		addFields(fields, entry);
	}

	// The list of a layer (empty, with a warning, when it cannot be read: it is not a reason to be left without the others)
	pugi::xml_node listOf(pugi::xml_document& doc, const Layer& layer, const char* entryName, std::vector<std::string>& warnings)
	{
		if (layer.name.empty())
		{
			const pugi::xml_parse_result result = doc.load_buffer(layer.text.data(), layer.text.size());
			if (!result)
				warnings.push_back(layer.path + ": " + result.description());

			return doc.document_element();
		}

		try
		{
			readYaml(layer, entryName, doc.append_child("systemList"));
		}
		catch (const YAML::Exception& error)
		{
			warnings.push_back(layer.path + ": it is left out: " + error.what());
			doc.reset();
		}

		return doc.document_element();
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
		const pugi::xml_node list = listOf(doc, layer, "emulator", warnings);

		for (pugi::xml_node entry : list.children("libretro"))
			read.libretro = childText(entry, "command");

		for (pugi::xml_node entry : list.children("apk"))
		{
			const std::string package = entry.attribute("package").as_string();
			read.apks[package] = { package, entry.attribute("name").as_string(package.c_str()), entry.attribute("abi").as_string(), trim(entry.text().as_string()) };
		}

		for (pugi::xml_node entry : list.children("emulator"))
		{
			const std::string name = childText(entry, "name");

			// (the one of RetroArch is for all its cores: it is none of them)
			if (name == "libretro")
			{
				readField(entry, "command", read.libretro);
				continue;
			}

			if (read.emulators.emplace(name, isCore(name) ? coreNamed(name) : Emulator{ name, name }).second)
				read.emulatorOrder.push_back(name);

			Emulator& emulator = read.emulators[name];
			readField(entry, "label", emulator.label);
			readField(entry, "command", emulator.command);
			readField(entry, "core", emulator.core);

			if (entry.child("deleted"))
				read.emulatorDeleted[name] = isTrue(childText(entry, "deleted"));
		}
	}

	// A console is joined by its fields: a file only has the ones that it changes
	void readConsoles(const Layer& layer, Read& read, std::vector<std::string>& warnings)
	{
		pugi::xml_document doc;
		const pugi::xml_node list = listOf(doc, layer, "system", warnings);

		// (the one of the file that applies last is the whole list)
		for (pugi::xml_node entry : list.children("types"))
			read.types = words(entry.text().as_string());

		for (pugi::xml_node entry : list.children("system"))
		{
			const std::string name = childText(entry, "name");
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
			readField(entry, "android_extension", extensions);
			if (!extensions.empty())
				console.extensions = extensionsOf(extensions);

			if (entry.child("android"))
				console.emulators = words(childText(entry, "android"));

			readField(entry, "android_default", console.defaultEmulator);

			if (entry.child("deleted"))
				read.consoleDeleted[name] = isTrue(childText(entry, "deleted"));
		}
	}
}

namespace SystemsConfig
{
	std::vector<std::string> Emulator::alternatives() const
	{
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

	void load(const std::vector<Layer>& consoleLayers, const std::vector<Layer>& emulatorLayers, Config& out)
	{
		out = Config();

		Read read;
		for (const Layer& layer : emulatorLayers)
			readEmulators(layer, read, out.warnings);
		for (const Layer& layer : consoleLayers)
			readConsoles(layer, read, out.warnings);

		// ---- the emulators: the ones that have an entry, and the cores that the consoles name ----
		for (const std::string& console : read.consoleOrder)
			for (const std::string& name : read.consoles[console].emulators)
				if (isCore(name) && read.emulators.emplace(name, coreNamed(name)).second)
					read.emulatorOrder.push_back(name);

		for (const std::string& name : read.emulatorOrder)
		{
			// (one that says nothing that starts it is of the desktop alone)
			Emulator& emulator = read.emulators[name];
			if (read.emulatorDeleted[name] || (emulator.command.empty() && emulator.core.empty()))
				continue;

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
			// (one that says nobody that plays it is of the desktop alone)
			Console& console = read.consoles[name];
			if (read.consoleDeleted[name] || console.emulators.empty())
				continue;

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
					out.warnings.push_back(name + " names the emulator " + emulator + ", which is not there (or cannot be started): it is left out");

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

	}

	namespace
	{
		using Fields = std::vector<std::pair<std::string, YAML::Node>>;

		// The text of a file with those fields in it, under `section` if there is one, over the ones that it had (the ones
		// that are not of here are left: the file can be one of Retrobox too). One without a value goes away
		std::string written(const std::string& name, const std::string& section, const Fields& fields, const std::string& before)
		{
			YAML::Node entry(YAML::NodeType::Map);
			try
			{
				const YAML::Node old = YAML::Load(before)[name];
				if (old.IsMap())
					entry = old;
			}
			catch (const YAML::Exception&) {} // (it was of no use)

			entry.remove("deleted");
			YAML::Node into = entry;
			if (!section.empty())
			{
				if (!entry[section].IsMap())
					entry[section] = YAML::Node(YAML::NodeType::Map);
				into.reset(entry[section]);
			}

			for (const auto& field : fields)
				if (field.second.IsDefined() && !field.second.IsNull())
					into[field.first] = field.second;
				else
					into.remove(field.first);

			YAML::Node file;
			file[name] = entry;
			return YAML::Dump(file) + "\n";
		}

		template<typename T>
		YAML::Node changed(const T& value, const T& base)
		{
			return value == base ? YAML::Node() : YAML::Node(value);
		}
	}

	std::string toYaml(const Console& console, const Console& base, const std::string& before)
	{
		const bool ownExtensions = before.find("android_extension:") != std::string::npos;
		return written(console.name, "", {
			{ "fullname", changed(console.fullName, base.fullName) },
			{ "manufacturer", changed(console.manufacturer, base.manufacturer) },
			{ "release", changed(console.release, base.release) },
			{ "hardware", changed(console.type, base.type) },
			{ "platform", changed(console.platform, base.platform) },
			{ "theme", changed(console.theme, base.theme) },
			{ "group", changed(console.group, base.group) },
			{ ownExtensions ? "android_extension" : "extension", changed(console.extensions, base.extensions) },
			{ "android", changed(console.emulators, base.emulators) },
			{ "android_default", changed(console.defaultEmulator, base.defaultEmulator) },
		}, before);
	}

	std::string toYaml(const Emulator& emulator, const Emulator& base, const std::string& before)
	{
		// (the shared command is not written, so that what changes in it gets to this emulator too. Its spaces are not
		// compared: a text field can change them. Without a core it is its own, whatever it says)
		const bool shared = !emulator.core.empty() && words(emulator.command) == words(emulator.sharedCommand);
		return written(emulator.name, "android", {
			{ "label", changed(emulator.label, base.label) },
			{ "core", changed(emulator.core, base.core) },
			{ "command", shared ? YAML::Node() : changed(emulator.command, base.command) },
		}, before);
	}

	std::string deleted(const std::string& name)
	{
		return written(name, "", { { "deleted", YAML::Node(true) } }, "");
	}
}
