#pragma once
#ifndef ES_APP_ANDROID_APPS_H
#define ES_APP_ANDROID_APPS_H

#ifdef __ANDROID__

#include <set>
#include <string>
#include <vector>

class FileData;
class SystemData;
class Window;

// The apps installed on the phone, as the "apps" system of the frontend.
//
// Nothing is stored: the list comes from PackageManager (through the bridge) and the entries are made
// from it when it changes. The system is not one of SystemData::sSystemVector (it is not a library
// system, it has no theme): SystemData::getSystem("apps") hands it out, so the places that look for the
// apps by the name of their system find these.
namespace AndroidApps
{
	// The system of the apps, made the first time it is asked for
	SystemData* system();

	// Brings the entries up to date with what is installed (it does nothing when nothing changed)
	void refresh();

	// What is installed now, sorted by name. The entries of the apps that went away are kept, so that
	// what points to them stays valid, but they are not in this list.
	std::vector<FileData*> installed();

	// Changes when an app is installed, removed or changed
	int version();

	// Every frame: the icons are made in the background, and when some are ready, or an app was installed or removed, the
	// views that show them are told to draw them
	void update();

	// The wallpaper of the system, as an image file: empty until it has been exported (it is asked for in the
	// background, the first time and again with refreshSystemWallpaper)
	std::string systemWallpaper();

	// Changes when a wallpaper is ready: what shows it has to load it again
	int systemWallpaperVersion();

	// Asks for it again (the user may have changed it while ES was away)
	void refreshSystemWallpaper();

	// "package/Activity", what "android-launch" takes. Empty when file is not one of these apps.
	std::string componentOf(const FileData* file);

	// Launches and forgets. False when the activity could not be started.
	bool launch(const FileData* file);

	// Keeps whether the app is hidden from the drawer (what its metadata says now)
	void saveHidden(const FileData* app);

	// ---- the apps that are marked as games ----
	// A game is a small file in the folder of the system "androidapps" (<roms>/androidapps/<component>.androidapp, with
	// the "/" of the component as "~"), and an entry of its gamelist: the system is a library system like the others
	// (theme, scraping, session while it is open). An app that is marked is not in the drawer any more; taking the game
	// out of the list (deleting it) brings the app back there.

	// The name of the system
	const char* markedSystemName();

	// The game is one of those
	bool isMarkedGame(const FileData* file);

	// "package/Activity" of a game of that system, empty when it is not one
	std::string componentOfMarked(const FileData* file);

	// The icon that the app of one of those games comes with, whatever pictures the game has. Empty when it is not one,
	// or while the icon is not made. From any thread
	std::string iconOf(const FileData* game);

	// The name of that app, as Android says it. Empty when it is not one, or while the apps are not listed. From any thread
	const std::string& labelOf(const FileData* game);

	// The components of the apps that are games
	std::set<std::string> markedComponents();

	// Makes a game of the app (it is added to the lists). False, with the reason in
	// "error", when it could not be done.
	bool mark(FileData* app, std::string& error);

	// A game of the system was taken out of the list: the app is in the drawer again
	void onMarkedDeleted(FileData* game);

	// ---- both the apps of the drawer and the ones that are games ----

	// The settings of the system about the app (permissions, storage, force stop...). False when they did not open.
	bool showInfo(const FileData* file);

	// Asks the system to uninstall the app: its own dialog asks the user, and what happens is known when the list of
	// apps changes (refresh() then takes away the pictures, the tile and the game of an app that is gone). False when
	// the dialog did not open.
	bool uninstall(const FileData* file);
}

#endif // __ANDROID__

#endif // ES_APP_ANDROID_APPS_H
