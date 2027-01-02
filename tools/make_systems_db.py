#!/usr/bin/env python3
"""Write ``resources/systems_db.xml`` from the systems of retrobox-core.

retrobox-core says what each system is in a YAML file (``share/systems/<maker>/<system>.yaml``)
and writes ``es_systems.cfg`` from them. The frontend cannot read YAML (and on Android there is no
Python), so it ships that same list, written by the same code, with ``%ROMS%`` where the folder of
the ROMs goes. Without Retrobox it is the list of systems (see RomsFolder.cpp), and on Android what
``config/systems.xml`` is read over.

Systems that only make sense inside Retrobox (its own entries and the PC-game stores) are left out.

    python3 tools/make_systems_db.py ~/src/retrobox-core            # writes it
    python3 tools/make_systems_db.py ~/src/retrobox-core --check    # fails if it is not up to date
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Final

OUTPUT: Final = Path(__file__).resolve().parent.parent / "resources" / "systems_db.xml"
# Systems of retrobox-core that exist only in Retrobox
RETROBOX_ONLY_SYSTEMS: Final = frozenset({"steam", "lutris", "heroic"})
RETROBOX_ONLY_DIRS: Final = frozenset({"retrobox"})
# What launches a game when nothing better is known (Retrobox's launcher, found in the PATH)
COMMAND: Final = (
    "retrobox-launch %CONTROLLERSCONFIG% -system %SYSTEM% -rom %ROM% "
    "-gameinfoxml %GAMEINFOXML% -systemname %SYSTEMNAME% -emulator %EMULATOR% -core %CORE%"
)
_VERSION: Final = re.compile(r'<systemList version="[^"]*">')


def _revision(core_dir: Path) -> str:
    """The commit of retrobox-core the data comes from (``unknown`` if it is not a repository)."""
    try:
        result = subprocess.run(
            ["git", "-C", str(core_dir), "log", "-1", "--format=%cs-%h"],
            check=True, capture_output=True, text=True,
        )
        return result.stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def build(core_dir: Path) -> str:
    """The text of ``systems_db.xml`` for a checkout of retrobox-core."""
    sys.path.insert(0, str(core_dir / "lib"))
    # pylint: disable=import-outside-toplevel,import-error  # the ones of that checkout
    from retrobox.startup.frontend_conf.system_list_generator import append_system, to_pretty_xml
    from retrobox.systems import load_systems

    makers = sorted((core_dir / "share" / "systems").iterdir())
    folders = [path for path in makers if path.is_dir() and path.name not in RETROBOX_ONLY_DIRS]
    root = ET.Element("systemList", version=_revision(core_dir))
    for name, system in sorted(load_systems(folders, ignored=True).items()):
        if name not in RETROBOX_ONLY_SYSTEMS:
            append_system(root, name, system, f"%ROMS%/{name}", COMMAND)
    return to_pretty_xml(root) + "\n"


def main() -> int:
    """Write the list, or say whether it is the one of retrobox-core."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n", maxsplit=1)[0])
    parser.add_argument("core_dir", type=Path, help="a checkout of retrobox-core")
    parser.add_argument("--check", action="store_true", help="write nothing: fail if it is old")
    arguments = parser.parse_args()

    if not (arguments.core_dir / "share" / "systems").is_dir():
        print(f"{arguments.core_dir}: no share/systems in it", file=sys.stderr)
        return 1

    text = build(arguments.core_dir.resolve())
    if not arguments.check:
        OUTPUT.write_text(text, encoding="utf-8")
        print(f"{OUTPUT}: written")
        return 0
    # (the version is the commit: it changes with nothing new in the systems)
    if _VERSION.sub("", text) != _VERSION.sub("", OUTPUT.read_text(encoding="utf-8")):
        print(f"{OUTPUT} is not the one of retrobox-core: run tools/make_systems_db.py",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
