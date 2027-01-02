# The consoles and the emulators

What each console is, and who plays it, is said once, in
[retrobox-core](https://github.com/RetroboxProject/retrobox-core): one YAML file for each system (`share/systems`) and
for each emulator (`share/emulator_defs`). Retrostation reads **the catalog**, which is all of them in one file.

- **With Retrobox**, it makes it each time that it starts, with your changes in `~/.config/retrobox`. Nothing of this page is
  needed: see [its own](https://github.com/RetroboxProject/retrobox-core/blob/main/docs/configuration.md).
- **Without it, and on Android**, it is the one that the CI of retrobox-core publishes when something changes.

The app brings a copy (`resources/catalog.xml`) and looks for a newer one when it starts, which is used from the next time
that the games are read. **Update gamelists** looks for it too, and uses it there (without waiting for the network more than
a few seconds). `CatalogUrl`, in `es_settings.cfg`, is where it is downloaded from: empty, to not do it.

To change something for everyone, change it in retrobox-core. To have it only on your device, use your own files.

## Your own files

They go in the data folder (`~/.local/share/retrostation`; on Android `/sdcard/retrostation`, or the one that you chose), each
one with the name of what it is about:

    systems/<console>.yaml
    emulator_defs/<emulator>.yaml      (only on Android)

On Android, **Game settings > Consoles and emulators** writes these same files, so most of the time you do not need to. The games are
read again once when you leave that page, if you changed something. If you put a file there by hand, use **Update gamelists**.

They are the same ones of retrobox-core, and of `~/.config/retrobox` on a desktop with Retrobox: the same file works in both. A new console:

```yaml
sonichacks:
  fullname: Sonic hacks
  manufacturer: Sega
  release: 1991
  hardware: console
  extension: [.md, .bin, .zip]
  platform: megadrive
  theme: megadrive
  android: [genesis_plus_gx_libretro, picodrive_libretro]                          # on Android
  command: retroarch -L /usr/lib/libretro/picodrive_libretro.so %ROM%             # on a desktop without Retrobox
```

To change one that is there, write only what is different:

```yaml
snes:
  android_default: bsnes_libretro
```

**Without the file, the console is again as it came.** To hide one:

```yaml
switch:
  deleted: true
```

Deleting it from the page does this; one that you added is deleted with its file. The games are never touched.

| field | what it is |
|---|---|
| (the name) | the folder of its games, with the names of Batocera (`snes`, `megadrive`, `psx`...) |
| `android` | who plays it, the default first |
| `android_default` | the default, to change it without writing the whole list |
| `fullname`, `manufacturer`, `release` | the pretty name, the maker and the year |
| `hardware` | `console`, `portable`, `computer` or `arcade` |
| `extension` | what its games can be: only the files that end like this are games |
| `android_extension` | the same, when on Android they are others |
| `platform` | for the scrapers (the name when it is not there) |
| `theme` | the folder of its theme (the name when it is not there) |
| `group` | the systems that are shown together |
| `command` | what opens its games on a desktop without Retrobox ([how](#on-a-desktop-without-retrobox)) |
| `path` | the folder of its games there, if it is not the one of its name: it can start with `~`, `{roms}` or `{data}` |

`default` and `emulators` are for the desktop. A field with `null` is emptied. A file that cannot be read is left out, and
the log says why.

## On a desktop without Retrobox

Choose the folder of your games in **Game settings > ROMs folder**: each console has one inside it, with its name. The
consoles of the catalog are started with `retrobox-launch`, which is of Retrobox, so each one that you use needs a file with
its `command`. It opens all its games, in the place of the emulators of the catalog:

```yaml
snes:
  command: retroarch -L /usr/lib/libretro/snes9x_libretro.so %ROM%
```

| In the command | |
|---|---|
| `%ROM%` | The game, ready for the shell |
| `%ROM_RAW%` | The game, as it is |
| `%BASENAME%` | Its name without folder nor extension |
| `%SYSTEM%`, `%EMULATOR%`, `%CORE%` | The system, and the emulator and core chosen |
| `%GAMENAME%`, `%SYSTEMNAME%` | Their names, as they are shown |
| `%CONTROLLERSCONFIG%` | The controllers of each player |
| `%HOME%` | The home folder |

## An emulator (Android)

```yaml
dolphin:
  android:
    label: Dolphin
    command: android-am start -n org.dolphinemu.dolphinemu/.ui.main.TvMainActivity -a android.intent.action.MAIN -e AutoStartFile %ROMURI%
```

What is out of `android` is for the desktop: the options of its games in the menu of Retrobox. The rest is as in a console:
write only what changes, and `deleted: true` to hide it.

**There is no emulator and core**: each libretro core is an emulator, with its name and `_libretro` (`snes9x_libretro`), and
it needs no entry. To start all of them in another way, write the `command` of `libretro`; for one alone, the one of
`<core>_libretro`.

What a command can use:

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

A `command` can be a list: the first one whose app is installed is the one that starts. That is only for the builds of RetroArch,
and for an app that has more than one activity: any other package is an emulator of its own, even a fork.

`-e QUITFOCUS true` tells RetroArch to close itself when it loses the focus, which is how a game ends without root. With
root it is taken out of the command: RetroArch stays open behind the frontend, and it is resumed.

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
`systems/<name>.yaml`. One **game** can still use another emulator, from its options (GAME SETTINGS or the menu
of the game). Only the emulators that the console offers are offered in both places.
