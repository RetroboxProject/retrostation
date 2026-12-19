#pragma once
#ifndef ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H
#define ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H

#ifdef __ANDROID__

#include <string>
#include <vector>

// The C++ side of the bridge to the Android app (android/app/src/main/java/.../Bridge.kt).
//
// All of it can be called from any thread.
namespace AndroidBridge
{
	// ---- Launching ----

	// Android has no shell to hand a launch command to, so the commands that start with an
	// "android-" word are not run as processes: the Kotlin side turns them into Intents (see
	// IntentLauncher.kt for the commands that exist).
	bool isAndroidCommand(const std::string& command);

	// Runs an "android-*" command. Returns 0 when the activity was started, anything else when it
	// was not. It does not wait for anything: the app is launched and forgotten.
	int run(const std::string& command);

	// ---- Installed apps (asked to PackageManager each time, nothing is stored) ----

	struct AppInfo
	{
		std::string component; // "package/Activity": what "android-launch" takes
		std::string label;
		std::string stamp; // changes when the app is updated (its icon may have changed with it)
	};

	// The apps that have a launcher icon, sorted by label
	std::vector<AppInfo> listApps();

	// Fills rgba with size * size * 4 bytes (R, G, B, A, not premultiplied). False when the app is gone.
	bool loadAppIcon(const std::string& component, int size, std::vector<unsigned char>& rgba);

	// Changes whenever an app is installed, removed or changed: compare it with the value taken
	// along with the list, do not interpret it. -1 when the bridge is not ready.
	int appsVersion();
}

#endif // __ANDROID__

#endif // ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H
