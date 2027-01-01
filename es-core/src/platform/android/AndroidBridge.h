#pragma once
#ifndef ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H
#define ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H

#ifdef __ANDROID__

#include <string>
#include <utility>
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

	// The answers of run() (IntentLauncher.kt)
	const int RESULT_NOT_FOUND = 2;
	const int RESULT_DENIED = 3;
	const int RESULT_UP_TO_DATE = 4;
	const int RESULT_CANCELLED = 5; // the user said no to Android
	const int RESULT_CONFLICT = 6;  // the app that is installed is signed by someone else

	// Runs an "android-*" command. Returns 0 when the activity was started, anything else when it
	// was not. It does not wait for anything: the app is launched and forgotten.
	int run(const std::string& command);

	// How much of the app of "android-update" or "android-install" (which wait for it) is downloaded, 0 to 100; -1 before that
	int updateProgress();

	// How its download goes, or why the last one of them failed, as the system says it
	std::string updateDetail();

	// What the notification of an installation says when Android asks about it with the app behind
	void setInstallQuestion(const std::string& text);

	// ---- The notifications of Android (see Notices.kt) ----

	// Whether the tasks are shown in them: the setting "AndroidNotifications" is on and Android lets the app
	bool noticesOn();

	// How a task goes (`percent` -1 when it is not known), until its end. Each one has its own number
	int newTaskId();
	void taskProgress(int id, const std::string& title, const std::string& text, int percent);
	void taskEnd(int id);

	// What came of a task: it is told only when the app is not what is seen
	void notice(const std::string& message);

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

	// ---- The wallpaper of the system ----

	// Saves it as an image in the directory (once for each wallpaper) and returns the path of the file,
	// or "" when it cannot be read. It takes a moment: not for the thread that draws.
	std::string systemWallpaper(const std::string& directory);

	// True when Android has finished with the card (or the storage) that has the path: mounted, known by the media store and quiet.
	// True too when it cannot be known: it never keeps the library away for good.
	bool mediaReady(const std::string& path);

	// ---- Usage access (when the emulators were in front) ----

	// The user gave the app the usage access of the system
	bool hasUsageAccess();

	// What happened to the activities of a package since a time (milliseconds, wall clock): threes of (type of
	// the event, its time, a number for the activity), oldest first. The types are the numbers of UsageEvents.Event (1 resumed,
	// 2 paused, 23 stopped, 24 destroyed). Empty without the access.
	std::vector<long long> usageEvents(const std::string& packageName, long long sinceMillis);

	// The package of the app that the last command that worked started ("" if none)
	std::string lastLaunchedPackage();

	// ---- The bar of notifications of Android ----

	// Shows it over the screen with a transparent background (the icons dark when `darkIcons`) or hides it (the immersive
	// mode the frontend always had). Returns its height in pixels, or -1 when the bridge is not ready.
	int statusBar(bool visible, bool darkIcons);

	// How strong the signal of the network in use is (Wi-Fi or mobile data), 0 to 100, or one of these
	const int NETWORK_NONE = -1;
	const int NETWORK_WIRED = -2;
	int networkStrength();

	// Whether the animations are turned off in the settings of Android (accessibility, or the scales of the developer options)
	bool animationsOff();

	// ---- Picker of the system ----

	// Opens it, for a picture or for a folder: the answer is asked for later with pickState (the activity of the picker takes the
	// screen meanwhile). False if it could not be opened.
	bool pickStart(bool picture);

	// 0 nothing asked, 1 waiting for the user, 2 something was chosen, 3 nothing was (cancelled, or it cannot be used)
	int pickState();

	// The path of the folder, or of a copy of the picture (state 2). In state 3 the reason, empty when the user only cancelled.
	std::string pickResult();

	// The answer was taken: back to 0
	void pickReset();

	// ---- Widgets of Android (hosted on the Kotlin side, see WidgetHost.kt; the native code only gets their picture) ----

	struct WidgetProvider
	{
		std::string component; // "package/Class": what widgetAddStart takes
		std::string label;
		int minWidth = 0;      // in dp
		int minHeight = 0;
		bool needsSetup = false;
	};

	// The widgets of the installed apps that can be put on a home screen
	std::vector<WidgetProvider> widgetProviders();

	// Fills rgba with size * size * 4 bytes (the preview of the widget, or its icon). False if there is none.
	bool widgetPreview(const std::string& component, int size, std::vector<unsigned char>& rgba);

	// Adds one: the system may ask the user (it takes the screen meanwhile), so the answer is asked for later
	// with widgetAddState. 0 nothing asked, 1 waiting, 2 added (widgetAddResult is its id), 3 not added.
	bool widgetAddStart(const std::string& component);
	int widgetAddState();
	int widgetAddResult();
	void widgetAddReset();

	// Shows a widget (the one with that id) at that size in pixels. False when it is not there any more.
	bool widgetShow(int id, int width, int height);

	// Changes when its picture does; the picture is width * height * 4 bytes (R, G, B, A, premultiplied)
	int widgetVersion(int id);
	bool widgetPixels(int id, int width, int height, std::vector<unsigned char>& rgba);

	// A touch inside it: action 0 down, 1 up, 2 move, 3 cancel; the coordinates are in pixels
	void widgetTouch(int id, int action, float x, float y);

	// Takes it off the tile for good (release) or only stops showing it (hide)
	void widgetRelease(int id);
	void widgetHide(int id);

	// ---- The text field of Android (see TextField.kt), over the one of the frontend while it is written in ----

	const int TEXT_FIELD_CLOSED = 0; // there is none, or the user is done with it
	const int TEXT_FIELD_COMING = 1;
	const int TEXT_FIELD_SHOWN = 2;

	// `font` is the path of a file, and `color` 0xRRGGBBAA
	void textFieldShow(const std::string& text, bool multiline, const std::string& font, unsigned int color);

	// Where it goes and the size of its letters, as parts of the width and the height of the screen (0 to 1)
	void textFieldPlace(float x, float y, float width, float height, float letters);
	int textFieldState();
	std::string textFieldText(); // (it is there after it was closed, too)
	void textFieldHide();

	// Changes whenever an app is installed, removed or changed: compare it with the value taken
	// along with the list, do not interpret it. -1 when the bridge is not ready.
	int appsVersion();

	// ---- Network (HttpURLConnection on the Kotlin side: see HttpClient.kt) ----
	//
	// A request is started and polled, never waited for in here.
	namespace Http
	{
		struct Request
		{
			std::string url;
			std::string postData;                // a POST when it is not empty
			std::vector<std::string> headers;    // "Name: value"
			std::string userAgent;
			int connectTimeoutMs = 10000;
			bool verifySsl = false;
			std::string outputPath;              // the answer goes to this file; empty: it is kept in memory
		};

		enum State { RUNNING = 0, DONE = 1, FAILED = 2 };

		struct Progress
		{
			int state = FAILED;
			int status = 0;                      // the HTTP status, when DONE
			long long position = 0;              // bytes received
			long long total = -1;                // bytes to receive, -1 when not known
		};

		// The id of the request, or -1 when it could not be started
		int start(const Request& request);
		bool poll(int id, Progress& progress);

		std::string error(int id);
		std::vector<std::pair<std::string, std::string>> headers(int id);
		bool body(int id, std::string& content);

		// Lets go of the request (it is stopped when it is still running)
		void release(int id);
		void resetCookies();
	}
}

#endif // __ANDROID__

#endif // ES_CORE_PLATFORM_ANDROID_ANDROID_BRIDGE_H
