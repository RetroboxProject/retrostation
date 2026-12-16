#!/usr/bin/env python3
"""Resolve the distribution matrix of the build, so the workflow never needs
editing when a distribution is released:

  - Debian:  the two latest stable releases
  - Ubuntu:  the latest LTS and the previous LTS
  - Fedora:  the latest release and the previous one

Releases come from endoflife.date and only count once their release date has
passed and their container image exists (checked with `docker manifest
inspect`), so a release announced but not yet on the registry is skipped and
the previous ones are used instead.

Every distribution gets two targets: amd64 (x86_64) and arm64 (aarch64).

Environment (all optional, for testing):
  EOL_API              base URL of the API (file:// works), default https://endoflife.date/api
  TODAY                YYYY-MM-DD, default today (UTC)
  SKIP_IMAGE_CHECK=1   do not query the registry
  IMAGE_REGISTRY       where the images come from, default public.ecr.aws/docker/library (the
                       official images, mirrored: Docker Hub refuses the pulls of the runners
                       from time to time); empty for Docker Hub itself

Writes `matrix` (JSON for fromJSON) and `distros` (text for the job summary) to
$GITHUB_OUTPUT when set, and always prints the result to stderr.
"""
import json
import os
import subprocess
import sys
import time
import urllib.request
from datetime import date, datetime, timezone

API = os.environ.get("EOL_API", "https://endoflife.date/api").rstrip("/")
TODAY = (date.fromisoformat(os.environ["TODAY"]) if os.environ.get("TODAY")
         else datetime.now(timezone.utc).date())

RUNNER_X86 = "ubuntu-latest"
RUNNER_ARM = "ubuntu-24.04-arm"


def fetch(product):
    last = None
    for attempt in range(5):
        try:
            with urllib.request.urlopen(f"{API}/{product}.json", timeout=30) as r:
                return json.load(r)
        except Exception as exc:  # network hiccup: retry, then fail loudly
            last = exc
            time.sleep(2 ** attempt)
    sys.exit(f"resolve-matrix: cannot read {API}/{product}.json: {last}")


def version_key(cycle):
    return tuple(int(p) for p in cycle.split("."))


def released(entries):
    out = []
    for e in entries:
        rd, cycle = e.get("releaseDate"), str(e.get("cycle", ""))
        if not isinstance(rd, str) or not cycle.replace(".", "").isdigit():
            continue
        if date.fromisoformat(rd) <= TODAY:
            out.append(e)
    return sorted(out, key=lambda e: version_key(str(e["cycle"])), reverse=True)


REGISTRY = os.environ.get("IMAGE_REGISTRY", "public.ecr.aws/docker/library").rstrip("/")


def ref(name):
    """The image `name` (as it is on Docker Hub) on the registry that is used."""
    return f"{REGISTRY}/{name}" if REGISTRY else name


def image_exists(image):
    if os.environ.get("SKIP_IMAGE_CHECK") == "1":
        return True
    return subprocess.run(["docker", "manifest", "inspect", image],
                          stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL).returncode == 0


def pick(entries, count, image_of):
    chosen = []
    for e in entries:
        if len(chosen) == count:
            break
        if image_of(e) is None or image_exists(image_of(e)):
            chosen.append(e)
        else:
            print(f"resolve-matrix: skipping {image_of(e)} (no image yet)", file=sys.stderr)
    if len(chosen) < count:
        sys.exit(f"resolve-matrix: found only {len(chosen)} of {count} releases")
    return chosen


def targets(slug, image, kind):
    glob = "*.deb" if kind == "deb" else "*.rpm"
    return [
        {"name": f"{slug}-amd64", "image": image, "kind": kind,
         "runner": RUNNER_X86, "glob": glob},
        {"name": f"{slug}-arm64", "image": image, "kind": kind,
         "runner": RUNNER_ARM, "glob": glob},
    ]


def main():
    include, labels = [], []

    debian = pick(released(fetch("debian")), 2,
                  lambda e: ref(f"debian:{str(e['codename']).lower()}"))
    for e in debian:
        include += targets(f"debian-{e['cycle']}", ref(f"debian:{str(e['codename']).lower()}"), "deb")
    labels.append("Debian " + " / ".join(str(e["cycle"]) for e in reversed(debian)))

    ubuntu = pick([e for e in released(fetch("ubuntu")) if e.get("lts") is True], 2,
                  lambda e: ref(f"ubuntu:{e['cycle']}"))
    for e in ubuntu:
        include += targets(f"ubuntu-{e['cycle']}", ref(f"ubuntu:{e['cycle']}"), "deb")
    labels.append("Ubuntu " + " / ".join(str(e["cycle"]) for e in reversed(ubuntu)))

    fedora = pick(released(fetch("fedora")), 2, lambda e: ref(f"fedora:{e['cycle']}"))
    for e in fedora:
        include += targets(f"fedora-{e['cycle']}", ref(f"fedora:{e['cycle']}"), "rpm")
    labels.append("Fedora " + " / ".join(str(e["cycle"]) for e in reversed(fedora)))

    matrix = json.dumps({"include": include}, separators=(",", ":"))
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
