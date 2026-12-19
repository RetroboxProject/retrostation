# RetroStation on Android

RetroStation as a **home screen** for Android 11+ (API 30), aimed at the Nintendo Switch
(Switchroot Android / LineageOS) but meant to run on any Android device. The app drawer of the
desktop version (`apps`, `webapps`, `linuxapps`) becomes the list of the installed Android apps.

**Status: walking skeleton.** The project builds an APK that is a real home app and runs SDL, but
it does **not** contain EmulationStation yet. `station_main.cpp` is a throw-away grid of the
installed apps. It proves the pieces the port depends on (see "What the skeleton proves").

## Build

1. Install Android Studio. On Debian, `scripts/install-android-studio.sh` of this folder does it.
2. Open the `android/` folder (not the repo root) in Android Studio.
3. On the first sync, accept the SDK platform 35, the NDK and CMake 3.22.1 when it offers them.
   The sync also clones SDL2 into `android/third_party/SDL2` (`scripts/fetch-sdl.sh`, needs `git`).
4. Run it on a device or the emulator (x86_64 image), or build an APK with Build > Build APK.
5. To use it as the home screen: Settings > Apps > Default apps > Home app > RetroStation.

Files live in `/sdcard/RetroStation` once "all files access" is granted (the app opens that
settings page once), and in `/sdcard/Android/data/org.retrobox.retrostation/files` before that.

## Layout

| Path | What it is |
| --- | --- |
| `app/src/main/AndroidManifest.xml` | `HOME` + `DEFAULT` + `LAUNCHER` intent filter, package visibility (`<queries>`), storage permission |
| `.../StationActivity.kt` | `SDLActivity` subclass. Passes `--home <dir>` to `SDL_main()`, syncs the app list **before** the native code starts |
| `.../AppCatalog.kt` | Writes one `<Label>.androidapp` stub and one `images/<Label>-image.png` icon per launcher app into `<root>/roms/apps` |
| `.../IntentLauncher.kt` | Runs `android-launch` and `android-am` commands as Intents (no shell involved) |
| `.../Bridge.kt` | The static entry point that C++ calls through JNI |
| `.../Storage.kt` | Root folder and the all files access request |
| `app/src/main/cpp/` | CMake project (SDL2 from source + `libmain.so`) and the skeleton's `station_main.cpp` |
| `../es-core/src/platform/android/AndroidBridge.*` | C++ side of the bridge (`JNI_OnLoad`, `AndroidBridge::run()`) |
| `../es-core/src/utils/Platform.cpp` | `ProcessStartInfo::run()` hands `android-*` commands to the bridge (`#ifdef __ANDROID__` only) |

## How an app is shown and launched

The existing code is reused instead of adding an Android-only list: the `apps` system is a folder
of files, so Android writes the files.

```
AppCatalog.sync()                  PackageManager (launcher activities)
  <root>/roms/apps/Foo.androidapp  ->  "com.foo/.MainActivity"
  <root>/roms/apps/images/Foo-image.png
        |
EmulationStation  (system "apps", extension .androidapp, theme art as usual)
        |  <command>android-launch %ROM%</command>
Utils::Platform::ProcessStartInfo::run()
        |  AndroidBridge::isAndroidCommand()
AndroidBridge::run()  --JNI-->  Bridge.run()  -->  IntentLauncher  -->  startActivity()
```

Example entry for the system list (not wired yet, see milestone 2):

```xml
<system>
  <name>apps</name>
  <fullname>Apps</fullname>
  <path>/sdcard/RetroStation/roms/apps</path>
  <extension>.androidapp</extension>
  <command>android-launch %ROM%</command>
  <platform>apps</platform>
  <theme>apps</theme>
</system>
```

### Commands

* `android-launch <stub>`: starts the activity written in the stub.
* `android-am start <options>`: the options of `am start`, so launch lines from emulator
  documentation work as they are. Supported: `-a -d -t -c -p -n -f`, `-e/--es --esn --ez --ei --el
  --ef --esa --eu`, the `--activity-*` flags, `-W/-D` (ignored) and a trailing URI. Anything else
  fails the launch and logs why (`adb logcat -s RetroStation`).

```
android-am start -n com.retroarch/.browser.retroactivity.RetroActivityFuture
    -e ROM %ROM% -e LIBRETRO /data/data/com.retroarch/cores/snes9x_libretro_android.so
    -e CONFIGFILE /storage/emulated/0/RetroArch/retroarch.cfg --activity-clear-top
```

The launch **does not wait**: `run()` returns 0 as soon as the activity is started (Android has no
child process to wait for). The caller must not treat that as "the game ended" (milestone 3).

## What the skeleton proves

* The app is offered as a home app, and SDL runs inside it (`adb logcat -s SDL RetroStation`).
* `--home` reaches `main()`, as on the desktop.
* The stubs and icons written by Kotlin are read by C++, PNGs through `stb_image`.
* A controller (D-pad + A), a keyboard (arrows + Enter) or a touch picks an app and starts it
  through the same `AndroidBridge::run()` that EmulationStation will use.
* Going to the background and back reloads the textures (`SDL_APP_DIDENTERFOREGROUND`,
  `SDL_RENDER_DEVICE_RESET`).

## Milestones

1. **Skeleton** (this folder).
2. **Build EmulationStation into `libmain.so`.** Drop `station_main.cpp` and compile `es-core` and
   `es-app` with `-DGLES3`. Known blockers: FreeImage (`ImageIO.cpp`, `TextureData.cpp`; stb_image is
   already in the tree), libVLC (`VideoVlcComponent`: build without video first), CURL (needs a TLS
   build), SDL2_mixer, FreeType, and the Linux-only optional parts (CEC, ALSA, udev, PulseAudio) off.
   Wire the `apps` system above and an `es_systems.xml` for Android.
3. **Launch lifecycle.** `GameSession` follows a child process (`spawn`/`waitpid`) and Home mode is
   Linux only. On Android a session starts at `android-*` launch and ends when the activity comes
   back to the front (`SDL_APP_WILLENTERFOREGROUND`). `ProcessStartInfo::spawn()` also runs
   `/bin/sh`, which is `/system/bin/sh` here.
4. **Live app list.** A `PACKAGE_ADDED/REMOVED/REPLACED` receiver calls `AppCatalog.sync()` and
   reloads the `apps` system. `AppsView::appSystems()` loses `webapps` and `linuxapps` on Android.
5. **Home behaviour.** Home/Back semantics, wallpaper handling, first-run flow for storage access,
   launcher icon, testing on Switchroot (Android 11 beta and LineageOS 21).

## Not verified yet

The C++ files were syntax-checked against the real SDL2 and JNI headers, and `fetch-sdl.sh` was run.
The Gradle project and the Kotlin files were **not** compiled when this was written (no Android SDK
at hand): expect small fixes on the first sync.
