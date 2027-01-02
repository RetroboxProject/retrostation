#pragma once
#ifndef ES_APP_SYSTEMS_CATALOG_H
#define ES_APP_SYSTEMS_CATALOG_H

#include <functional>
#include <string>

// What the consoles are and who plays them: one XML file, that retrobox-core makes from its definitions (share/systems and
// share/emulator_defs).
//
// With Retrobox, it writes it each time that it starts, with what the user has changed, the folders of the games and the
// options of the emulators (see CustomFeatures). Without it (Android, or a desktop) it is the one that its CI publishes,
// which also says who plays each console on Android. The app brings a copy (resources/catalog.xml), and downloads the
// published one when it starts and when the lists of games are updated by hand: the newest of the two is the one that is
// used. What the user changes is then in files of its own (see Definitions.h).
//
// Settings: CatalogUrl (where it is downloaded from; empty to not do it).
namespace Catalog
{
	// The one that is used
	std::string text();

	// Looks for a newer one, which is used the next time that the lists of games are read. It does not wait for the network
	// more than that (in ms), and meanwhile it calls `onWait`
	void update(long timeout, const std::function<void()>& onWait = nullptr);

	// The same, behind
	void updateBehind();
}

#endif // ES_APP_SYSTEMS_CATALOG_H
