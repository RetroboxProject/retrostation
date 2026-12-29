#include "SystemsConfig.h"

#include "Yaml.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace
{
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

	// The first one of these keys that the tree has (they are the names of the files of Batocera and the
	// ones of the configuration, both are read)
	const Yaml::Node* first(const Yaml::Node& node, std::initializer_list<const char*> keys)
	{
		for (const char* key : keys)
		{
			const Yaml::Node* found = node.get(key);
			if (found != nullptr && !found->isNull())
				return found;
		}

		return nullptr;
	}

	std::string textOf(const Yaml::Node& node, std::initializer_list<const char*> keys)
	{
		const Yaml::Node* found = first(node, keys);
		return found == nullptr ? "" : trim(found->asString());
	}

	// The extensions of the games, with the point and in lower case (".zip .7z" or one per line)
	std::vector<std::string> extensionsOf(const Yaml::Node& node)
	{
		std::vector<std::string> extensions;

		const Yaml::Node* found = first(node, { "extensions", "extension" });
		if (found == nullptr)
			return extensions;

		for (std::string extension : found->asList())
		{
			extension = lower(trim(extension));
			if (extension.empty())
				continue;

			if (extension[0] != '.')
				extension = "." + extension;

			if (std::find(extensions.cbegin(), extensions.cend(), extension) == extensions.cend())
				extensions.push_back(extension);
		}

		return extensions;
	}

	std::string problemOf(const SystemsConfig::Layer& layer, int line, const std::string& problem)
	{
		return layer.path + (line > 0 ? (":" + std::to_string(line)) : "") + ": " + problem;
	}

	// ---- the trees, as the files write them ----

	// The nodes of the top level of every layer, applied in the order of the layers: the tree of the last
	// layer that writes one is the one that counts, and a tree written as null is taken out
	struct Trees
	{
		std::vector<std::string> order;
		std::map<std::string, Yaml::Node> trees;
		std::map<std::string, std::string> origin;

		void apply(const SystemsConfig::Layer& layer, const Yaml::Node& root)
		{
			if (!root.isMapping())
				return;

			for (const auto& entry : root.entries)
			{
				const Yaml::Node& tree = entry.second;

				if (tree.isNull())
				{
					if (trees.erase(entry.first) > 0)
					{
						order.erase(std::remove(order.begin(), order.end(), entry.first), order.end());
						origin.erase(entry.first);
					}

					continue;
				}

				if (!tree.isMapping())
					continue; // (version: 1 and the like)

				if (trees.find(entry.first) == trees.end())
					order.push_back(entry.first);

				trees[entry.first] = tree;
				origin[entry.first] = layer.path;
			}
		}
	};

	bool ordered(const SystemsConfig::Layer& left, const SystemsConfig::Layer& right)
	{
		if (left.family != right.family)
			return left.family < right.family;

		if (left.dropIn != right.dropIn)
			return !left.dropIn; // the base file first, its drop-ins over it

		// (the drop-ins are applied backwards: the one that comes first in alphabetical order applies last, which
		// is what makes it win; 00-mine.yml beats z.yml)
		return left.name > right.name;
	}

	bool gather(const std::vector<SystemsConfig::Layer>& layers, Trees& trees, std::vector<std::string>& warnings)
	{
		std::vector<SystemsConfig::Layer> sorted = layers;
		std::stable_sort(sorted.begin(), sorted.end(), ordered);

		for (const SystemsConfig::Layer& layer : sorted)
		{
			Yaml::Node root;
			std::string readError;
			// (a file that cannot be read is left out, with the reason: one that is half written is not a reason
			// to be left without the consoles of the others)
			if (!Yaml::parse(layer.text, root, readError))
			{
				warnings.push_back(problemOf(layer, 0, readError) + ": it is left out");
				continue;
			}

			if (!root.isMapping() && !root.isNull())
			{
				warnings.push_back(problemOf(layer, root.line, "it is not a list of consoles (or of emulators)") + ": it is left out");
				continue;
			}

			trees.apply(layer, root);
		}

		return true;
	}
}

namespace SystemsConfig
{
	const EmulatorChoice* Console::find(const std::string& emulator) const
	{
		for (const EmulatorChoice& choice : emulators)
			if (choice.emulator == emulator)
				return &choice;

		return nullptr;
	}

	const EmulatorChoice* Console::preferred() const
	{
		for (const EmulatorChoice& choice : emulators)
			if (choice.isDefault)
				return &choice;

		return emulators.empty() ? nullptr : &emulators.front();
	}

	std::string Emulator::coreFile(const std::string& core, const std::string& type) const
	{
		// (the one of the type of system first, then the one that is for any of them)
		std::string found;

		for (size_t i = 0; i < renameCores.size(); i++)
		{
			if (renameCores[i] != core)
				continue;

			if (!renameTypes[i].empty() && renameTypes[i] == type)
				return renameFiles[i];

			if (renameTypes[i].empty() && found.empty())
				found = renameFiles[i];
		}

		return found.empty() ? core : found;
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

	const Emulator* Config::resolve(const std::string& name) const
	{
		const Emulator* emulator = findEmulator(name);

		// (an alias of an alias is followed too, but a circle of them ends)
		for (int step = 0; emulator != nullptr && !emulator->aliasOf.empty() && step < 8; step++)
			emulator = findEmulator(emulator->aliasOf);

		return emulator;
	}

	bool Config::supports(const std::string& name) const
	{
		const Emulator* emulator = resolve(name);
		return emulator != nullptr && !emulator->launches.empty();
	}

	namespace
	{
		void readRenames(const Yaml::Node& node, Emulator& emulator)
		{
			if (const Yaml::Node* rename = node.get("rename"))
			{
				if (rename->isMapping())
				{
					for (const auto& entry : rename->entries)
					{
						if (!entry.second.isScalar())
							continue;

						emulator.renameCores.push_back(entry.first);
						emulator.renameTypes.push_back("");
						emulator.renameFiles.push_back(trim(entry.second.asString()));
					}
				}
			}

			// (one core whose build has another name depending on what the system is: mame is two on Android,
			// the arcade one and the one of the consoles and computers)
			if (const Yaml::Node* byType = node.get("rename_by_type"))
			{
				if (byType->isMapping())
				{
					for (const auto& core : byType->entries)
					{
						if (!core.second.isMapping())
							continue;

						for (const auto& type : core.second.entries)
							if (type.second.isScalar())
							{
								emulator.renameCores.push_back(core.first);
								emulator.renameTypes.push_back(type.first == "default" ? "" : type.first);
								emulator.renameFiles.push_back(trim(type.second.asString()));
							}
					}
				}
			}
		}

		bool readLaunch(const Yaml::Node& node, const std::string& emulator, Launch& launch, std::string& problem)
		{
			launch.package = textOf(node, { "package", "app" });
			launch.activity = textOf(node, { "activity", "class" });

			if (launch.package.empty())
			{
				problem = "a launch of " + emulator + " has no package";
				return false;
			}

			if (launch.activity.empty())
			{
				problem = "a launch of " + emulator + " has no activity (the package is not enough to start it)";
				return false;
			}

			launch.action = textOf(node, { "action" });
			launch.data = textOf(node, { "data", "uri" });
			launch.game = lower(textOf(node, { "game" }));

			if (const Yaml::Node* categories = first(node, { "categories", "category" }))
				launch.categories = categories->asList();

			if (const Yaml::Node* flags = node.get("flags"))
				launch.flags = flags->asList();

			if (const Yaml::Node* extras = node.get("extras"))
			{
				if (extras->isMapping())
				{
					for (const auto& entry : extras->entries)
					{
						Extra extra;
						extra.key = entry.first;

						if (entry.second.isMapping())
						{
							const std::string type = lower(textOf(entry.second, { "type" }));
							extra.value = textOf(entry.second, { "value" });
							extra.kind = (type == "string_array" || type == "text_array") ? Extra::Kind::TextArray :
								(type == "boolean" || type == "bool" || type == "flag") ? Extra::Kind::Boolean : Extra::Kind::Text;
						}
						else if (entry.second.isScalar() && (lower(entry.second.asString()) == "true" || lower(entry.second.asString()) == "false"))
						{
							extra.kind = Extra::Kind::Boolean;
							extra.value = lower(entry.second.asString());
						}
						else
							extra.value = entry.second.asString();

						launch.extras.push_back(extra);
					}
				}
			}

			return true;
		}
	}

	bool load(const std::vector<Layer>& consoleLayers, const std::vector<Layer>& emulatorLayers, Config& out, std::string& error)
	{
		out = Config();

		Trees consoles, emulators;
		gather(emulatorLayers, emulators, out.warnings);
		gather(consoleLayers, consoles, out.warnings);

		error.clear();

		// ---- the emulators ----
		for (const std::string& name : emulators.order)
		{
			const Yaml::Node& tree = emulators.trees[name];
			const std::string& file = emulators.origin[name];

			Emulator emulator;
			emulator.name = name;
			emulator.label = textOf(tree, { "label", "name" });
			emulator.aliasOf = textOf(tree, { "alias_of", "alias" });
			emulator.aliasCore = textOf(tree, { "core" });

			readRenames(tree, emulator);

			if (const Yaml::Node* behind = tree.get("behind"))
				if (const Yaml::Node* extras = behind->get("drop_extras"))
					emulator.behindExtras = extras->asList();

			if (!emulator.aliasOf.empty())
			{
				emulator.launches.clear(); // (it is started as the emulator it is an alias of)
			}
			else if (const Yaml::Node* launches = tree.get("launches"))
			{
				if (launches->isSequence())
				{
					for (const Yaml::Node& node : launches->items)
					{
						Launch launch;
						std::string problem;
						if (!readLaunch(node, name, launch, problem))
						{
							out.warnings.push_back(file + ": " + problem);
							continue;
						}

						emulator.launches.push_back(launch);
					}
				}
			}

			if (emulator.launches.empty() && emulator.aliasOf.empty())
			{
				out.warnings.push_back(file + ": the emulator " + name + " has no launches: it is left out");
				continue;
			}

			if (emulator.label.empty())
				emulator.label = name;

			out.emulators.push_back(emulator);
		}

		// (the aliases of an emulator that is not there are not there either)
		for (size_t i = 0; i < out.emulators.size();)
		{
			const Emulator& emulator = out.emulators[i];
			if (!emulator.aliasOf.empty() && out.resolve(emulator.name) == nullptr)
			{
				out.warnings.push_back(emulators.origin[emulator.name] + ": the emulator " + emulator.name + " is an alias of " + emulator.aliasOf + ", which does not exist: it is left out");
				out.emulators.erase(out.emulators.begin() + i);
				continue;
			}

			i++;
		}

		// ---- the consoles ----
		for (const std::string& name : consoles.order)
		{
			const Yaml::Node& tree = consoles.trees[name];
			const std::string& file = consoles.origin[name];

			Console console;
			console.name = name;
			console.fullName = textOf(tree, { "name", "fullname" });
			console.manufacturer = textOf(tree, { "manufacturer" });
			console.type = lower(textOf(tree, { "type", "hardware" }));
			console.platform = textOf(tree, { "platform" });
			console.theme = textOf(tree, { "theme" });
			console.group = textOf(tree, { "group" });
			const Yaml::Node* release = first(tree, { "release", "year" });
			if (release != nullptr)
				console.release = static_cast<int>(release->asInt(0));
			console.extensions = extensionsOf(tree);

			if (console.fullName.empty())
				console.fullName = name;

			if (console.platform.empty())
				console.platform = name;

			if (console.theme.empty())
				console.theme = name;

			// ("portable" is how the systems have always called the handhelds: handheld is accepted too)
			if (console.type == "handheld")
				console.type = "portable";

			const std::string wanted = textOf(tree, { "default" });

			if (const Yaml::Node* list = tree.get("emulators"))
			{
				if (list->isMapping())
				{
					for (const auto& entry : list->entries)
					{
						EmulatorChoice choice;
						choice.emulator = entry.first;

						if (entry.second.isMapping())
						{
							choice.defaultCore = textOf(entry.second, { "default", "core" });

							if (const Yaml::Node* cores = entry.second.get("cores"))
								choice.cores = cores->asList();
							else if (!choice.defaultCore.empty())
								choice.cores.push_back(choice.defaultCore);
						}

						// (a core listed only as the default is still one of its cores)
						if (!choice.defaultCore.empty() && std::find(choice.cores.cbegin(), choice.cores.cend(), choice.defaultCore) == choice.cores.cend())
							choice.cores.insert(choice.cores.begin(), choice.defaultCore);

						if (choice.cores.empty())
							choice.defaultCore.clear();
						else if (choice.defaultCore.empty())
							choice.defaultCore = choice.cores.front();

						if (!out.supports(choice.emulator))
						{
							out.warnings.push_back(file + ": " + name + " names the emulator " + choice.emulator + ", which is not in emulators.yml (or cannot be started): it is left out");
							continue;
						}

						console.emulators.push_back(choice);
					}
				}
			}

			// the one of the file, when it is there
			bool found = false;
			for (EmulatorChoice& choice : console.emulators)
			{
				if (!wanted.empty() && choice.emulator == wanted)
				{
					choice.isDefault = true;
					found = true;
				}
			}

			if (!wanted.empty() && !found)
				out.warnings.push_back(file + ": " + name + " has " + wanted + " as its default emulator, and it is not one of its emulators: the first one is used");

			if (console.emulators.empty())
			{
				out.warnings.push_back(file + ": " + name + " has no emulator that can be started here: it is left out");
				continue;
			}

			if (console.extensions.empty())
				out.warnings.push_back(file + ": " + name + " has no extensions: the games of its folder are not found");

			out.consoles.push_back(console);
		}

		return true;
	}

	namespace
	{
		// The text as one word of a command line (ShellWords, on the Kotlin side, takes it back)
		std::string word(const std::string& text)
		{
			bool quotes = text.empty();
			for (char c : text)
				if (isspace(static_cast<unsigned char>(c)) || c == '"' || c == '\'' || c == '\\')
					quotes = true;

			if (!quotes)
				return text;

			std::string escaped = "\"";
			for (char c : text)
			{
				if (c == '"' || c == '\\')
					escaped += '\\';

				escaped += c;
			}

			return escaped + "\"";
		}

		const char* flagOf(const std::string& flag)
		{
			if (flag == "clear_task") return "--activity-clear-task";
			if (flag == "clear_top") return "--activity-clear-top";
			if (flag == "single_top") return "--activity-single-top";
			if (flag == "new_task") return "--activity-new-task";
			if (flag == "no_animation") return "--activity-no-animation";

			return nullptr;
		}
	}

	std::string command(const Emulator& emulator, const Launch& launch, bool keepBehind)
	{
		std::string command = "android-am start";

		command += " -n " + word(launch.package + "/" + launch.activity);

		if (!launch.action.empty())
			command += " -a " + word(launch.action);

		for (const std::string& category : launch.categories)
			command += " -c " + word(category);

		if (!launch.data.empty())
			command += " -d " + word(launch.data);

		for (const std::string& flag : launch.flags)
		{
			const char* written = flagOf(flag);
			command += written != nullptr ? std::string(" ") + written : " --" + flag;
		}

		for (const Extra& extra : launch.extras)
		{
			// (what makes RetroArch close itself when it loses the focus: with root it has to stay open to be resumed)
			if (keepBehind && std::find(emulator.behindExtras.cbegin(), emulator.behindExtras.cend(), extra.key) != emulator.behindExtras.cend())
				continue;

			if (extra.kind == Extra::Kind::Boolean)
				command += " --ez " + word(extra.key) + " " + (extra.value.empty() ? "true" : extra.value);
			else if (extra.kind == Extra::Kind::TextArray)
				command += " --esa " + word(extra.key) + " " + word(extra.value);
			else
				command += " -e " + word(extra.key) + " " + word(extra.value);
		}

		return command;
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

			for (const std::string& extension : console.extensions)
				add(extension);

			for (const EmulatorChoice& choice : console.emulators)
			{
				add(choice.emulator);
				add(choice.defaultCore);
				add(choice.isDefault ? "1" : "0");

				for (const std::string& core : choice.cores)
					add(core);
			}
		}

		for (const Emulator& emulator : config.emulators)
		{
			add(emulator.name); add(emulator.label); add(emulator.aliasOf); add(emulator.aliasCore);

			for (size_t i = 0; i < emulator.renameCores.size(); i++)
				add(emulator.renameCores[i] + "=" + emulator.renameTypes[i] + "=" + emulator.renameFiles[i]);

			for (const std::string& extra : emulator.behindExtras)
				add(extra);

			for (const Launch& launch : emulator.launches)
			{
				add(launch.package); add(launch.activity); add(launch.action); add(launch.data); add(launch.game);

				for (const std::string& category : launch.categories)
					add(category);

				for (const std::string& flag : launch.flags)
					add(flag);

				for (const Extra& extra : launch.extras)
					add(extra.key + "=" + std::to_string(static_cast<int>(extra.kind)) + "=" + extra.value);
			}
		}

		char text[17] = {};
		snprintf(text, sizeof(text), "%016llx", hash);
		return std::string(text);
	}
}
