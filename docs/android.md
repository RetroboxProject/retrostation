# Retrostation on Android

It works by itself: it needs nothing of Retrobox. It was made for a Nintendo Switch with Android, and works in any
device with Android 11 or later.

## Starting

1. Install the APK of the [last release](https://github.com/RetroboxProject/retrostation/releases/latest).
2. The first start lists the permissions that it needs, and asks for the folder of your games and for one for its
   music, themes and wallpapers. They can be in the internal storage or in an SD card.
3. If you want it as the home screen, choose it there (*Home app*). The home button then always comes back to it.

All of this is later in *General settings > Permissions and folders*. The updates are in *Downloads*.

## The games

The folder has a folder for each system, with the names that Batocera uses: `snes`, `megadrive`, `psx`...

The emulators are apps, and you install them. Retrostation knows RetroArch, PPSSPP, Dolphin, Flycast, Redream, Azahar,
melonDS, Joey64, Mupen64Plus FZ, NetherSX2, ARMSX2, aPS3e, Eden, Cemu, Vita3K and the forks of Winlator. *Game settings >
Consoles and emulators* says which one plays each system, and changes it.

- **RetroArch's cores** are downloaded in RetroArch itself. Retrostation cannot know which ones it has.
- **PS Vita:** the game has to be installed in Vita3K. The file only says which one it is, by its name:
  `Game [PCSE00000].psvita`.
- **Windows:** the games are the shortcuts (`.desktop`) that Winlator Cmod or WinNative export for a frontend.

The other apps of the device are in the drawer of Home, and any of them can be a tile, as well as Android's widgets.

## The optional permissions

- **Usage access** counts how long you play each game. Without it, what counts is the time that Retrostation is behind.
- **Root mode**, for the devices that have root, knows when a game is open: Home shows it, and it can be resumed or
  closed from there, as in Linux. Without it, a game is started and forgotten.
- **Power menu**, to turn the device off or restart it from Home. Android calls it an accessibility service.

## If something fails

- **It starts again when you come back from a game:** Android closed it to have more memory for the game. Its
  notification is there to avoid it: do not turn it off.
- **A game does not start:** start the emulator by itself first; most of them ask something the first time.
- `adb logcat -s RetroStation` shows the log, and
  `adb shell dumpsys activity exit-info org.retrobox.retrostation` why Android closed it.

## Changing the systems and the emulators

In the folder of its settings, which can only be seen with root (`/data/data/org.retrobox.retrostation/files/home/.emulationstation`):

- `es_systems_<name>.cfg` adds systems or changes them. `es_systems.cfg` is written again when the folder of the games
  changes, so do not edit that one.
- `android_emulators.xml` replaces [the list of emulators](../resources/android_emulators.xml), which says how each app is
  started.

## Inside

To build it, see [building.md](building.md#android).

EmulationStation is a library in C++ (`libmain.so`) that SDL runs inside an Android activity. What only Android can do
is in Kotlin:

| | |
| --- | --- |
| `StationActivity.kt` | The activity, with SDL |
| `LaunchActivity.kt` | What the icon opens. It starts the other one as the home button does, as SDL cannot have two |
| `Bridge.kt` | What C++ calls. Its other side is `es-core/src/platform/android/AndroidBridge.cpp` |
| `AppCatalog.kt`, `WidgetHost.kt` | The installed apps with their icons, and the widgets |
| `IntentLauncher.kt` | Starts apps and emulators |
| `RomProvider.kt` | Gives an emulator access to one game, when it cannot read the folder |
| `UsageAccess.kt`, `RootShell.kt` | When an emulator is in front, and which one is open |
| `KeepAliveService.kt` | The notification that keeps it in memory |
| `ResourceInstaller.kt` | Unpacks the pictures, sounds and fonts of the APK |

**The systems** are the ones of retrobox-core, which this turns into `resources/systems_db.xml`:

```bash
python3 tools/make_systems_db.py <checkout of retrobox-core>
```

**The emulators** are in `resources/android_emulators.xml`, by their name in Retrobox. Each `<launch>` has the options of
`am start`, so what the page of an emulator says for it can be copied. When an emulator has several, the first one whose
app is installed is used. The file explains the rest.

**With root**, a game is open while its emulator has a process and a task, which is looked at every 3 seconds. An emulator
that was already open is closed before it gets another game, because RetroArch hangs if not. The open game is written in
`android_session.txt`, in case Android closes Retrostation meanwhile.

**What it does not have**, because it makes no sense there or lacks a library: screensavers, the page to configure it from
a phone, and RomM.

How each emulator is started was taken from [ES-DE](https://gitlab.com/es-de/emulationstation-de) (MIT license).
