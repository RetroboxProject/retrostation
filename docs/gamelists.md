# The lists of games

## `gamelist.xml`

What is known of the games of a system: name, description, pictures... It is kept with their media in the folder of
the frontend (`~/.local/share/retrobox/frontend` with Retrobox, `~/.local/share/retrostation` without it, and the data
folder on Android):

```
media/<system>/gamelist.xml
media/<system>/<folders of the game>/<name of the game>/<kind>.<extension>
```

The media are found by their folder and their name, so the gamelist does not name them. The kinds are `image`, `thumb`,
`marquee`, `video`, `fanart`, `boxback`, `box`, `wheel`, `mix`, `titleshot`, `manual`, `magazine`, `map`, `cartridge`,
`bezel`, `icon`, `screenshot`, `media` and `hero`.

The systems of `<hardware>system</hardware>`, which are no games (the emulators, the screenshots...), keep what they
bring in their folder.

Without *Developer options > Library in the frontend folder* it is kept as Batocera does: `gamelist.xml` in the folder
of the games (else in `.emulationstation/gamelists/<system>/gamelist.xml`), which names the media, and these in
`images`, `videos`, `manuals` and `magazines` under it, as `<name of the game>-<kind>.<extension>`. Nothing is moved when
the option changes.

Nobody has to write it: *Game settings > Scraper* fills it, and the options of a game have *Edit metadata*.
This is for the programs that read or make it.

```xml
<gameList>
	<game>
		<path>./Example (World).sfc</path>
		<name>Example</name>
		<desc>A game about examples.</desc>
		<image>./images/Example (World)-image.png</image>
		<releasedate>19950311T000000</releasedate>
	</game>
</gameList>
```

- The paths can be absolute, start with `./` (the folder of the games, which the example uses) or with `~/`.
- A `<folder>` is described as a `<game>`, and it is only used if there are games in it.
- What has its default value is not written.
- The games of the list whose file is gone are kept.

| Tag | What it is |
|---|---|
| `path` | The file of the game |
| `name`, `desc`, `sortname` | Its name, its description, and the name to sort it by |
| `image`, `thumbnail`, `marquee`, `icon` | Pictures: the main one (a screenshot, usually), the box, the logo and the icon |
| `fanart`, `titleshot`, `cartridge`, `bezel` | More pictures |
| `video`, `manual`, `magazine` | Files |
| `rating` | From 0 to 1 |
| `releasedate` | `YYYYMMDDTHHMMSS`; the time does not count |
| `developer`, `publisher`, `family` | Texts |
| `genre`, `genres` | Its genre, as text and as numbers |
| `players` | `1`, `1-4`... |
| `lang`, `region` | Its languages and region |
| `favorite`, `hidden`, `kidgame` | `true` or `false` |
| `emulator`, `core` | The ones chosen for this game |
| `playcount`, `gametime`, `lastplayed` | How many times it was played, how many seconds, and when: Retrostation writes them |
| `cheevosHash`, `cheevosId` | Its RetroAchievements |

[`es-app/src/MetaData.cpp`](../es-app/src/MetaData.cpp) has all of them.

With `--gamelist-only` it shows only the games of the lists, without looking in the folders, and with
`--ignore-gamelist` it does not read the lists.

## `es_systems.cfg`

It says which systems there are, where their games are and how to start them. Retrobox writes it every time that it starts,
and on Android it is made from the folder of the games, so this is only to use Retrostation without them.

It is looked for in `~/.emulationstation/es_systems.cfg` and in the folder of the program. A system is not shown if it has no
games.

```xml
<systemList>
	<system>
		<name>snes</name>
		<fullname>Super Nintendo</fullname>
		<path>~/roms/snes</path>
		<extension>.smc .sfc .zip</extension>
		<command>retroarch -L /usr/lib/libretro/snes9x_libretro.so %ROM%</command>
		<platform>snes</platform>
		<theme>snes</theme>
	</system>
</systemList>
```

`platform` is what the scrapers know it as, and `theme` the folder of its theme.

| In the command | |
|---|---|
| `%ROM%` | The game, ready for the shell |
| `%ROM_RAW%` | The game, as it is |
| `%BASENAME%` | Its name without folder nor extension |
| `%SYSTEM%`, `%EMULATOR%`, `%CORE%` | The system, and the emulator and core chosen |
| `%GAMENAME%`, `%SYSTEMNAME%` | Their names, as they are shown |
| `%CONTROLLERSCONFIG%` | The controllers of each player |
| `%HOME%` | The home folder |

Files with the name `es_systems_<anything>.cfg` next to it add systems, or change them.
