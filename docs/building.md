# Building Retrostation

## Linux

In Debian, Ubuntu or Fedora:

```bash
git clone --recursive https://github.com/RetroboxProject/retrostation && cd retrostation
sudo packaging/install-build-deps.sh    # the libraries and the compiler
packaging/build.sh                      # leaves ./emulationstation
```

It is a CMake project: for another distribution, the names in `install-build-deps.sh` say what it needs. To make the
packages:

```bash
packaging/build-deb.sh . dist           # or build-rpm.sh, or build-appimage.sh
```

### Trying it

Over an installed Retrobox, with its games and settings:

```bash
sudo apt install ./dist/retrostation_*.deb
retrobox -- --windowed --resolution 1280 720 --debug
```

`--debug` writes more in the log. On its own, `./emulationstation` needs an
[`es_systems.cfg`](gamelists.md#es_systemscfg) that says which systems there are and how to start their games.

### ScreenScraper

To download from ScreenScraper, a program needs a login of its own, which they give to its developers. It is compiled
in; without it, that source is not in the menu:

```bash
SCREENSCRAPER_DEV_LOGIN='devid=<ID>&devpassword=<PASSWORD>' packaging/build.sh
```

It can be read in the binary. The account of each user is another thing, and is written in the menu.

### Parts that can be left out

| Option of CMake | With it on |
| --- | --- |
| `NO_VLC` | Videos show a picture |
| `NO_FREEIMAGE` | Only PNG, JPEG, BMP and GIF pictures |
| `NO_CURL` | No network |
| `NO_OPENSSL` | No page to configure it from a phone |
| `NO_ROMM` | No RomM |

For a computer with no desktop OpenGL there are `GLES2` (Raspberry Pi 3 and before) and `GLES3` (Raspberry Pi 4 and
later).

## Android

Open the `android/` folder, not the whole repository, in Android Studio, and run it in a device or in the emulator. The
first time it downloads SDL2, the NDK and CMake. From a terminal:

```bash
gradle -p android :app:assembleRelease -Prs.abis=arm64-v8a -Prs.versionName=0.0.1 -Prs.versionCode=1
```

- An APK has to be signed to be installed: `RS_KEYSTORE` (the file), `RS_KEYSTORE_PASSWORD`, `RS_KEY_ALIAS` and
  `RS_KEY_PASSWORD`. The ones of Android Studio already are.
- `SCREENSCRAPER_DEV_LOGIN` works as above.
- `adb logcat -s RetroStation` shows the log.
- If it is the home app, start it again with `android/scripts/restart-as-home.sh`.

How it works inside is in [android.md](android.md#inside).

## Translations

The texts are in English in the code, inside `_("...")`, and in `locale/lang/<language>/LC_MESSAGES/emulationstation2.po`
in the other languages. They are read as they are, so there is nothing to compile. What is not translated is shown in
English.

With gettext installed, this adds the new texts to all the `.po`:

```bash
cmake --build build --target i18n
```
