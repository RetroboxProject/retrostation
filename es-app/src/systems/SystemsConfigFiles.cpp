#include "SystemsConfigFiles.h"

#include "Log.h"
#include "Paths.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace
{
	// The file that ships with the app, "" when it is not there (the resources may not be installed)
	std::string bundled(const std::string& path)
	{
		const std::string found = ResourceManager::getInstance()->getResourcePath(":/config/" + path);

		if (found == ":/config/" + path || !Utils::FileSystem::isRegularFile(found))
			return "";

		return found;
	}

	// The folder of the user, which is not there unless they made it
	std::string ofUser(const std::string& path)
	{
		const std::string folder = Paths::getUserEmulationStationPath() + "/config";
		if (!Utils::FileSystem::isDirectory(folder))
			return "";

		const std::string found = folder + "/" + path;
		return Utils::FileSystem::exists(found) ? found : "";
	}

	std::string readFile(const std::string& path)
	{
		std::ifstream stream(path, std::ios::in | std::ios::binary);
		std::stringstream content;
		content << stream.rdbuf();
		return content.str();
	}

	void addFile(std::vector<SystemsConfig::Layer>& layers, std::vector<std::string>& files, const std::string& path, int family)
	{
		if (path.empty())
			return;

		SystemsConfig::Layer layer;
		layer.path = path;
		layer.text = readFile(path);
		layer.family = family;
		layer.dropIn = false;
		layer.name = Utils::FileSystem::getFileName(path);

		layers.push_back(layer);
		files.push_back(path);
	}

	// The .yml of a folder of drop-ins, in the order of their names
	void addDropIns(std::vector<SystemsConfig::Layer>& layers, std::vector<std::string>& files, const std::string& folder, int family)
	{
		if (folder.empty() || !Utils::FileSystem::isDirectory(folder))
			return;

		std::vector<std::string> found;
		for (const Utils::FileSystem::FileInfo& file : Utils::FileSystem::getDirectoryFiles(folder))
		{
			if (file.directory || file.hidden || Utils::FileSystem::getExtension(file.path) != ".yml")
				continue;

			found.push_back(file.path);
		}

		std::sort(found.begin(), found.end());

		for (const std::string& path : found)
		{
			SystemsConfig::Layer layer;
			layer.path = path;
			layer.text = readFile(path);
			layer.family = family;
			layer.dropIn = true;
			layer.name = Utils::FileSystem::getFileName(path);

			layers.push_back(layer);
			files.push_back(path);
		}
	}

	// One kind of file (the consoles or the emulators), with the names it can have and its drop-ins
	struct Kind
	{
		std::vector<std::string> names;    // systems.yml, consoles.yml
		std::vector<std::string> folders;  // systems.yml.d, consoles.yml.d
	};

	void addKind(std::vector<SystemsConfig::Layer>& layers, std::vector<std::string>& files, const Kind& kind, int family, bool user)
	{
		auto where = [user](const std::string& path) { return user ? ofUser(path) : bundled(path); };

		for (const std::string& name : kind.names)
			addFile(layers, files, where(name), family);

		for (const std::string& folder : kind.folders)
			addDropIns(layers, files, where(folder), family);
	}

	SystemsConfig::Config load(std::vector<std::string>& files)
	{
		const Kind consoles = { { "systems.yml", "consoles.yml" }, { "systems.yml.d", "consoles.yml.d" } };
		const Kind emulators = { { "emulators.yml" }, { "emulators.yml.d" } };

		std::vector<SystemsConfig::Layer> consoleLayers, emulatorLayers;

		// (the ones of the app first, so that the ones of the user are read over them)
		addKind(consoleLayers, files, consoles, 0, false);
		addKind(emulatorLayers, files, emulators, 0, false);
		addKind(consoleLayers, files, consoles, 1, true);
		addKind(emulatorLayers, files, emulators, 1, true);

		if (consoleLayers.empty() || emulatorLayers.empty())
			LOG(LogError) << "SystemsConfig: the files of the consoles and of the emulators are not there (config/systems.yml, config/emulators.yml)";

		SystemsConfig::Config config;
		std::string error;
		if (!SystemsConfig::load(consoleLayers, emulatorLayers, config, error))
			LOG(LogError) << "SystemsConfig: " << error;

		for (const std::string& warning : config.warnings)
			LOG(LogWarning) << "SystemsConfig: " << warning;

		LOG(LogInfo) << "SystemsConfig: " << config.consoles.size() << " consoles and " << config.emulators.size()
			<< " emulators, from " << consoleLayers.size() + emulatorLayers.size() << " files";

		return config;
	}
}

namespace SystemsConfigFiles
{
	namespace
	{
		struct Loaded
		{
			bool done = false;
			SystemsConfig::Config config;
			std::string version;
			std::vector<std::string> files;
		};

		Loaded& loaded()
		{
			static Loaded sLoaded;
			return sLoaded;
		}
	}

	const SystemsConfig::Config& config()
	{
		Loaded& read = loaded();

		if (!read.done)
		{
			read.done = true;
			read.config = load(read.files);
			read.version = SystemsConfig::version(read.config);
		}

		return read.config;
	}

	const std::string& version()
	{
		config();
		return loaded().version;
	}

	const std::vector<std::string>& files()
	{
		config();
		return loaded().files;
	}

	void reload()
	{
		// (what says which files were read is thrown away: the next one that asks reads them again)
		loaded() = Loaded();
		LOG(LogInfo) << "SystemsConfig: the files of the consoles and of the emulators are read again";
	}
}
