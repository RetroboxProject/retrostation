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

Which consoles are detected, and how each emulator is started, is in two files of the repository,
[`config/systems.yml`](../config/systems.yml) and [`config/emulators.yml`](../config/emulators.yml), with a folder of
drop-ins beside each one ([`config/README.md`](../config/README.md) has the whole format and the precedence). They travel
compiled into `libmain.so`, and they are the only thing that has to be edited to add, change or take out a console or an
emulator.

The app writes them in `config/`, inside its own folder of the storage of the device: `retrostation`, which is
`/sdcard/retrostation` for the versions that were given access to all the files and, otherwise, inside the external
folder of the app (`Android/data/org.retrobox.retrostation/files/retrostation`). No root is needed: it is a folder like
the one of the games.

    retrostation/
        config/systems.yml            written by the app, from the ones of stock
        config/systems.yml.d/*.yml    over it (and over the base file)
        config/consoles.yml.d/*.yml   the same, with the other name
        config/emulators.yml          written by the app
        config/emulators.yml.d/*.yml
        tiles/, home/                 what the frontend makes for itself
        themes/, music/, wallpapers/  the data (or the folder that is chosen for it)

The settings stay out of it: `es_settings.cfg`, `es_systems.cfg` (the one that is made from the files above), the log and
the saves are in the private storage of the app (`/data/data/<package>/files/home/.emulationstation`), where no file
manager gets. They are the ones of the frontend, not the ones of the person.

They are written when they are not there (a new installation, or a file that was deleted), when the one that is there is
of an older version of the app, and when what is there does not give a single console or a single emulator. Nothing is
shown about it: the frontend always starts with the consoles of stock. That is why the changes of your own go in a `.d`
folder, and not in the base file: the base file is the one that the app writes.

The drop-in whose file name comes first in alphabetical order is the one that wins, and a tree written as `null` takes
that console or that emulator out. The files are read at the start and every time the lists of games are read again, so
**Update gamelists** in the menu is what applies an edit, an addition or a deletion; `es_systems.cfg` is made again from
them when they changed, and it is not edited by hand (the changes of your own go in `es_systems_<name>.cfg`, which is
added over it).

Which emulator plays a console, and which one plays one of its games, is still chosen in the frontend (*Game settings >
Consoles and emulators*, and the options of a game): what the files say is the default, and the choice is saved where it
always was.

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
| `Storage.kt` | The folders of the app: the private one of the settings, and `retrostation` in the storage |

**The systems and the emulators** are the ones of [`config/`](../config/README.md): `systems.yml` has one tree for each
console, with the name of its folder in Batocera, and `emulators.yml` one for each emulator, with what is needed to start
it (the package and the activity, how the game is given to it, the extras). The list of systems of the frontend
(`es_systems.cfg`) is made from them at the start (`RomsFolder.cpp`), with the emulators that can be started here and the
default of each console marked.

They are read by `es-app/src/systems/` (`Yaml.cpp` is the reader, `SystemsConfig.cpp` the merge of the layers and the
commands, `SystemsConfigFiles.cpp` where the files are, and what writes the ones of stock that are not there). The two
files of `config/` travel compiled into `libmain.so` (CMake reads them into `StockConfig.h` when the app is built), which
is what a device that lost them gets back. `tests/systems-config.sh` checks the files and that regeneration:

```bash
tests/systems-config.sh
```

The desktop build still makes `es_systems.cfg` from the systems of retrobox-core, which is what
`resources/systems_db.xml` is (`tools/make_systems_db.py` writes it); on Android there is no retrobox-core, and the
files of `config/` are what says what a system is.

**With root**, a game is open while its emulator has a process and a task, which is looked at every 3 seconds. An emulator
that was already open is closed before it gets another game, because RetroArch hangs if not. The open game is written in
`android_session.txt`, in case Android closes Retrostation meanwhile.

**What it does not have**, because it makes no sense there or lacks a library: screensavers, the page to configure it from
a phone, and RomM.

How each emulator is started was taken from [ES-DE](https://gitlab.com/es-de/emulationstation-de) (MIT license).

The consoles of `config/systems.yml` were taken from the definitions of retrobox-core, without the ones that are not a
console: the arcade boards, the computers, Windows, ScummVM and the systems of Android itself (which have their own page:
the apps, and the ones that are marked as games).
