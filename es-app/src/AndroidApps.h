#pragma once
#ifndef ES_APP_ANDROID_APPS_H
#define ES_APP_ANDROID_APPS_H

#ifdef __ANDROID__

#include <string>
#include <vector>

class FileData;
class SystemData;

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

	// Every frame: the icons are made in the background, and when some are ready the views that show them are
	// told to draw them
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
}

#endif // __ANDROID__

#endif // ES_APP_ANDROID_APPS_H
