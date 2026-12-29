# The consoles and the emulators

Two files say what the frontend knows about the systems: which consoles it detects, and how each
emulator is started on Android.

| | |
| --- | --- |
| `systems.yml` | one tree for each console: the pretty name, the manufacturer, the year, the type, the extensions of its games and the emulators that play it |
| `emulators.yml` | one tree for each emulator: the package and the activity that are called, how the game is handed to it, and the extras of the intent |

Both have a folder for drop-ins beside them, `systems.yml.d` (or `consoles.yml.d`) and `emulators.yml.d`,
and every file of those folders is read over the base file. That way a console or an emulator can be
changed, added or taken out without touching the base file (which the app writes again from the ones of
stock when it is not there, or when it is left empty).

The key of a tree is what names it: the name of the folder of the console in Batocera (`snes`,
`megadrive`, `psx`), and the operational name of the emulator (`libretro`, `ppsspp`, `dolphin`). The
operational name is the one that `systems.yml` writes to say who plays a console, and the one that the
frontend saves when the emulator of a console or of a game is changed.

## Where the files are read from

The app writes these two files in `config/`, inside its folder of the storage of the device (the root of
the app: `retrostation/config`), when they are not there, from the ones of this folder, which travel
compiled into it: that is what a new installation finds, and what comes back when the files are deleted, when they are left older than the app (an update)
or when they are left without a single console or a single emulator. Nothing is said about it: it is done,
and it is written in the log.

From the first one to the last one, what is read later says more than what was read before:

1. the ones of stock (compiled into the app from this folder), which are only used as they are when the
   folder of the configuration cannot be written: they are the last resort, so that the frontend never
   ends without its consoles
2. `systems.yml` (or `consoles.yml`) and `emulators.yml` of that `config/`, and the `.yml` of their `.d`
   folders there

So the files of the configuration win over the ones of stock, and a drop-in wins over the base file that it
goes with. The base file is written by the app, and it is written again when it is not there: the changes
of your own go in a drop-in.

## How a change applies

The files are read when the frontend starts, and again every time the lists of games are read again:
**UPDATE GAMELISTS** in the menu is enough for an addition, a deletion or an edit of these files to be
there, the same way an edit of `es_systems.cfg` applies on the desktop. `es_systems.cfg` is made again
from them when what they say changed (its `db` line says which version of the files it was made with).

Between two drop-ins that write the same tree, the one whose file name comes **first** in alphabetical
order is the one that counts: `a-hbmame.yml` wins over `z-mine.yml`. The base file is under all of them.

A tree written as `null` takes that console or that emulator out:

```yaml
# systems.yml.d/99-no-switch.yml
switch: null
```

The tree of a console or of an emulator that is in a drop-in and in the base file is the one of the
drop-in, whole: what it does not write, it does not have (it is not merged with the one of the base).
To change one field of a console, copy its tree and change it.

## systems.yml

```yaml
snes:
  name: Super Nintendo Entertainment System   # the pretty name (the name of its folder when empty)
  manufacturer: Nintendo
  release: 1990                              # the year of its launch
  type: console                              # console, portable (handheld works too), computer, arcade
  extensions: .smc .sfc .fig .swc .zip .7z   # what its games can be, in lower case
  platform: snes                             # optional, for the scrapers (the name of the folder)
  theme: snes                                # optional, the folder of its theme
  group: ...                                 # optional, the systems that are shown together
  default: libretro                          # optional, who plays it (the first one when it is not there)
  emulators:
    libretro:                                # the operational name: the key in emulators.yml
      default: snes9x                        # the core that is used
      cores: snes9x bsnes mesen-s            # the ones that are offered, the default one first
    ppsspp:                                  # an emulator that takes no core has none: nothing below it
```

A console that names an emulator that is not in `emulators.yml` (or that cannot be started here) has it
left out, with a line in the log; a console that is left with none is not in the list at all. That is
what keeps Windows and the arcade boards out on Android: they are not in the file.

The consoles that are not in the file are not detected: only what is written is looked for, and each
one is the folder of the same name in the folder of the games.

## emulators.yml

```yaml
ppsspp:
  label: PPSSPP                    # what is shown
  game: uri                        # how the game is given to it: path, uri, title_id or none
  launches:                        # tried in order: the first one whose app is installed starts
    - package: org.ppsspp.ppsspp
      activity: .PpssppActivity
      action: android.intent.action.VIEW
      categories: android.intent.category.DEFAULT
      data: "%ROMURI%"
```

A launch takes what `am start` takes: `action` (`-a`), `categories` (`-c`), `data` (`-d`), `flags`
(`clear_task`, `clear_top`, `single_top`, `new_task`: the `--activity-*` ones) and `extras` (`-e`, and
`--ez` for a boolean, `--esa` for a list of texts):

```yaml
      extras:
        ROM: "%ROM%"                 # a text
        QUITFOCUS: true              # a boolean
        AppStartParameters:          # a list of texts
          type: string_array
          value: -r,%TITLEID%
```

What a launch can write, wherever a text goes:

| | |
| --- | --- |
| `%ROM%` | the path of the game |
| `%ROMURI%` | the game as a `content://` address of the frontend, for the emulators that cannot read the whole folder (most of them). The access is given to the app that is started, for that file only |
| `%COREFILE%` | the libretro core, with the name of its Android build (see `rename`) |
| `%CORE%` | the libretro core, as the console calls it |
| `%SYSTEM%` | the name of the system (its folder) |
| `%TITLEID%` | the title ID of a game of PS Vita (`PCSE00000`), taken from its name or from the file |

Three more things a tree can have:

```yaml
  rename:                          # the Android build of a core has another name
    mupen64plus_next: mupen64plus_next_gles3
  rename_by_type:                  # ...and sometimes it depends on what the system is
    mame:
      arcade: mamearcade
      default: mamemess
  behind:                          # with root the emulator stays open behind the frontend: it is
    drop_extras: QUITFOCUS         # resumed, so it cannot close itself when it loses the focus
  alias_of: libretro               # an emulator that another one plays, with this core
  core: mame
```

`emulators.yml` is the whole file: `rename_by_type` matters because a fast console and a computer do not
use the same MAME.

## The subset of YAML that is read

The app ships no YAML library, and it does not need one for these files: mappings, sequences and
scalars, with their comments, are all that these files are. What is read:

```yaml
key: value          # a mapping entry ("value" can be in quotes, for a space or a ": ")
key:                # a nested mapping or sequence, in the lines below it
  - item            # a sequence item
  - key: value      # a sequence item that is a mapping
    other: value
empty: []           # an empty sequence ({} for a mapping)
nothing:            # null ("null" and "~" too)
```

Not read: anchors and aliases (`&`, `*`), tags, block scalars (`|`, `>`), tabs to indent, and the flow
style with content (`[a, b]`, `{a: b}`). A file that uses one of those is not read at all, and the log
says which file and line: half a list of consoles would be worse than none.

## How it meets the emulator that is chosen in the frontend

What these files say is the **default**. In the frontend, *the options of a system* (GAME SETTINGS >
CONSOLES AND EMULATORS) and *the options of a game* choose another emulator or another core, and that is
what is used from then on. It is saved where it always was (`SystemConf`, and the emulator and the core
of the game in its gamelist), so these files do not change it and it does not change these files.

On Android that means:

- The list of emulators of a console is the one of `systems.yml` with the ones that have an app here:
  nothing that cannot be started is ever offered.
- The emulator of a console, and of a game, is the one that was chosen; when it is not offered any more
  (the files were edited, or the game came from another machine), the default of the console is used and
  the log says so, instead of the game not starting.
- The core is only for the emulators that take one (RetroArch, and the video plugins of M64Plus FZ):
  PPSSPP, Dolphin or Flycast are chosen by themselves.
- The extensions of a console are the ones of `systems.yml`: `.dcx` is one of the Dreamcast, for
  instance, and a game of another extension is not in the list.
