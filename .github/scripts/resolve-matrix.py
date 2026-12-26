#!/usr/bin/env python3
"""Resolve the distribution matrix of the build, so the workflow never needs
editing when a distribution is released:

  - Debian:  the two latest stable releases
  - Ubuntu:  the latest LTS and the previous LTS
  - Fedora:  the latest release and the previous one

Releases come from endoflife.date and only count once their release date has
passed and their container image exists, so a release announced but not yet on
the registries is skipped and the previous ones are used instead.

Every distribution gets two targets: amd64 (x86_64) and arm64 (aarch64). The AppImage, for
the distributions without a package, is built on the older Debian: it runs with its glibc
or a later one.

With RELEASED_ASSETS (the names of the files of a release, one per line), only the
distributions that it has no package for: the ones that came out after it.

The registries that serve the images refuse the runners of GitHub from time to
time (their quotas are per address, and the runners share theirs), and the pull
of a job's `container:` cannot be sent anywhere else. So this is the only place
that asks them: each image is copied (skopeo) to the GitHub registry of the
repository, from the first registry that gives it, and the jobs pull that copy.
When no registry answers, the copy of an earlier run is used.

Environment (all optional, for testing):
  EOL_API        base URL of the API (file:// works), default https://endoflife.date/api
  TODAY          YYYY-MM-DD, default today (UTC)
  IMAGE_MIRROR   where the images are copied (ghcr.io/<owner>/<name>, logged in with
                 skopeo). Empty: nothing is copied nor asked, and they are Docker Hub's

Writes `matrix` (JSON for fromJSON, empty when there is nothing to build) and `distros`
(text for the job summary) to $GITHUB_OUTPUT when set, and always prints the result to stderr.
"""

import json
import os
import re
import subprocess
import sys
import time
import urllib.request
from datetime import date, datetime, timezone
from fnmatch import filter as matching

API = os.environ.get("EOL_API", "https://endoflife.date/api").rstrip("/")
TODAY = (
    date.fromisoformat(os.environ["TODAY"])
    if os.environ.get("TODAY")
    else datetime.now(timezone.utc).date()
)

MACHINES = {"amd64": "x86_64", "arm64": "aarch64"}
RUNNERS = {"amd64": "ubuntu-latest", "arm64": "ubuntu-24.04-arm"}

# Where an image is looked for, in this order: Docker Hub and its mirrors have the official ones
MIRROR = os.environ.get("IMAGE_MIRROR", "").lower()
REGISTRIES = ["docker.io/library/", "public.ecr.aws/docker/library/", "mirror.gcr.io/library/"]
MORE_REGISTRIES = {"fedora": ["registry.fedoraproject.org/", "quay.io/fedora/"]}
ROUNDS = 3


def fetch(product):
    """The releases of a distribution."""
    last = None
    for attempt in range(5):
        try:
            with urllib.request.urlopen(f"{API}/{product}.json", timeout=30) as r:
                return json.load(r)
        except (OSError, ValueError) as exc:  # network hiccup: retry, then fail loudly
            last = exc
            time.sleep(2**attempt)
    sys.exit(f"resolve-matrix: cannot read {API}/{product}.json: {last}")


def version_key(cycle):
    """Version numbers in their order."""
    return tuple(int(p) for p in cycle.split("."))


def released(entries):
    """The ones that are out, the newest first."""
    out = []
    for e in entries:
        rd, cycle = e.get("releaseDate"), str(e.get("cycle", ""))
        if not isinstance(rd, str) or not cycle.replace(".", "").isdigit():
            continue
        if date.fromisoformat(rd) <= TODAY:
            out.append(e)
    return sorted(out, key=lambda e: version_key(str(e["cycle"])), reverse=True)


def ref(name, arch):
    """What a job pulls for an image: its copy, or the one of Docker Hub if there are no copies."""
    return f"{MIRROR}:{name.replace(':', '-')}-{arch}" if MIRROR else name


def skopeo(*args):
    """Run skopeo: empty when it worked, else what it said."""
    done = subprocess.run(["skopeo", *args], capture_output=True, text=True, check=False)
    return "" if done.returncode == 0 else done.stderr.strip() or f"exit {done.returncode}"


def copy(source, name):
    """Copy an image, for each architecture (what is there already is not sent again)."""
    for arch in RUNNERS:
        error = skopeo(
            "copy",
            "--quiet",
            "--override-os",
            "linux",
            "--override-arch",
            arch,
            f"docker://{source}",
            f"docker://{ref(name, arch)}",
        )
        if error:
            return error
    return ""


def available(name):
    """Whether the jobs can pull the image `name` (as it is on Docker Hub), which is copied for them.
    It is not when the registries that answer say that they do not have it: when none does, the
    script stops, as that must not look like a release without an image."""
    if not MIRROR:
        return True
    sources = [r + name for r in REGISTRIES + MORE_REGISTRIES.get(name.partition(":")[0], [])]
    for attempt in range(1, ROUNDS + 1):
        missing = 0
        for source in sources:
            error = copy(source, name)
            if not error:
                print(f"resolve-matrix: {name} from {source}", file=sys.stderr)
                return True
            missing += bool(re.search(r"(manifest|name) unknown|not found", error, re.I))
            print(f"resolve-matrix: {source} ({attempt} of {ROUNDS}): {error}", file=sys.stderr)
        if missing == len(sources):
            return False
        if attempt < ROUNDS:
            time.sleep(15 * attempt)
    if not any(skopeo("inspect", "--raw", f"docker://{ref(name, arch)}") for arch in RUNNERS):
        print(f"::warning title=Images::No registry gives {name}: an earlier copy is used")
        return True
    if missing:
        return False
    sys.exit(f"resolve-matrix: no registry gives {name}, and there is no copy of it")


def pick(entries, count, image_of):
    """The first `count` releases that have an image."""
    chosen = []
    for e in entries:
        if len(chosen) == count:
            break
        if available(image_of(e)):
            chosen.append(e)
        else:
            print(f"resolve-matrix: skipping {image_of(e)} (no image yet)", file=sys.stderr)
    if len(chosen) < count:
        sys.exit(f"resolve-matrix: found only {len(chosen)} of {count} releases")
    return chosen


def targets(slug, image, kind, end):
    """The jobs of a distribution, one for each architecture. `end` is the end of the name of
    its package, with {arch} or {machine}."""
    return [
        {
            "name": f"{slug}-{arch}",
            "image": ref(image, arch),
            "kind": kind,
            "runner": runner,
            "glob": "*" + end.format(arch=arch, machine=MACHINES[arch]),
        }
        for arch, runner in RUNNERS.items()
    ]


def main():
    """Write the matrix."""
    include, labels = [], []

    def debian_image(e):
        """Its images have the name of the release."""
        return f"debian:{str(e['codename']).lower()}"

    debian = pick(released(fetch("debian")), 2, debian_image)
    for e in debian:
        end = f"-1deb{e['cycle']}_{{arch}}.deb"
        include += targets(f"debian-{e['cycle']}", debian_image(e), "deb", end)
    labels.append("Debian " + " / ".join(str(e["cycle"]) for e in reversed(debian)))

    include += targets("appimage", debian_image(debian[-1]), "appimage", "-{machine}.AppImage")

    ubuntu = pick(
        [e for e in released(fetch("ubuntu")) if e.get("lts") is True],
        2,
        lambda e: f"ubuntu:{e['cycle']}",
    )
    for e in ubuntu:
        end = f"-1ubuntu{e['cycle']}_{{arch}}.deb"
        include += targets(f"ubuntu-{e['cycle']}", f"ubuntu:{e['cycle']}", "deb", end)
    labels.append("Ubuntu " + " / ".join(str(e["cycle"]) for e in reversed(ubuntu)))

    fedora = pick(released(fetch("fedora")), 2, lambda e: f"fedora:{e['cycle']}")
    for e in fedora:
        end = f"-1.fc{e['cycle']}.{{machine}}.rpm"
        include += targets(f"fedora-{e['cycle']}", f"fedora:{e['cycle']}", "rpm", end)
    labels.append("Fedora " + " / ".join(str(e["cycle"]) for e in reversed(fedora)))

    assets = os.environ.get("RELEASED_ASSETS", "").split()
    if assets:
        include = [t for t in include if t["kind"] != "appimage" and not matching(assets, t["glob"])]
        missing = " ".join(t["name"] for t in include)
        labels.append(f"only what the release lacks: {missing or 'nothing'}")

    matrix = json.dumps({"include": include}, separators=(",", ":")) if include else ""
    distros = ", ".join(labels)
    print(f"resolve-matrix: {distros} ({len(include)} jobs)", file=sys.stderr)
    out = os.environ.get("GITHUB_OUTPUT")
    if out:
        with open(out, "a", encoding="utf-8") as fh:
            fh.write(f"matrix={matrix}\ndistros={distros}\n")
    else:
        print(matrix)


if __name__ == "__main__":
    main()
