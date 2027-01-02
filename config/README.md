# The consoles and the emulators

What the frontend detects on Android, and who plays it, is three files:

| file | what it says |
|---|---|
| [`resources/systems_db.xml`](../resources/systems_db.xml) | what each console is: the pretty name, the manufacturer, the year, the type, the extensions of its games... It is not written by hand: `tools/make_systems_db.py` takes it from retrobox-core, where a console is described once for the desktop and for Android |
| `systems.xml` | one entry for each console of Android: who plays it, and what is different here |
| `emulators.xml` | one entry for each emulator: the label and the command that starts it |

**They are not written on the device**: they travel compiled into the app (`es-app/CMakeLists.txt` reads them at
build time, see `StockConfig.h.in`) and they are the default, always there. What is added, changed or taken out goes
to the folders of drop-ins, and that is what is read over them:

    retrostation/config/systems.xml.d/*.xml
    retrostation/config/emulators.xml.d/*.xml

`retrostation` is the folder of the app in the storage of the device
(`Android/data/org.retrobox.retrostation/files/retrostation`): the drop-ins are there, and nowhere else.

The easy way to write them is the frontend itself: **GAME SETTINGS > CONSOLES AND EMULATORS** (Android only),
which has the two lists (a tab for the consoles and one for the emulators) and writes one file for each entry
that is added, changed or taken out. A file written by hand is read the same way.

In the window of a console, the emulators that it offers are marked in a list of all of them (the ones of the
app, the ones of the drop-ins and the ones that were added there), and the default one is chosen from the ones
that are marked. A console that offers none cannot be saved: it would have nothing to start its games with.

## A console

```xml
<system name="snes" emulators="snes9x_libretro bsnes_libretro"/>
```

That is all when retrobox-core has the console. One that it does not have says everything:

```xml
<system name="ngage" fullname="N-Gage" manufacturer="Nokia" release="2003" hardware="portable" extension=".json" emulators="eka2l1"/>
```

| field | what it is |
|---|---|
| `name` | **the folder of its games**, with the names that Batocera uses (`snes`, `megadrive`, `psx`...). It is what tells one console from another |
| `emulators` | who plays it |
| `default` | the emulator that is used when nothing was chosen (the first of the list when it is not there) |
| `fullname` | the pretty name (the folder when it is not there) |
| `manufacturer` | `Nintendo` |
| `release` | the year of its launch |
| `hardware` | `console`, `portable`, `computer` or `arcade` |
| `extension` | what its games can be: only the files that end like this are games |
| `platform` | for the scrapers (the folder when it is not there) |
| `theme` | the folder of its theme (the folder when it is not there) |
| `group` | the systems that are shown together |

Music, videos and pictures of a console go beside its folder of games (downloaded, or in `music/`, `videos/`
and `images/` inside it).

## An emulator

```xml
<emulator>
	<name>dolphin</name>
	<label>Dolphin</label>
	<command>android-am start -n org.dolphinemu.dolphinemu/.ui.main.TvMainActivity -a android.intent.action.MAIN -c android.intent.category.LEANBACK_LAUNCHER -e AutoStartFile %ROMURI%</command>
</emulator>
```

**There is no emulator and core**: an emulator is one thing, and each libretro core is an emulator of its own,
with the name of the core (`snes9x_libretro`, `genesis_plus_gx_libretro`, `mgba_libretro`...). A core needs no
entry: RetroArch is started the same way with all of them, so its name is enough to put it in a console.

The command is the one of `<libretro>`, once at the top of `emulators.xml`, where `%CORE%` is that name. A drop-in can
have a `<libretro>` too, to start RetroArch in another way. `<core>` is only what `%CORE%` is replaced with, so an
emulator with a `<command>` of its own can use it too.

`<command>` is a command of the shell tool `am` (`am start ...`): the page of an emulator says what to write,
and it can be copied from there. What a command can use:

| | |
|---|---|
| `%ROM%` | the path of the game |
| `%ROMURI%` | the game as a `content://` address of this app: the access is given to the emulator that is started, for that file only (most emulators cannot read the whole folder) |
| `%ROMDOCUMENT%` | the same, but as the document that the file picker of Android gives, with access to the other files of its folder (for the emulators that only take those, as Flycast, or if the games of several files do not start) |
| `%TITLEID%` | the title ID of a game of PS Vita (`PCSE00000`), which its emulator starts |
| `%ROMTARGET%` | the target of a game of ScummVM: the first line of its file, which is how the app of ScummVM knows it |
| `%SYSTEM%` | the folder of the console (for the emulators that take one) |

`--min-version N` is not of `am`: the command is only for an app whose version code is that one or later.

When the game that is started is the same as the last time, `--activity-clear-task` and `--activity-clear-top` are left out: if
the emulator still has it open, it goes on with it.

Several commands separated by ` ;; ` are tried in order, and the first one whose app is installed is the one
that starts. That is only for the 64 bit, 32 bit and store builds of RetroArch, and for an app that has more than one
activity: any other package is an emulator of its own, even a fork or a paid build of another one.

`-e QUITFOCUS true` tells RetroArch to close itself when it loses the focus, which is how a game ends without root. With
root it is taken out of the command: RetroArch stays open behind the frontend, and it is resumed.

### Installing it

An emulator is offered to be installed when it is missing, and to be updated when L1+R1 are held as one of its games starts, if
the app that its command starts has an `<apk>`:

```xml
<apk package="com.retroarch.aarch64" name="RetroArch" abi="arm64-v8a">https://buildbot.libretro.com/nightly/android/RetroArch_aarch64.apk</apk>
```

`name` is what is shown, and `abi` the devices that it is for (all of them without it). For now only RetroArch has them, from its
nightly builds. Android checks that the APK is of that app, and signed by the same people than the one that is installed.

## What is taken out

An entry that is taken out from the frontend is **not deleted from the file**: it is left with its name and
`<deleted>true</deleted>`, which is what keeps it out of what is read. Writing it again with its fields brings it
back (and taking the file away brings back the one of the app).

```xml
<system>
	<name>switch</name>
	<deleted>true</deleted>
</system>
```

## What is read, and in which order

1. the ones of stock, compiled into the app (they are the default, and they cannot be lost)
2. every `.xml` of `systems.xml.d` and of `emulators.xml.d`, the one whose file name comes first in alphabetical
   order last, so that it is the one that wins (`00-mine.xml` beats `mine.xml`)

A **console** in a drop-in changes only what it says, so this is enough to choose another default emulator:

```xml
<system name="snes" default="bsnes_libretro"/>
```

An `emulators` that is written is the whole list, and a field that is written empty empties it. The frontend writes
only what is different from what is under its file, so a console gets what a new version of the app brings for the
rest. An **emulator** in a drop-in is the entry whole.

Changing the folder (`name`) of a console from the frontend writes it under the new name, takes away the file of the
old one, and marks the old name as deleted when the app has a console with it. The games, their media and their
settings stay where they were: the folder of the games has to be renamed by hand.

A console that names an emulator that is not in `emulators.xml` (or one that was taken out) is
left out, and the log says why; a console without emulators does not exist for the frontend.

A file that cannot be read is left out with the line of the log that says it, and the consoles of the others (and
the ones of the app) are still there: nothing is ever said to the person with a message, and the frontend never
ends without its consoles.

The files are read at the start, and again when the lists of games are read again (the refresh of the game lists,
and leaving the screen of the consoles and of the emulators): a change applies there, as an edit of
`es_systems.cfg` does on the desktop.

## What is not here, on purpose

The consoles that are not in `systems.xml` are not detected. What is out, on purpose:

- the ports and the game engines (`ports`, `prboom`, `bennugd`, `lutro`, `pico8`, `solarus`, `easyrpg`...), except for
  ScummVM
- PS4, Switch 2 and the installers of Windows (no emulator plays them on Android)
- the systems of Android itself: its apps (`android`, `androidapps`) and the apps that are marked as games are a
  page of their own, with nothing to configure here

They can be added in a drop-in, as long as their emulator is in `emulators.xml` (or in another drop-in).

A console offers every core that RetroArch has for Android (64 bits) and that says that it plays it. The default is the
one that is marked: the others are there for who prefers them. The ones that libretro marks as experimental are out,
except for `play` and `bsnes_cplusplus98`.

## The ones that start in their own way

| console | its games |
|---|---|
| `scummvm` | `.scummvm` files. The app is told the game with `%ROMTARGET%`, the first line of the file; the core reads the file |
| `windows` | the shortcuts (`.desktop`) that the forks of Winlator export for a frontend |
| `psvita` | the game is installed in Vita3K, and the file only says which one it is (`%TITLEID%`) |
| `j2me` | `.jar` files. The app installs the game the first time. After that JL-Mod starts it, and J2ME Loader asks before |
| `ngage`, `symbian` | the game is installed in EKA2L1. The file is the `.json` that it makes: hold the game, *Create launch file* |

DraStic does not open compressed games: the ones of `nds` have to be `.nds` for it.

## Changing which emulator plays a console, or one of its games

What is here is the default, not a lock. The emulator of a **console** is kept with the console: choosing it in the
menu of the system is the same as choosing it in the window of the console, and it is written in
`systems.xml.d/<name>.xml`. One **game** can still use another emulator, from its options (GAME SETTINGS or the menu
of the game). Only the emulators that the console offers are offered in both places.
