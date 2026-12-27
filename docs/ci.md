# Releases

The workflow *Build and publish* builds, tries and publishes Retrostation: an AppImage for Linux, which Retrobox's installer
brings, and the APKs for Android.

| What | When |
| --- | --- |
| A pre-release, `continuous`, with the version `<last release>.<date>` | Each push to `master` |
| A release | Run by hand with a `version` (`v0.5`) |
| Nothing is published | Run by hand with no version |

[`release.sh`](https://github.com/RetroboxProject/retrobox-core/blob/main/dev/release.sh), in retrobox-core, does it together
with the rest of Retrobox.

- **Both** are made by [`build.sh`](building.md#the-appimage-and-the-apk-with-docker), as in any computer: the AppImage
  in the current stable Debian (13), and it runs in the distributions that are as recent.
- **Each step is a script** that can be run by hand: `build.sh`, the ones of `packaging/`, the ones of `tests/` (`smoke-*.sh`)
  and `.github/scripts/`. Nothing is published unless all of them went well.

## Secrets

They go in *Settings > Secrets and variables > Actions*, as secrets of the repository. Without them everything is built, but
as the table says.

| Secret | What it is | Without it |
| --- | --- | --- |
| `SCREENSCRAPER_DEV_LOGIN` | The [login of the program](building.md#screenscraper): `devid=<ID>&devpassword=<PASSWORD>` | There is no ScreenScraper |
| `ANDROID_KEYSTORE_BASE64` | The key that signs the APKs, as `base64 -w0 retrostation.jks` | Each APK is signed with a new key, so it cannot be installed over the one before |
| `ANDROID_KEYSTORE_PASSWORD`, `ANDROID_KEY_PASSWORD` | Its password, twice: they are the same one | |
| `ANDROID_KEY_ALIAS` | `retrostation` | |

`android/scripts/signing-key.sh` makes the key and sets its four secrets. **Keep a copy of the key:** if it is lost, whoever
has the app will have to uninstall it, with its settings, to install the next version.

If the key is wrong, the step *Prepare the signing key* says why. The usual reason is a `base64` without `-w0`, which cuts it
in lines.
