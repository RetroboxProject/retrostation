#pragma once
#ifndef ES_APP_ROMS_FOLDER_H
#define ES_APP_ROMS_FOLDER_H

#include <functional>
#include <string>

#include <pugixml.hpp>

class Window;

// The folder of the ROMs, for when the frontend runs without Retrobox (which says where they are).
//
// The user picks the folder where the ROMs are, one subfolder for each system with the names of Batocera
// (snes, megadrive, psx...). The list of systems is made from that and from what the systems are, each time that the
// games are read: the consoles of SystemsConfigFiles on Android, and the catalog (see Catalog.h) with the files of the user
// (see Definitions.h) anywhere else.
//
// Settings: RomsFolder (the path).
namespace RomsFolder
{
	// True when the option makes sense: there is no Retrobox here (Android never has it)
	bool available();

	// The folder that was chosen, empty if none
	std::string current();

	// The list of systems for that folder, as the one of the catalog
	void build(pugi::xml_document& doc);

	// Asks for the folder, asks to confirm it and loads the lists of games again. With `onChosen`
	// there is nothing loaded to ask about: it is called instead
	void choose(Window* window, const std::function<void()>& onChosen = nullptr);
}

#endif // ES_APP_ROMS_FOLDER_H
