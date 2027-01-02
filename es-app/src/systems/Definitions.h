#pragma once
#ifndef ES_APP_SYSTEMS_DEFINITIONS_H
#define ES_APP_SYSTEMS_DEFINITIONS_H

#include <pugixml.hpp>

#include <string>
#include <vector>

// The files of the user that add or change a console or an emulator, in the data folder (see docs/consoles.md). They are
// the ones of retrobox-core: one YAML file for each one, with its name, that says everything under that name.
//
// They are read as the entries of the catalog, so whoever reads it reads them too.
namespace Definitions
{
	const char* const EXTENSION = ".yaml";
	const std::string SEPARATOR = ";;"; // between the commands of an emulator

	struct File
	{
		std::string path; // for the log
		std::string text;
		std::string name; // what it is about
	};

	// The ones of a folder, wherever they are in it, in the order in which they are applied
	std::vector<File> files(const std::string& folder);

	// Adds the entry of a file to `list`, as <entryName>: a list is words, and a field that is emptied (null) has no text.
	// What is under `android` is taken as if it was not, and the other mappings are left out. Nothing, with a warning,
	// if it cannot be read: it is not a reason to be left without the others
	pugi::xml_node read(const File& file, const char* entryName, pugi::xml_node list, std::vector<std::string>& warnings);

	// Whether an entry says that it is taken out
	bool isDeleted(pugi::xml_node entry);
}

#endif // ES_APP_SYSTEMS_DEFINITIONS_H
