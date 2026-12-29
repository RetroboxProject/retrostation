# Retrostation

A full-screen menu for your games, made to be used with a controller from the couch. It shows the ones that you
have, with their covers, videos and descriptions, and starts them in their emulator.

It is a version of [EmulationStation](https://github.com/batocera-linux/batocera-emulationstation), the one of
Batocera, made for two places:

- **Linux**, as the menu of [Retrobox](https://github.com/RetroboxProject/retrobox-core), which configures the
  emulators and starts the games.
- **Android**, on its own, as the home screen of a console or a tablet, with the emulators that it has installed.

![The systems](https://raw.githubusercontent.com/RetroboxProject/retrobox-core/main/docs/screenshots/system-view.webp)

| | |
|---|---|
| ![A list of games](https://raw.githubusercontent.com/RetroboxProject/retrobox-core/main/docs/screenshots/game-list.webp) | ![The main menu](https://raw.githubusercontent.com/RetroboxProject/retrobox-core/main/docs/screenshots/main-menu.webp) |

## Install

**Linux.** Install Retrobox, which brings it:

```bash
curl -fsSL https://retroboxproject.github.io/install.sh | bash
```

**Android 11 or later.** Download the APK of the [last release](https://github.com/RetroboxProject/retrostation/releases/latest):
`android_arm64` for almost any device, `android_armhf` for the 32-bit ones. The first start asks for the
permissions and for the folder of your games. See [Retrostation on Android](docs/android.md).

## What it adds to EmulationStation

- **Home**: a first screen with tiles for your games and apps, a clock, the game that is running and the last one
  that you played, your screenshots and how much you have played. It is always there on Android and in a computer
  that only runs Retrobox. On a desktop it is turned on in *General settings > Frontend developer options*, which
  appear after pressing seven times the version in *About*.
- **Covers from several places at once.** The description can come from ScreenScraper and the cover from
  SteamGridDB: each thing has its own source, in *Game settings > Scraper*. SteamGridDB lets you choose the
  picture.
- **It installs the emulator of a game** when it is missing, and shows how it goes, without leaving the menu.
- **Bluetooth, Wi-Fi, language and screen** from the controller, in a computer that only runs Retrobox, and a page
  to type passwords from your phone.
- **It is the same in Android and Linux**, with the same themes.

It works with the themes of Batocera, and is translated to more than 30 languages.

## Using it

Start opens the main menu and Select the options of what is on the screen. The help at the bottom says what the
other buttons do. On a keyboard, F4 quits.

*Controller settings* can swap Start and Select, as they are in Android and in the computers that only run Retrobox.
A controller that it does not know is set up the first time, by pressing the buttons that it asks for;
*Controller settings* does it again.

`emulationstation --help` lists the options of the command.

## Documentation

- [Retrostation on Android](docs/android.md)
- [Making themes](docs/themes.md), and [showing data in them](docs/themes-bindings.md)
- [The lists of games](docs/gamelists.md): `gamelist.xml` and `es_systems.cfg`
- [The consoles and the emulators](config/README.md): `systems.yml` and `emulators.yml`, and their drop-ins
- [Building it](docs/building.md): on Linux and Android, and its translations
- [Releases](docs/ci.md): how they are made

## License and credits

MIT, see [LICENSE.md](LICENSE.md). EmulationStation is by Alec Lofquist, and many people have worked on it since,
above all in RetroPie, Batocera and RetroBat. [CREDITS.md](CREDITS.md) has the libraries, icons and pictures that it
uses.
