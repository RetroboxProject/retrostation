#pragma once
#ifndef ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H
#define ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H

#ifdef __ANDROID__

#include <string>

// The C++ side of the bridge to the Android app (android/app/src/main/java/.../Bridge.kt).
//
// Android has no shell to hand a launch command to, so the commands that start with an
// "android-" word are not run as processes: they are given to the Kotlin side, which turns them
// into Intents (see IntentLauncher.kt for the commands that exist).
namespace AndroidBridge
{
	// Whether the command is one of the "android-*" commands
	bool isAndroidCommand(const std::string& command);

	// Runs an "android-*" command. Returns 0 when the activity was started, anything else when it
	// was not. It does not wait for anything: there is no child process to wait for on Android.
	// Can be called from any thread.
	int run(const std::string& command);
}

#endif // __ANDROID__

#endif // ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H
