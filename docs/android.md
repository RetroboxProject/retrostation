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
melonDS, DraStic, Joey64, M64Plus FZ, NetherSX2, ARMSX2, aPS3e, Eden, Cemu, Vita3K, ScummVM, JL-Mod, J2ME Loader,
EKA2L1 and the forks of Winlator. *Game settings > Consoles and emulators* says which one plays each system, and changes it.

- **RetroArch** is offered to be installed when it is missing. Hold L1+R1 as one of its games starts to update it. It is the
  nightly build of libretro: the one of another store has to be uninstalled first.
- **RetroArch's cores** are downloaded in RetroArch itself. Retrostation cannot know which ones it has.
- **PS Vita:** the game has to be installed in Vita3K. The file only says which one it is, by its name:
  `Game [PCSE00000].psvita`.
- **Windows:** the games are the shortcuts (`.desktop`) that Winlator Cmod or WinNative export for a frontend.
- **N-Gage and Symbian:** the game has to be installed in EKA2L1. Hold it there, choose *Create launch file*, and save the
  `.json` in `ngage` or `symbian`.
- **J2ME:** the `.jar` is installed in the emulator the first time. JL-Mod starts it by itself after that; J2ME Loader asks.

The other apps of the device are in the drawer of Home, and any of them can be a tile, as well as Android's widgets.

A game that is still open is not known, but if it is the one that you start again, its emulator goes on with it: RetroArch (the
builds of libretro since January 2026), PPSSPP and the ones that take the games as they do.

## The optional permissions

- **Notifications** shows how downloads, scraping and indexing go among the ones of Android (with a sound when one
  starts), and tells when they end if another app is in front. Without it, or with *Downloads in the notifications of
  Android* off (in the settings of the interface), the progress is drawn on the screen.
- **Usage access** counts how long you play each game. Without it, what counts is the time that Retrostation is behind.
- **See what is open** is for *Detect the open game*, which is experimental and off: it is in *General settings > Frontend
  developer options* (they appear after pressing seven times the version in *About*). With it, Home shows the game that is
  open, to go back to it. It does not need root, but Android has no screen to give the permission: connect the device to a
  computer with adb and run this once (it stays until the app is uninstalled).
  Without root Android does not let a game be closed from here, so there is no way to in the frontend.

  ```bash
  adb shell pm grant org.retrobox.retrostation android.permission.DUMP
  adb shell pm grant org.retrobox.retrostation android.permission.PACKAGE_USAGE_STATS
  ```
- **Root mode**, for the devices that have root, knows when a game is open: Home shows it, and it can be resumed or
  closed from there, as in Linux. Without it, a game is started and forgotten.
- **Stay open and power menu**: Android keeps Retrostation in memory behind a game, with no notification, and Home can turn
  the device off or restart it. Android calls it an accessibility service.

## If something fails

- **It starts again when you come back from a game:** Android closed it to have more memory for the game. Turn *Stay open and
  power menu* on (see above) or, without it, leave its *Home screen* notifications allowed: one is shown while another app is in
  front.
- **A game does not start:** start the emulator by itself first; most of them ask something the first time.
- `adb logcat -s RetroStation` shows the log, and
  `adb shell dumpsys activity exit-info org.retrobox.retrostation` why Android closed it.

## Changing the systems and the emulators

Which consoles are detected, and how each emulator is started, is in two files of the repository (what a console is
comes from retrobox-core, in [`resources/systems_db.xml`](../resources/systems_db.xml)),
[`config/systems.xml`](../config/systems.xml) and [`config/emulators.xml`](../config/emulators.xml), with a folder of
drop-ins beside each one ([`config/README.md`](../config/README.md) has the whole format and the precedence). They travel
compiled into `libmain.so`, and they are the only thing that has to be edited to add, change or take out a console or an
emulator.

**They are not written on the device**: they are the default that the drop-ins are read over, and the drop-ins are the ones
that live in the folder of the app, inside the external folder of it, and nowhere else:

    Android/data/org.retrobox.retrostation/files/retrostation/
        config/systems.xml.d/*.xml      the consoles added, changed or taken out
        config/emulators.xml.d/*.xml    the emulators
        home/tiles/                     what the frontend makes for itself
    /sdcard/retrostation/               the data: themes/, music/, wallpapers/ and media/<console>/, the pictures it
                                        scrapes (or the folder that is chosen for it)

The settings stay out of it: `es_settings.cfg`, `es_systems.cfg` (the one that is made from the files above), the log and
the saves are in the private storage of the app (`/data/data/<package>/files/home/.emulationstation`), where no file
manager gets. They are the ones of the frontend, not the ones of the person.

The folders of the drop-ins are made when they are not there, with a `README.md` that says what goes in them, and the files
of stock are never written: nothing that is deleted in the device can lose the consoles, and there is nothing that says
"this file is of the app" (there is no file of the app).

The easy way to change them is the frontend: **Game settings > Consoles and emulators** is a page with the two lists (a tab
for the consoles and one for the emulators) and opens a window with the fields of an entry. The emulators that a console
offers are marked in a list of all of them, and the one that plays it by default is chosen from those that are marked. It
asks before taking anything out, and what is taken out is left with `<deleted>true</deleted>` and its name, so it can be
brought back by writing it again. It writes one file for each entry, in the folder of its drop-ins.

A file written by hand is read the same way: the drop-in whose file name comes first in alphabetical order is the one that
wins, and what it writes is the entry whole (it is not joined with the one it replaces). The files are read at the start and
every time the lists of games are read again, so **Update gamelists** in the menu (and leaving that page) is what applies an
edit, an addition or a deletion; `es_systems.cfg` is made again from them when they changed, and it is not edited by hand
(the changes of your own go in `es_systems_<name>.cfg`, which is added over it).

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
| `RomProvider.kt`, `RomDocuments.kt` | Give an emulator access to one game, when it cannot read the folder: as an address, or as a document |
| `UsageAccess.kt`, `RunningApps.kt`, `RootShell.kt` | When an emulator is in front, and which one is open |
| `KeepAliveService.kt` | What keeps it in memory while another app is in front |
| `Notices.kt` | The notifications of the downloads and the other tasks |
| `ResourceInstaller.kt` | Unpacks the pictures, sounds and fonts of the APK |
| `Storage.kt` | The folders of the app: the private one of the settings, and `retrostation` in the storage |

**The systems and the emulators** are the ones of [`config/`](../config/README.md): `systems.xml` has one entry for each
console, with the name of its folder in Batocera, and `emulators.xml` one for each emulator, with the command that starts
it (an `am start` line, with `%ROM%`, `%ROMURI%`, `%ROMDOCUMENT%`, `%TITLEID%`, `%ROMTARGET%` and `%SYSTEM%`, and the alternatives of the 32 and 64 bit
builds separated by ` ;; `). There is no emulator and core: each libretro core is an emulator of its own, with the name of
the core (`snes9x_libretro`). The list of systems of the frontend (`es_systems.cfg`) is made from them at the start
(`RomsFolder.cpp`), with the emulators of each console and its default first.

They are read by `es-app/src/systems/` (`SystemsConfig.cpp` is the reader of the XML and what the layers say over each
other, `SystemsConfigFiles.cpp` where the files are and what writes the drop-ins, and `GuiConsolesAndEmulators.cpp` the page
that edits them). The files travel compiled into `libmain.so` (CMake reads them into `StockConfig.h` when
the app is built). `tests/systems-config.sh` checks them and what the drop-ins do over them:

```bash
tests/systems-config.sh
```

What a system is (its name, its maker, its extensions...) is said once, in retrobox-core: `resources/systems_db.xml` is
written from it by `tools/make_systems_db.py`, which has to be run when a system changes there. The desktop makes
`es_systems.cfg` from it alone when there is no Retrobox, and on Android `config/systems.xml` adds who plays each one.

**With root, or the permission to see what is open**, a game is open while its emulator has a process and a task, which is looked at every 3 seconds. With root, an emulator
that was already open is closed before it gets another game, because RetroArch hangs if not. The open game is written in
`android_session.txt`, in case Android closes Retrostation meanwhile.

**What it does not have**, because it makes no sense there or lacks a library: screensavers, the page to configure it from
a phone, and RomM.

How each emulator is started was taken from [ES-DE](https://gitlab.com/es-de/emulationstation-de) (MIT license).

The consoles of `config/systems.xml` are the ones of retrobox-core, without the ports, the game engines
(except for ScummVM) and the systems of Android itself, which have their own page. J2ME, N-Gage and Symbian are only here.
