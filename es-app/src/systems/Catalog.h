#pragma once
#ifndef ES_APP_SYSTEMS_CATALOG_H
#define ES_APP_SYSTEMS_CATALOG_H

#include <string>

// What the consoles are and who plays them, for where there is no Retrobox (Android, or a desktop without it).
//
// It is said in retrobox-core (share/systems and share/emulator_defs), and its CI publishes it in one XML file: the list of
// systems of es_systems.cfg, where each one also says who plays it on Android, and the emulators of Android (see
// dev/make_catalog.py there). The app brings a copy (resources/catalog.xml), and downloads the published one when it
// starts: the newest of the two is the one that is used.
//
// Settings: CatalogUrl (where it is downloaded from; empty to not do it).
namespace Catalog
{
	// The newest one that there is
	std::string text();

	// Looks for a newer one, behind. It is used the next time that the lists of games are read
	void update();
}

#endif // ES_APP_SYSTEMS_CATALOG_H
