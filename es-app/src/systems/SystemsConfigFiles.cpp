#include "SystemsConfigFiles.h"

#include "Log.h"
#include "Paths.h"
#include "systems/Catalog.h"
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

	const char* const EXTENSION = ".yaml";

	// The folder of the files of the user
	std::string folderOf(bool console)
	{
		return Paths::getDataPath() + (console ? "/systems" : "/emulator_defs");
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

	// The files of the user, wherever they are in the folder
	void addFiles(std::vector<Layer>& into, const std::string& folder)
	{
		Utils::FileSystem::createDirectory(folder);

		std::vector<Layer> found;
		for (const std::string& path : Utils::FileSystem::getDirContent(folder, true))
			if (Utils::FileSystem::getExtension(path) == EXTENSION)
				found.push_back({ path, readFile(path), Utils::FileSystem::getStem(path) });

		std::sort(found.begin(), found.end(), [](const Layer& left, const Layer& right) { return left.path < right.path; });
		into.insert(into.end(), found.cbegin(), found.cend());
	}

	struct Layers
	{
		std::vector<Layer> consoles;
		std::vector<Layer> emulators;
	};

	Layers collect()
	{
		const Layer catalog = { "the catalog", Catalog::text(), "" };

		Layers layers;
		layers.consoles.push_back(catalog);
		layers.emulators.push_back(catalog);

		addFiles(layers.consoles, folderOf(true));
		addFiles(layers.emulators, folderOf(false));

		return layers;
	}

	Config readLayers(const Layers& layers)
	{
		Config config;
		SystemsConfig::load(layers.consoles, layers.emulators, config);
		return config;
	}

	struct Loaded
	{
		bool done = false;
		Config config;
	};

	Loaded& loaded()
	{
		static Loaded sLoaded;
		return sLoaded;
	}

	// The file of an entry, and what there is without it
	struct Own
	{
		std::string path;
		std::string text;
		Config without;
	};

	Own ownOf(const std::string& name, bool console)
	{
		Layers layers = collect();
		std::vector<Layer>& files = console ? layers.consoles : layers.emulators;

		Own own = { folderOf(console) + "/" + name + EXTENSION };
		const auto found = std::find_if(files.cbegin(), files.cend(), [&name](const Layer& layer) { return layer.name == name; });
		if (!name.empty() && found != files.cend())
		{
			own.path = found->path;
			own.text = found->text;
			files.erase(found);
		}

		own.without = readLayers(layers);
		return own;
	}

	bool write(const std::string& name, const Own& own, const std::string& text, std::string& error)
	{
		error.clear();
		if (name.empty() || name.find('/') != std::string::npos)
			error = "the name cannot be used: " + name;
		else if (!writeFile(own.path, text))
			error = "it cannot be written (" + own.path + ")";

		if (!error.empty())
			return false;

		LOG(LogInfo) << "SystemsConfig: " << own.path << " written";
		SystemsConfigFiles::reload();
		return true;
	}
}

namespace SystemsConfigFiles
{
	const Config& config()
	{
		Loaded& read = loaded();
		if (read.done)
			return read.config;

		const Layers layers = collect();
		read.config = readLayers(layers);
		read.done = true;

		for (const std::string& warning : read.config.warnings)
			LOG(LogWarning) << "SystemsConfig: " << warning;

		LOG(LogInfo) << "SystemsConfig: " << read.config.consoles.size() << " consoles and " << read.config.emulators.size()
			<< " emulators, with " << (layers.consoles.size() + layers.emulators.size() - 2) << " files of the user";

		return read.config;
	}

	void reload()
	{
		loaded() = Loaded();
	}

	bool save(const Console& console, std::string& error)
	{
		const Own own = ownOf(console.name, true);
		const Console* base = own.without.findConsole(console.name);
		return write(console.name, own, SystemsConfig::toYaml(console, base == nullptr ? Console() : *base, own.text), error);
	}

	bool save(const Emulator& emulator, std::string& error)
	{
		const Own own = ownOf(emulator.name, false);
		const Emulator* base = own.without.findEmulator(emulator.name);
		return write(emulator.name, own, SystemsConfig::toYaml(emulator, base == nullptr ? Emulator() : *base, own.text), error);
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
		return save(console, error) && remove(from, true, error);
	}

	bool remove(const std::string& name, bool console, std::string& error)
	{
		const Own own = ownOf(name, console);
		if (console ? own.without.findConsole(name) != nullptr : own.without.findEmulator(name) != nullptr)
			return write(name, own, SystemsConfig::deleted(name), error);

		error.clear();
		if (!Utils::FileSystem::removeFile(own.path))
			error = "it cannot be removed (" + own.path + ")";

		reload();
		return error.empty();
	}
}
