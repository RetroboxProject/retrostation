# CI: packages and releases

`.github/workflows/build.yml` builds Retrostation as `.deb` (Debian, Ubuntu) and
`.rpm` (Fedora) packages for amd64 and arm64, with the same mechanism as
[retrobox-core](https://github.com/RetroboxProject/retrobox-core), and as Android APKs
for arm64 (`arm64-v8a`) and armhf (`armeabi-v7a`). Every release and every continuous
pre-release carries the packages and the two APKs: nothing is published unless all of
them were built.

| What | When | Result |
| --- | --- | --- |
| Continuous pre-release | every push to `master` | release `continuous` (pre-release), version `X.Y.Z.<UTC timestamp>` |
| Release | run the *Build packages* workflow by hand with a `version` (`v0.3`, `v0.3.1`) | release of that tag; tick `prerelease` for a pre-release |
| Build only | run the workflow by hand with no version | nothing is published |

`X.Y.Z` is the highest `vX.Y[.Z]` tag (`0.0.0` with none), so a continuous build is
newer than the last release and older than the next one.

Distributions (resolved on every run with endoflife.date, `scripts/resolve-matrix.py`):
the two latest Ubuntu LTS, the two latest stable Debian and the two latest Fedora,
each on `amd64`/`x86_64` and `arm64`/`aarch64` runners (12 builds, 12 smoke tests).

## Android APKs

Two jobs (`android (arm64)`, `android (armhf)`) build `retrostation_<version>_android_arm64.apk`
and `retrostation_<version>_android_armhf.apk` with `gradle :app:assembleRelease` (the
wrapper is not in the repository: the workflow installs the Gradle of
`android/gradle/wrapper`, JDK 21 from JetBrains, and the NDK and CMake that
`android/app/build.gradle.kts` names). All of them are release builds, never debug ones: the
job checks that the APK is signed, is not debuggable and carries the libraries of its own ABI
and no other. They are in the same release as the packages, and in `SHA256SUMS`.

The version name is the one of the packages. The version code is the time of the build in
seconds, so each build is above the one before, which is what Android asks to install an APK
over another.

### Signing key

Android installs an APK over another only if both are signed with the same key. Make one
once and keep it (if it is lost, the installed apps have to be uninstalled before the next
ones go in):

```
keytool -genkeypair -keystore retrostation.jks -storetype PKCS12 -alias retrostation \
        -keyalg RSA -keysize 4096 -validity 36500
base64 -w0 retrostation.jks      # the value of the first secret
```

Repository secrets (Settings > Secrets and variables > Actions):

| Secret | Value |
| --- | --- |
| `ANDROID_KEYSTORE_BASE64` | the keystore, in base64 (the command above) |
| `ANDROID_KEYSTORE_PASSWORD` | its password |
| `ANDROID_KEY_ALIAS` | the alias (`retrostation` above) |
| `ANDROID_KEY_PASSWORD` | the password of the key (the one of the keystore for a PKCS12) |

Without the secrets the build still works: each APK is signed with a key made for that build
(the run shows a warning), so it installs, but not over the APK of another build.

### Local build

```
gradle -p android :app:assembleRelease -Prs.abis=arm64-v8a -Prs.versionName=0.0.1 -Prs.versionCode=1
```

`rs.abis` (default `arm64-v8a,x86_64`), `rs.versionName` and `rs.versionCode` are the only
things the CI changes. For the release build to be signed, set `RS_KEYSTORE` (the file),
`RS_KEYSTORE_PASSWORD`, `RS_KEY_ALIAS` and `RS_KEY_PASSWORD`; without them the APK is not signed.
The ScreenScraper login is not used by the APK (the app has no network access yet).

## ScreenScraper

Add the repository secret `SCREENSCRAPER_DEV_LOGIN` with the value
`devid=<ID>&devpassword=<PASSWORD>`. Every build then compiles the scraper in
(`scripts/build.sh`; `SCREENSCRAPER_SOFTNAME` defaults to `Retrobox-Emulationstation`).
Without the secret the builds work, but EmulationStation has no ScreenScraper scraper.
The login ends up in plain text in the binary.

## Local build

```
scripts/install-build-deps.sh                  # as root, on Debian/Ubuntu/Fedora
SCREENSCRAPER_DEV_LOGIN='devid=..&devpassword=..' scripts/build.sh   # login optional
PKG_VERSION=0.0.1 scripts/build-deb.sh . dist   # or build-rpm.sh
```
