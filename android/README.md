# RetroStation on Android

RetroStation as a **home screen** for Android 11+ (API 30), aimed at the Nintendo Switch
(Switchroot Android / LineageOS) but meant to run on any Android device. The app drawer of the
desktop version (`apps`, `webapps`, `linuxapps`) becomes the list of the installed Android apps.

**Status: EmulationStation is being built into the APK (milestone 2).** The default build compiles
`es-core` and `es-app` into `libmain.so` with the optional parts switched off (see "Native build").
`station_main.cpp` is the earlier throw-away grid of installed apps: build it with
`-DRS_SKELETON=ON` (add it to the `cmake` arguments in `app/build.gradle.kts`) to get back to the
skeleton, which proves the pieces the port depends on (see "What the skeleton proves").

## Build

1. Open the `android/` folder (not the repo root) in Android Studio.
2. On the first sync, accept the SDK platform 35, the NDK and CMake 3.22.1 if they are missing.
   The sync also clones SDL2 into `android/third_party/SDL2` (`scripts/fetch-sdl.sh`, needs `git`).
3. Run it on a device or the emulator (x86_64 image), or build an APK with Build > Build APK.
4. To use it as the home screen: Settings > Apps > Default apps > Home app > RetroStation.

The CI builds the release APKs (arm64 and armhf) of every release and of the continuous
pre-release: see `CI.md`, "Android APKs", for the signing key and the command line options.

`scripts/install-android-studio.sh` installs Android Studio on Debian from Google's tarball, for
those who do not use JetBrains Toolbox.

The first start lists what the app needs (`GuiAndroidSetup.cpp`, also in General settings): the permissions, the
folder of the ROMs and the data folder (music, themes and wallpapers: `~/.local/share/retrobox` on Linux; it has a
`.nomedia`, so the gallery does not show what is in it). Both folders are opened by their path from C++, which on
Android 11+ needs "all files access": the permission for one folder that the picker of the system gives is only for
`content://` addresses.

Later it opens again only when the access to the files or the folder of the ROMs is missing. The rest is not worth it:
Android takes the accessibility service (the power menu) away from an app that is forced to stop, and it has to be turned
on again.

There are no screensavers here: Android has its own.

The settings, the logs and what the frontend makes for itself (the tiles of Home and their pictures) live in the
private storage of the app, `/data/data/org.retrobox.retrostation/files/home`, which takes root to be seen
(`adb logcat -s RetroStation` shows the log without it). They go away with the app when it is uninstalled. The first
versions had them in the shared storage: they are moved at the first start (see `Storage.kt`).

## Native build

`app/src/main/cpp/CMakeLists.txt` adds SDL2, then the root `CMakeLists.txt` as a subproject. With
`ANDROID` set the root project does not look for system packages: `CMake/AndroidDeps.cmake` fetches
FreeType, SDL2_mixer (with its own WAV, MP3 and stb Vorbis decoders) and RapidJSON, and the NDK
provides GLES 3 and EGL. What Android cannot use is switched off, each with a stand-in:

| Option | Without it |
| --- | --- |
| `NO_FREEIMAGE` | `stb_image` and `stb_image_write` decode and write the images (PNG, JPEG, BMP, GIF; no WebP or APNG) |
| `NO_VLC` | `VideoVlcComponentStub.cpp`: a video element shows its snapshot only |
| `NO_CURL` | `HttpURLConnection` through the bridge (`HttpReqAndroid.cpp`, `HttpClient.kt`): the network works on Android without libcurl |
| `NO_ROMM` | `romm/RommStub.cpp`: the RomM integration is not in the app |
| `DISABLE_KODI` | nothing: Kodi is one more app of the drawer |
| `NO_OPENSSL` | `MobileConfigServerStub.cpp`: the phone configuration page is unavailable |
| (ALSA) | `VolumeControlAndroid.cpp`: the system owns the volume |

The same options work on a desktop build (`-DNO_FREEIMAGE=ON` and so on), which is how most of this
was checked before reaching the NDK.

## ScreenScraper in the APK

The scraper is compiled into `libmain.so` like the rest of EmulationStation, but it only exists when
the developer login is known at build time (the same as the Linux builds, see `CI.md`):

```
SCREENSCRAPER_DEV_LOGIN='devid=<ID>&devpassword=<PASSWORD>' \
  gradle -p android :app:assembleRelease -Prs.abis=arm64-v8a
```

`android/app/build.gradle.kts` reads `SCREENSCRAPER_DEV_LOGIN` (and `SCREENSCRAPER_SOFTNAME`) from
the environment and passes them to CMake as `-DSCREENSCRAPER_DEV_LOGIN` / `-DSCREENSCRAPER_SOFTNAME`;
the Gradle output says `ScreenScraper support: ON` or `OFF`. Without the login the APK builds and
runs, but has no ScreenScraper scraper. In CI the login is the repository secret of the same name.

## Resources and fonts

EmulationStation opens its images, sounds and fonts as `:/name`, searched in folders beside the
binary. An APK has no such folder, so Gradle (`syncResources`) puts the repository's `resources/`
in the assets, `ResourceInstaller.kt` unpacks them into the private storage of the app after an
install or an update, and `StationActivity` passes the folder as `--resources <dir>`.

Fonts differ from the desktop build:

* **Nunito** (Regular, Medium, Bold; `android/fonts`, SIL OFL) is the interface font. They are static
  instances of the variable font of the Nunito project. It covers Latin and Cyrillic.
* **Retrobox Condensed** (`android/fonts`, SIL OFL) is its condensed companion, a modified Nunito Sans.
  Both are the same files as in retrobox-core's `share/fonts`, which the desktop builds use: update them together.
* The desktop fallbacks (DroidSansFallback, Pyeojin, Vazirmatn, Rubik) are not packaged. What
  Nunito lacks comes from the system fonts in `/system/fonts` (Roboto, Noto Sans CJK, Noto Naskh
  Arabic, Noto Sans Hebrew...), the ones the device has, in the order of `getFallbackFontPaths()`.
* Font Awesome stays bundled: it holds the icons.

## Layout

| Path | What it is |
| --- | --- |
| `app/src/main/AndroidManifest.xml` | `HOME` + `DEFAULT` + `LAUNCHER` intent filter, package visibility (`<queries>`), storage permission |
| `.../StationApp.kt` | Lives as long as the process: attaches the bridge, follows installs and removals, trims the icon cache |
| `.../LaunchActivity.kt` | What the icon opens: starts `StationActivity` as the home button does |
| `.../KeepAliveService.kt` | Keeps the process while a game is in front |
| `.../StationActivity.kt` | `SDLActivity` subclass. Passes `--home <dir>` to `SDL_main()` |
| `.../AppCatalog.kt` | The launcher apps and their icons, asked to `PackageManager` on demand (list cached per version, icons in an LRU cache in memory) |
| `.../IntentLauncher.kt` | Runs `android-launch` and `android-am` commands as Intents (no shell involved) |
| `.../Bridge.kt` | The static entry points that C++ calls through JNI |
| `.../Storage.kt` | Root folder and the all files access request |
| `.../ResourceInstaller.kt` | Unpacks the `:/name` resources from the assets (see "Resources and fonts") |
| `fonts/` | The fonts of the interface and their licenses |
| `app/src/main/cpp/` | CMake project (SDL2 from source + `libmain.so`) and the skeleton's `station_main.cpp` |
| `../es-core/src/platform/android/AndroidBridge.*` | C++ side of the bridge (`JNI_OnLoad`, `run`, `listApps`, `loadAppIcon`, `appsVersion`) |
| `../es-core/src/utils/Platform.cpp` | `ProcessStartInfo::run()` hands `android-*` commands to the bridge (`#ifdef __ANDROID__` only) |

## How apps are listed and launched

Nothing is mirrored to disk: C++ asks Android, like any launcher does.

```
PackageManager  <--  AppCatalog.list() / iconPixels()  <--JNI--  AndroidBridge::listApps() / loadAppIcon()
                                                                              |
                                                          EmulationStation: one entry per app
                                                                              |  <command>android-launch <component></command>
Utils::Platform::ProcessStartInfo::run()  -->  AndroidBridge::run()  --JNI-->  Bridge.run()
                                                                              -->  IntentLauncher  -->  startActivity()
```

* `AndroidBridge::listApps()` returns `component` (`package/Activity`) and `label`, sorted by label.
* `AndroidBridge::loadAppIcon(component, size, rgba)` returns raw RGBA bytes, ready for a texture
  (no PNG on the way). The Kotlin side keeps them in an LRU cache.
* `AndroidBridge::appsVersion()` changes when an app is installed, removed or changed (a
  `BroadcastReceiver` in `StationApp`). The native side compares it when it comes to the front.
  There is no callback: a home screen only needs to be right when it is shown.

### Commands

* `android-launch <component>`: starts that launcher activity.
* `android-am start <options>`: the options of `am start`, so launch lines from emulator
  documentation work as they are. Supported: `-a -d -t -c -p -n -f`, `-e/--es --esn --ez --ei --el
  --ef --esa --eu`, the `--activity-*` flags, `-W/-D` (ignored) and a trailing URI. Anything else
  fails the launch and logs why (`adb logcat -s RetroStation`).

```
android-am start -n com.retroarch/.browser.retroactivity.RetroActivityFuture
    -e ROM %ROM% -e LIBRETRO /data/data/com.retroarch/cores/snes9x_libretro_android.so
    -e CONFIGFILE /storage/emulated/0/RetroArch/retroarch.cfg --activity-clear-top
```

### Launch and forget

`run()` returns 0 as soon as the activity is started and nothing follows the app afterwards. No
session tracking, no waiting for an exit code: Android already keeps the other app on top, and
RetroStation sits behind it as the home screen. While it is not in front it must give back what it
holds (textures, audio, video): the skeleton does it on `SDL_APP_DIDENTERBACKGROUND`.

## What the skeleton proves

* The app is offered as a home app, and SDL runs inside it (`adb logcat -s SDL RetroStation`).
* `--home` reaches `main()`, as on the desktop.
* The app list and the icons arrive live from Android and follow installs and removals.
* A controller (D-pad + A), a keyboard (arrows + Enter) or a touch picks an app and starts it
  through the same `AndroidBridge::run()` that EmulationStation will use.
* Going to the background releases the textures and coming back reloads them lazily.

## Milestones

1. **Skeleton** (done).
2. **Build EmulationStation into `libmain.so`** (in progress). Done: FreeImage, libVLC, curl, OpenSSL
   and ALSA have stand-ins, and the CMake side is wired. Next: get it to compile and link with the
   NDK, then its first frame (splash, theme) in the emulator.
3. **Launch and forget in `FileData::launchGame`.** The normal path calls `window->deinit()` and shuts
   the audio down before the game, waits in `process.run()` and calls `window->init()` after. For an
   `android-*` command it has to behave like the Home mode already does (`windowKept`): keep the
   window and the audio, return right after `run()`, skip `finishGameLaunch`. What is lost: play
   time and the `game-end` event (the play count could be bumped at launch).
4. **Apps from Android.** A source for the apps view that builds one entry per
   `AndroidBridge::listApps()` item (instead of the files of a folder), with the icon taken from
   `loadAppIcon()` through a pseudo path in the texture loader. Reload it on the foreground event
   when `appsVersion()` changed. `webapps` and `linuxapps` go away on Android.
5. **Release what is held while not in front.** `SDL_APP_DIDENTERBACKGROUND`: textures, audio, video,
   scraping threads. `/bin/sh` in `ProcessStartInfo::spawn()` is `/system/bin/sh` here.
6. **Home behaviour.** Home/Back semantics, wallpaper handling, first-run flow for storage access,
   launcher icon, testing on Switchroot (Android 11 beta and LineageOS 21).

## Not verified yet

The C++ files were syntax-checked against the real SDL2 and JNI headers, and `fetch-sdl.sh` was run.
The Gradle project and the Kotlin files were **not** compiled when this was written (no Android SDK
at hand): expect small fixes on the first sync.

## Apps, Back and Home

- The installed apps are the "apps" system of the frontend (`es-app/src/AndroidApps.cpp`): entries made
  from `PackageManager` through the bridge, with their icons written once as PNG files in
  `<home>/.emulationstation/cache/android-apps`. They are launched and forgotten (`android-launch`),
  without a game session.
- The back button reaches SDL as `AC_BACK` and is the B button (`InputManager`). The activity does not
  finish on it.
- The home button, when this app is the home app, starts the activity again with the HOME category
  (`StationActivity.onNewIntent`): it arrives as `AC_HOME`, which closes what is over the views and goes to
  Home, or from Home to what is open (with root) or to the library. If the target SDK goes to 36 or more, the back button needs an `OnBackInvokedCallback` instead
  of `onBackPressed`.

## ROMs folder

Without Retrobox (Android never has it) the list of systems is generated from the folder of the ROMs: one
subfolder per system, with the names of Batocera (`snes`, `megadrive`, `psx`...).

- **Where:** menu > GAME SETTINGS > ROMS FOLDER, or the button of the message that shows when the library is
  empty. On Android it opens the picker of folders of the system (only the internal storage and SD cards can be
  used, as paths: it needs the all files access); elsewhere, the file browser of the frontend.
- **What happens:** the folder is confirmed, `<home>/.emulationstation/es_systems.cfg` is generated and the lists
  of games are loaded again.
- **Changes by hand:** `es_systems.cfg` is written again whenever the folder changes, so the changes go in
  `es_systems_<anything>.cfg` next to it (added over it). Do not name it `es_systems_custom.cfg`: that one
  replaces the whole file. A `es_systems.cfg` that was not generated by the frontend is kept as `es_systems.cfg.bak`.
- **Data of the systems:** `resources/systems_db.xml`, made from the definitions of retrobox-core with
  `python3 tools/make_systems_db.py <retrobox-core checkout>`. A `systems_db.xml` in the configuration folder
  takes precedence over the bundled one. When the app brings newer data, the generated file is made again at startup.
## Launching games

The systems generated from the ROMs folder have one command, `android-emulator`. When a game is started,
`AndroidEmulators` (`es-app/src/AndroidEmulators.cpp`) takes the emulator and the core that the game has (the
ones of retrobox-core, in the same way as the ones of Retrobox) and starts that app with an intent.

- **Catalog:** `resources/android_emulators.xml`. It is keyed by the names of the emulators of retrobox. Each
  `<launch>` is a command of `android-am` (see `AmArguments` in `IntentLauncher.kt`). Several launches of an
  emulator are alternatives: the first one whose app is installed starts (`;;` between them). A
  `android_emulators.xml` in the configuration folder takes precedence over the bundled one.
- **Placeholders:** `%ROMURI%` (the ROM as a `content://` URI), `%ROM%` (the path), `%COREFILE%` (the core as
  RetroArch names the file), `%CORE%` and `%SYSTEM%`.
- **ROM as a URI:** most emulators have no access to all the files, so a value `rom-uri:<path>` is turned into
  `content://org.retrobox.retrostation.rom/<path>` by `RomProvider`. It is not exported: only the started app
  gets read access to that one file (`FLAG_GRANT_READ_URI_PERMISSION`), and only for files under `/storage/`.
- **Emulators:** RetroArch (`com.retroarch.aarch64`, `com.retroarch.ra32`, `com.retroarch`) for the libretro
  cores, with the renames from the names of retrobox to the ones of the cores of RetroArch; PPSSPP, Dolphin,
  Flycast, Redream, Azahar, melonDS, Joey64, Mupen64Plus FZ, NetherSX2/ARMSX2, aPS3e, Eden, Cemu,
  Vita3K and the forks of Winlator.
  The cores of RetroArch have to be installed with its own updater: the frontend cannot know which ones are.
- **Without Android version:** ares, DOSBox, keisho, Ryujinx, ScummVM (standalone), shadPS4, `sh` and umu. They are left
  out of the generated list of emulators, and a system that is left with none (`ports`, `ps4`, `windows_installers`) is
  not in the list. When the default of a system is one of them (`nes`, `snes`, `n64`...), it is the first one that
  remains, or the one of a `<prefer>` of the catalog.
- **PS Vita:** Vita3K starts a game that is installed in it, by its title ID. The file only has to say it: in its name, as
  in Retrobox (`Game [PCSE00000].psvita`), or written in it, as in ES-DE.
- **Windows:** the games are the shortcuts (`.desktop`) that Winlator Cmod (or its forks) and WinNative export for a
  frontend. The original Winlator cannot be started with a game.
- **Choosing another one:** menu > GAME SETTINGS > CONSOLES AND EMULATORS has every system with the emulator that plays it, and the options of a
  system and of a game have it too (`GuiMenu::popSpecificConfigurationGui`). The options that Retrobox's launcher passes on
  to the emulators are not there: on Android there is no launcher (`ApiSystem::hasLauncherSettings`).
- **Time played, and running games:** the emulator runs as another app, so there is no process to follow.
  - With the **usage access** (menu > GENERAL SETTINGS > ANDROID > USAGE ACCESS opens the settings of the system where the user
    gives it; `UsageAccess.kt`), the system tells when the activities of the emulator (its package, taken from the
    intent that started it) were in front. That time, and only that, is added to the time played of the game each
    time the frontend comes back and while it is in front (every 5 seconds). The game stays *running* (it cannot
    be deleted) until the system says that the emulator closed, or another game is started. The type of the
    event for the end of an activity is not in the public list of constants (24): the log (`AndroidEmulators: ...
    was in front ... (events: ...)`) shows which ones the system gives.
    The end of an activity that is already behind another (the first screen of an emulator) is not the end of the game.
  - Without it, the time this app spent behind the emulator counts (SDL's background and foreground events),
    and (without root) the game is over when the frontend is back.
  - A session of less than 10 seconds is not counted: it is a launch that did not work.
  - **Two modes.** Android does not let an app see or end another one, so what the frontend can do depends on root:
    - *Without root* it starts the game and forgets it: nothing marks a game as open in the lists, there is no
      **Now playing** tile or screen and no Resume / Close in the info (`GameSession` sees nothing), the last game
      played is on the **Play again** tile, and the next game is just started. An emulator that keeps its game when it
      is started again would keep it (RetroArch is told to quit when it loses the focus, `-e QUITFOCUS true`, so it
      does not). Pressing a game shows its info first (the setting `GameInfoOnPress` is on by default on Android).
    - *With root*, switched on in the settings (GENERAL SETTINGS > ANDROID > **ROOT MODE**, `AndroidRootMode`, off by default;
      the first time it is used the app asks root with `su -c id`, so the root manager asks the user, and a refusal
      leaves the mode off) the emulator is followed as on the desktop:
      `AndroidEmulators::isOpen` is true while it is open, so the game is marked in the lists, the Now playing
      tile and screen exist, the info of the open game offers Resume and Close, and starting another game asks
      first (QUIT IT AND START THE NEW ONE?). Root is asked for at the start, and again with a launch if it was
      refused (when the device starts, the root manager may not be ready yet).
      - **Open** is to have a process (`ps`, also one with a name of its own, as `package:something`) and a task (`am
        stack list`): Android keeps the process of an app that was closed for a while. It is asked for every 3 s, on a
        thread of its own, and nothing else ends the game: the usage access only counts the time.
      - **Closing** (`am force-stop`) waits until the process is gone (`android-stop`).
      - **Every launch is a fresh one** (`android-fresh`): the emulator that is going to play is closed first if it was
        open, whoever opened it. RetroArch with a game does not take another: up to 1.21 it starts it in the same
        process and hangs, and since 1.22 it closes itself.
      - To see what the frontend sees: `su -c 'ps -A -o NAME | grep retroarch; am stack list'`, and the log
        (`AndroidEmulators: ...`, `Stop ... as root`).
  - The open game is kept in `android_session.txt` (in the user folder of the frontend: system, path, package, launch
    time, seconds counted). The system may end the frontend while the emulator goes on (and the activity ends the
    process when it is destroyed): the next start (`AndroidEmulators::restore`) finds the game again, adds the time the
    emulator was in front meanwhile (read from the usage events since the launch, so nothing is counted twice). Without root, a
    session older than 12 hours is dropped; with root its process says whether it is still open.
  - The play time needs no notification: it comes from the usage events. The one of `KeepAliveService` is for staying in memory (below).
- **Staying there behind a game:** the frontend must be as it was on the way back, and not start again. Three things end it:
  - *Memory.* What is behind a game is among the first to go when it asks for memory (a home app goes after the other apps, but
    it goes). `KeepAliveService`, a foreground service that does nothing, keeps the process among the last ones. Android wants a
    notification for it: it is the most silent one (Android 11 and 12 show it folded; from 13 on it is not seen, as the app does not ask for
    the permission). Behind another app nothing of the frontend runs: SDL stops the main thread, and the watchers are paused.
  - *A second activity.* Android puts the home activity of the system and an activity started any other way in different
    kinds of task and does not reuse one for the other, so the home button would start a second `StationActivity` in the
    process, and SDL hosts one. The icon of the app opens `LaunchActivity`, which starts the frontend as the home button does when it
    is the home app. What is left is `am start`, Run in Android Studio, and making it the home app while it is open: the process is then restarted
    at once (the log says `A second StationActivity ...`), only that time. For development, `android/scripts/restart-as-home.sh` ends the app and presses the home button.
  - *A change of the configuration* that the manifest does not list in `configChanges`: Android would make the activity again.
  - To know which one it was: `adb shell dumpsys activity exit-info org.retrobox.retrostation` (why Android says that each process ended:
    `LOW_MEMORY`, `CRASH_NATIVE`, `SIGNALED`...) and, for a crash, `adb logcat -b crash -d`.
- **Home button:** with this app as the home app, the home button of Android comes back to it from any
  emulator (`StationActivity.onNewIntent`). Menu > GENERAL SETTINGS > ANDROID > HOME APP asks to make it so (the dialog of the
  system, or the settings of the home app when there is none).
- **Changing the catalog:** the generated `es_systems.cfg` is written again when the catalog version changes.

The intents come from the data of ES-DE (MIT license, https://gitlab.com/es-de/emulationstation-de).
