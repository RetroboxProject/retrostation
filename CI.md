# CI: packages and releases

`.github/workflows/build.yml` builds Retrostation as `.deb` (Debian, Ubuntu) and
`.rpm` (Fedora) packages for amd64 and arm64, with the same mechanism as
[retrobox-core](https://github.com/RetroboxProject/retrobox-core).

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
