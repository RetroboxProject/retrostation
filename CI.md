# CI: packages and releases

`.github/workflows/build.yml` builds Retrostation as `.deb` (Debian, Ubuntu) and
`.rpm` (Fedora) packages for amd64 and arm64, with the same mechanism as
[retrobox-core](https://github.com/RetroboxProject/retrobox-core), and as Android APKs
for arm64 (`arm64-v8a`) and armhf (`armeabi-v7a`). Every release and every continuous
pre-release carries the packages, the tarballs and the two APKs: nothing is published
unless all of them were built.

| What | When | Result |
| --- | --- | --- |
| Continuous pre-release | every push to `master` | release `continuous` (pre-release), version `X.Y.Z.<UTC timestamp>` |
| Release | run the *Build packages* workflow by hand with a `version` (`v0.3`, `v0.3.1`) | release of that tag; tick `prerelease` for a pre-release |
| New distributions | once a month (or by hand, with the `version` of a release that exists) | the last release gets the packages of the distributions that came out after it |
| Build only | run the workflow by hand with no version | nothing is published |

`X.Y.Z` is the highest `vX.Y[.Z]` tag (`0.0.0` with none), so a continuous build is
newer than the last release and older than the next one.

Distributions (resolved on every run with endoflife.date, `.github/scripts/resolve-matrix.py`):
the two latest Ubuntu LTS, the two latest stable Debian and the two latest Fedora, each on
`amd64`/`x86_64` and `arm64`/`aarch64` runners. The packages that are missing from a release are
built from its tag, with its version: nobody who has it installed gets an update for that.

The rest of the distributions (Bazzite, Arch...) have a tarball,
`retrostation-<version>-<amd64|arm64>.tar.gz`: a component of
[retrobox-core](https://github.com/RetroboxProject/retrobox-core), whose `install.sh` installs it. The program is an
AppImage there, built on the older Debian, so that it runs with its glibc or any later one.

The packages and the APKs go through the same jobs (`build (...)`, `test (...)`, `publish`) and steps, and what
a step does is in a script, which can be run by hand:

| | Packages | APKs |
| --- | --- | --- |
| Install build dependencies | `packaging/install-build-deps.sh` | `.github/scripts/install-android-deps.sh` |
| Mask the ScreenScraper login | `.github/scripts/mask-screenscraper.sh` | the same |
| Prepare the signing key | | `.github/scripts/android-signing-key.sh` |
| Build, package | `packaging/build.sh`, `packaging/build-deb.sh`, `build-rpm.sh` or `build-tarball.sh` | `packaging/build-apk.sh` |
| Test | `tests/smoke.sh`, `tests/smoke-tarball.sh` | `tests/smoke-apk.sh` |

### Images of the distributions

Docker Hub and its mirrors limit what an address can pull, and the runners of GitHub share theirs with everybody
(`Data limit exceeded`, `toomanyrequests`); the pull of the `container:` of a job is tried three times on the same
registry and that is all. So the jobs do not pull from them: `resolve` copies each image to the registry of GitHub, as
`ghcr.io/<owner>/<repository>-ci:<distribution>-<release>-<architecture>`, and they pull that copy with the token of
the run.

`resolve` tries Docker Hub, Amazon's mirror and Google's (and the registries of Fedora for its images), three times
round. When none of them answers, the copy of an earlier run is used, with a warning. The package is made by the first
run (Packages, in the page of the organization) and needs no secret nor setting.

## Android APKs

Two jobs (`build (android-arm64)`, `build (android-armhf)`) build `retrostation_<version>_android_arm64.apk`
and `retrostation_<version>_android_armhf.apk` with `gradle :app:assembleRelease` (the
wrapper is not in the repository: the workflow installs the Gradle of
`android/gradle/wrapper`, JDK 21 from JetBrains, and the NDK and CMake that
`android/app/build.gradle.kts` names). All of them are release builds, never debug ones: the
`test` jobs check that the APK is signed, is not debuggable and carries the libraries of its own ABI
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
        -keyalg RSA -keysize 4096 -validity 36500 -dname "CN=RetroStation, O=RetroStation"
base64 -w0 retrostation.jks      # the value of the first secret
```

`keytool` asks for the password (twice, no echo) when `-storepass` is not given. Or let
`android/scripts/signing-key.sh` do all of it: it makes the keystore (never over an existing one,
unless `--force`), checks it and sets the four secrets on the repository with `gh`. `--dry-run`
only tells what it would set, and `--help` lists the options.

Repository secrets (Settings > Secrets and variables > Actions > **New repository secret**, one
per row, name exactly as written here: no `ANDROID_` prefix missing, no spaces):

| Secret | Value | Length |
| --- | --- | --- |
| `ANDROID_KEYSTORE_BASE64` | the output of `base64 -w0 retrostation.jks`: one long line of `A-Z a-z 0-9 + /` ending in `=` | ~3.5 KB for a 4096-bit key |
| `ANDROID_KEYSTORE_PASSWORD` | its password | what was typed |
| `ANDROID_KEY_ALIAS` | the alias (`retrostation` above) | `retrostation` |
| `ANDROID_KEY_PASSWORD` | the password of the key (for a PKCS12, the same one as the keystore) | the same |

Things that make the four secrets silently useless (the `Prepare the signing key` step of the workflow checks
them and stops the run with a message instead):

* pasting the *file* or `base64 retrostation.jks` with line breaks in it: use `base64 -w0`;
  whitespace around the value (a trailing newline from the copy) is stripped by the workflow;
* the secret name spelled differently (`ANDROID_KEYSTORE`, `ANDROID_ALIAS`...: GitHub does not
  complain about a secret nobody reads);
* the secrets added to an *environment* instead of the repository, or to a fork: they are read
  from the repository of the run;
* an alias or a password with characters the shell would take as its own (the workflow passes
  them quoted, but the keystore is read with `keytool` first: a mismatch stops the build there);
* for a JKS keystore, a key password different from the store password: PKCS12 has a single one.

Without the secrets the build still works: each APK is signed with a key made for that build
(the run shows a warning), so it installs, but not over the APK of another build.

### Local build

```
gradle -p android :app:assembleRelease -Prs.abis=arm64-v8a -Prs.versionName=0.0.1 -Prs.versionCode=1
```

`rs.abis` (default `arm64-v8a,x86_64`), `rs.versionName` and `rs.versionCode` are the only
things the CI changes. For the release build to be signed, set `RS_KEYSTORE` (the file),
`RS_KEYSTORE_PASSWORD`, `RS_KEY_ALIAS` and `RS_KEY_PASSWORD`; without them the APK is not signed.
To check what a signed APK carries (`apksigner verify --print-certs`), and that the keystore in
`ANDROID_KEYSTORE_BASE64` is the right one, compare the `SHA-256` of its certificate.

`SCREENSCRAPER_DEV_LOGIN` (`devid=<ID>&devpassword=<PASSWORD>`) and `SCREENSCRAPER_SOFTNAME`
in the environment of the `gradle` command do the same for the APK as they do for the packages:
the scraper is compiled into `libmain.so`. Without a login the APK is built without the
ScreenScraper scraper (the build log says `ScreenScraper support: OFF`).

```
SCREENSCRAPER_DEV_LOGIN='devid=..&devpassword=..' \
  gradle -p android :app:assembleRelease -Prs.abis=arm64-v8a -Prs.versionName=0.0.1 -Prs.versionCode=1
unzip -p android/app/build/outputs/apk/release/app-release.apk lib/arm64-v8a/libmain.so \
  | grep -c jeuInfos.php        # 1 when the scraper is in the APK
```

## ScreenScraper

Add the repository secret `SCREENSCRAPER_DEV_LOGIN` with the value
`devid=<ID>&devpassword=<PASSWORD>`. Every build, the packages (`packaging/build.sh`) and the APKs
(`android/app/build.gradle.kts`, which hands it to the CMake project as `-DSCREENSCRAPER_DEV_LOGIN`)
then compiles the scraper in (`SCREENSCRAPER_SOFTNAME` defaults to `Retrobox-Emulationstation`).
Without the secret the builds work, but EmulationStation has no ScreenScraper scraper: the
smoke test of the packages and the check of the APKs require it only when the secret exists.
The login ends up in plain text in the binary (and in `libmain.so` of the APK).

The login is the *developer* one of ScreenScraper (the `devid`/`devpassword` of a registered
application); the user name and password of a ScreenScraper account are separate, they are typed
in the frontend (`SCRAPER` > `ACCOUNTS`) and are not secrets of the repository.

## Local build

```
packaging/install-build-deps.sh                                       # as root, on Debian/Ubuntu/Fedora
export PKG_VERSION=0.0.1                                               # the program shows it too
SCREENSCRAPER_DEV_LOGIN='devid=..&devpassword=..' packaging/build.sh   # login optional
packaging/build-deb.sh . dist                                         # or build-rpm.sh
```
