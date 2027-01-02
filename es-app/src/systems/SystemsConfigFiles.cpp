#include "SystemsConfigFiles.h"

#include "Log.h"
#include "Paths.h"
#include "StockConfig.h"
#include "utils/FileSystemUtil.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <vector>

namespace
{
	using SystemsConfig::Config;
	using SystemsConfig::Console;
	using SystemsConfig::Emulator;
	using SystemsConfig::Layer;

	const char* const FOLDER = "config";
	const char* const SYSTEMS_DROPINS = "systems.xml.d";
	const char* const EMULATORS_DROPINS = "emulators.xml.d";
	const char* const README = "README.md";

	// The folder of the files: the one of the app in the storage of the device (--root, see Storage.kt), which
	// is where a file manager gets and where they are edited, and not the private folder of the settings
	std::string base()
	{
		const std::string& root = Paths::getFrontendPath();

		// (an app that came without --root: they are then with the settings, which is where they were before)
		return (root.empty() ? Paths::getUserEmulationStationPath() : root) + "/" + FOLDER;
	}

	std::string readFile(const std::string& path)
	{
		std::ifstream stream(path, std::ios::in | std::ios::binary);
		std::stringstream content;
		content << stream.rdbuf();
		return content.str();
	}

	bool writeFile(const std::string& path, const std::string& text)
	{
		Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(path));

		const std::string temporary = path + ".tmp";

		{
			std::ofstream stream(temporary, std::ios::out | std::ios::trunc | std::ios::binary);
			stream << text;
			if (!stream)
			{
				Utils::FileSystem::removeFile(temporary);
				return false;
			}
		}

		if (!Utils::FileSystem::renameFile(temporary, path))
		{
			Utils::FileSystem::removeFile(temporary);
			return false;
		}

		Utils::FileSystem::forgetFile(path);
		return true;
	}

	// What the folders of the drop-ins say they are for (it is written when a folder is made, and not again: it
	// is a note for the person, not a file of the app)
	const char* const DROPINS_README =
		"# Drop-ins\n"
		"\n"
		"Every `.xml` of this folder is read over what the app brings. An entry of a console that the app has only\n"
		"needs what it changes; the one of an emulator is whole. Between two files that write the same, the one whose\n"
		"name comes first in alphabetical order is the one that wins, so `00-mine.xml` beats `mine.xml`.\n"
		"\n"
		"An entry with `<deleted>true</deleted>` takes out the one of the app that has its name; taking the file\n"
		"away brings it back.\n"
		"\n"
		"A file can have one entry, or a list of them (`<systemList>` / `<emulatorList>`) with as many as it wants.\n"
		"\n"
		"The screen of the consoles and of the emulators (GAME SETTINGS > CONSOLES AND EMULATORS on Android)\n"
		"writes here, one file for each entry that is added, changed or taken out, and it is the easy way to do\n"
		"it: a file written by hand is read the same way.\n";

	void createDropIns()
	{
		const std::string f = base();

		Utils::FileSystem::createDirectory(f);

		for (const char* dropIns : { SYSTEMS_DROPINS, EMULATORS_DROPINS })
		{
			const std::string folder = f + "/" + dropIns;
			Utils::FileSystem::createDirectory(folder);

			const std::string readme = folder + "/" + README;
			if (!Utils::FileSystem::exists(readme))
				writeFile(readme, DROPINS_README);
		}
	}

	void addFile(std::vector<Layer>& into, const std::string& path)
	{
		if (path.empty() || !Utils::FileSystem::isRegularFile(path))
			return;

		Layer layer;
		layer.path = path;
		layer.text = readFile(path);
		layer.family = SystemsConfig::DROPIN;
		layer.name = Utils::FileSystem::getFileName(path);

		into.push_back(layer);
	}

	// The .xml of a folder of drop-ins
	void addDropIns(std::vector<Layer>& into, const std::string& folder)
	{
		if (!Utils::FileSystem::isDirectory(folder))
			return;

		std::vector<std::string> found;
		for (const Utils::FileSystem::FileInfo& file : Utils::FileSystem::getDirectoryFiles(folder))
		{
			if (file.directory || file.hidden || Utils::FileSystem::getExtension(file.path) != ".xml")
				continue;

			found.push_back(file.path);
		}

		std::sort(found.begin(), found.end());

		for (const std::string& path : found)
			addFile(into, path);
	}

	Layer stockLayer(const char* stock, const char* name, SystemsConfig::Family family = SystemsConfig::STOCK)
	{
		Layer layer;
		layer.path = std::string(name) + " (of stock)";
		layer.text = stock;
		layer.family = family;
		layer.name = name;
		return layer;
	}

	struct Layers
	{
		std::vector<Layer> consoles;
		std::vector<Layer> emulators;
		std::vector<std::string> files;
	};

	Layers stockLayers()
	{
		Layers layers;
		layers.consoles.push_back(stockLayer(SystemsConfig::Stock::base(), "systems_db.xml", SystemsConfig::BASE));
		layers.consoles.push_back(stockLayer(SystemsConfig::Stock::systems(), "systems.xml"));
		layers.emulators.push_back(stockLayer(SystemsConfig::Stock::emulators(), "emulators.xml"));
		return layers;
	}

	Layers collect()
	{
		Layers layers = stockLayers();

		addDropIns(layers.consoles, base() + "/" + SYSTEMS_DROPINS);
		addDropIns(layers.emulators, base() + "/" + EMULATORS_DROPINS);

		for (const auto* kind : { &layers.consoles, &layers.emulators })
			for (const Layer& layer : *kind)
				if (layer.family == SystemsConfig::DROPIN)
					layers.files.push_back(layer.path);

		return layers;
	}

	Config readLayers(const Layers& layers)
	{
		Config config;
		std::string error;

		if (!SystemsConfig::load(layers.consoles, layers.emulators, config, error))
			LOG(LogWarning) << "SystemsConfig: " << error;

		for (const std::string& warning : config.warnings)
			LOG(LogWarning) << "SystemsConfig: " << warning;

		return config;
	}

	struct Loaded
	{
		bool done = false;
		Config config;
		std::string version;
		std::vector<std::string> files;
	};

	Loaded& loaded()
	{
		static Loaded sLoaded;
		return sLoaded;
	}

	// Where the drop-in of an entry is written: one file for each entry, with its name
	std::string dropInPath(const std::string& name, bool console)
	{
		std::string file;
		for (char c : name)
			file += (isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.') ? c : '_';

		return base() + "/" + (console ? SYSTEMS_DROPINS : EMULATORS_DROPINS) + "/" + file + ".xml";
	}
}

namespace SystemsConfigFiles
{
	const Config& config()
	{
		Loaded& read = loaded();

		if (read.done)
			return read.config;

		read.done = true;

		createDropIns();

		const Layers layers = collect();

		read.config = readLayers(layers);
		read.files = layers.files;
		read.version = SystemsConfig::version(read.config);

		LOG(LogInfo) << "SystemsConfig: " << read.config.consoles.size() << " consoles and " << read.config.emulators.size()
			<< " emulators, from " << (read.files.size() + 2) << " files of " << base();

		return read.config;
	}

	const std::string& version()
	{
		config();
		return loaded().version;
	}

	void reload()
	{
		// (what was read is thrown away: the next one that asks reads the files again)
		loaded() = Loaded();
	}

	std::string folder()
	{
		return base();
	}

	std::string dropInsPath(bool consoles)
	{
		return base() + "/" + (consoles ? SYSTEMS_DROPINS : EMULATORS_DROPINS);
	}

	bool save(const Console& console, std::string& error)
	{
		error.clear();

		if (console.name.empty())
		{
			error = "a console without a name";
			return false;
		}

		const std::string path = dropInPath(console.name, true);

		// (what the console is without its file: only what is different from that is written)
		Layers others = collect();
		others.consoles.erase(std::remove_if(others.consoles.begin(), others.consoles.end(),
			[&path](const Layer& layer) { return layer.path == path; }), others.consoles.end());
		const Config without = readLayers(others);
		const Console* found = without.findConsole(console.name);

		if (!writeFile(path, SystemsConfig::toXml(console, found == nullptr ? Console() : *found)))
		{
			error = "it cannot be written (" + path + ")";
			return false;
		}

		LOG(LogInfo) << "SystemsConfig: " << console.name << " written in " << path;
		reload();
		return true;
	}

	bool save(const Emulator& emulator, std::string& error)
	{
		error.clear();

		if (emulator.name.empty())
		{
			error = "an emulator without a name";
			return false;
		}

		const std::string path = dropInPath(emulator.name, false);
		if (!writeFile(path, SystemsConfig::toXml(emulator)))
		{
			error = "it cannot be written (" + path + ")";
			return false;
		}

		LOG(LogInfo) << "SystemsConfig: " << emulator.name << " written in " << path;
		reload();
		return true;
	}

	bool setDefaultEmulator(const std::string& console, const std::string& emulator, std::string& error)
	{
		const Console* found = config().findConsole(console);
		if (found == nullptr || std::find(found->emulators.cbegin(), found->emulators.cend(), emulator) == found->emulators.cend())
		{
			error = console + " is not played with " + emulator;
			return false;
		}

		Console changed = *found; // (a copy: saving reads the files again)
		changed.defaultEmulator = emulator;
		return save(changed, error);
	}

	bool rename(const std::string& from, const Console& console, std::string& error)
	{
		const std::string old = dropInPath(from, true);
		if (old == dropInPath(console.name, true))
		{
			error = "the two names give the same file (" + old + ")";
			return false;
		}

		if (!save(console, error))
			return false;

		Utils::FileSystem::removeFile(old);
		Utils::FileSystem::forgetFile(old);
		reload();

		return config().findConsole(from) == nullptr || remove(from, true, error);
	}

	bool remove(const std::string& name, bool console, std::string& error)
	{
		error.clear();

		if (name.empty())
		{
			error = "no name";
			return false;
		}

		const std::string path = dropInPath(name, console);
		if (!writeFile(path, SystemsConfig::deleted(name, console)))
		{
			error = "it cannot be written (" + path + ")";
			return false;
		}

		LOG(LogInfo) << "SystemsConfig: " << name << " is taken out in " << path;
		reload();
		return true;
	}
}
