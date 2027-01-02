#include "systems/Definitions.h"

#include "utils/FileSystemUtil.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace
{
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
						text += (text.empty() ? "" : name == "command" ? Definitions::SEPARATOR : " ") + value.Scalar();

			entry.append_child(name.c_str()).text().set(text.c_str());
		}
	}
}

std::vector<Definitions::File> Definitions::files(const std::string& folder)
{
	Utils::FileSystem::createDirectory(folder);

	std::vector<File> found;
	for (const std::string& path : Utils::FileSystem::getDirContent(folder, true))
		if (Utils::FileSystem::getExtension(path) == EXTENSION)
		{
			std::ifstream stream(path, std::ios::in | std::ios::binary);
			std::stringstream content;
			content << stream.rdbuf();
			found.push_back({ path, content.str(), Utils::FileSystem::getStem(path) });
		}

	std::sort(found.begin(), found.end(), [](const File& left, const File& right) { return left.path < right.path; });
	return found;
}

pugi::xml_node Definitions::read(const File& file, const char* entryName, pugi::xml_node list, std::vector<std::string>& warnings)
{
	pugi::xml_node entry = list.append_child(entryName);
	try
	{
		const YAML::Node fields = YAML::Load(file.text)[file.name];
		if (!fields.IsMap())
			throw YAML::Exception(YAML::Mark::null_mark(), "it has to be a mapping under '" + file.name + "'");

		entry.append_child("name").text().set(file.name.c_str());
		addFields(fields, entry);
		return entry;
	}
	catch (const YAML::Exception& error)
	{
		warnings.push_back(file.path + ": it is left out: " + error.what());
		list.remove_child(entry);
		return pugi::xml_node();
	}
}

bool Definitions::isDeleted(pugi::xml_node entry)
{
	return entry.child("deleted").text().as_bool();
}
