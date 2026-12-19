#!/usr/bin/env python3
"""Distil the system definitions of retrobox-core into ``resources/systems_db.xml``.

retrobox-core describes each system in a YAML file (``share/systems/<maker>/<system>.yaml``) and
generates ``es_systems.cfg`` from them. The frontend cannot read YAML (and on Android there is no
Python), so it ships the result of that distillation: a ``systemList`` like an ``es_systems.cfg``,
with ``%ROMS%`` where the folder of the ROMs goes. The frontend fills it in (see RomsFolder.cpp).

Systems that only make sense inside Retrobox (its own entries and the PC-game stores) are left out.

    python3 tools/make_systems_db.py ~/src/retrobox-core          # writes resources/systems_db.xml
    python3 tools/make_systems_db.py ~/src/retrobox-core -o other.xml
"""

from __future__ import annotations

import argparse
import subprocess
import sys
import xml.etree.ElementTree as ET
from collections.abc import Mapping
from pathlib import Path
from typing import Any, Final
from xml.dom import minidom

import yaml

# Systems of retrobox-core that exist only in Retrobox
RETROBOX_ONLY_SYSTEMS: Final = frozenset({"steam", "lutris", "heroic"})
RETROBOX_ONLY_DIRS: Final = frozenset({"retrobox"})
# Keys of a YAML that are for Retrobox itself, not for the frontend
RETROBOX_ONLY_KEYS: Final = frozenset({"disc_drive", "bios", "path"})
# What launches a game when nothing better is known (Retrobox's launcher, found in the PATH)
DEFAULT_COMMAND: Final = (
    "retrobox-launch %CONTROLLERSCONFIG% -system %SYSTEM% -rom %ROM% "
    "-gameinfoxml %GAMEINFOXML% -systemname %SYSTEMNAME%"
)
ROMS_PLACEHOLDER: Final = "%ROMS%"


def _core_attributes(properties: Any) -> dict[str, str]:
    """The attributes of a ``<core>``: ``default`` and ``incompatible_extensions``."""
    attributes: dict[str, str] = {}
    if not isinstance(properties, Mapping):
        return attributes
    if properties.get("default") is True:
        attributes["default"] = "true"
    incompatible = properties.get("incompatible_extensions")
    if incompatible:
        attributes["incompatible_extensions"] = (
            " ".join(incompatible) if isinstance(incompatible, list) else str(incompatible)
        )
    return attributes


def _append_emulators(parent: ET.Element, emulators: Any) -> None:
    """Append an ``<emulator>`` with its ``<core>`` nodes for each emulator of the system."""
    if not isinstance(emulators, Mapping):
        return
    for emulator_name, emulator in emulators.items():
        emulator_node = ET.SubElement(parent, "emulator", name=str(emulator_name))
        cores = emulator.get("cores") if isinstance(emulator, Mapping) else None
        if not isinstance(cores, Mapping):
            continue
        for core_name, properties in cores.items():
            core_node = ET.SubElement(emulator_node, "core", **_core_attributes(properties))
            core_node.text = str(core_name)


def _append_system(root: ET.Element, name: str, content: Mapping[str, Any]) -> None:
    """Append the ``<system>`` node of one system."""
    system = ET.SubElement(root, "system")
    ET.SubElement(system, "name").text = name
    ET.SubElement(system, "path").text = f"{ROMS_PLACEHOLDER}/{name}"
    ET.SubElement(system, "command").text = str(content.get("command", DEFAULT_COMMAND))

    for key, value in content.items():
        if key in ("name", "command") or key in RETROBOX_ONLY_KEYS:
            continue
        node = ET.SubElement(system, key)
        if key in ("platform", "extension"):
            node.text = " ".join(value) if isinstance(value, list) else str(value)
        elif key == "emulators":
            _append_emulators(node, value)
        else:
            node.text = "" if value is None else str(value)


def _systems(systems_dir: Path) -> list[tuple[str, Mapping[str, Any]]]:
    """Every system to ship, sorted by name."""
    found: list[tuple[str, Mapping[str, Any]]] = []
    for path in sorted(systems_dir.rglob("*.yaml")):
        if path.parent.name in RETROBOX_ONLY_DIRS:
            continue
        data = yaml.safe_load(path.read_text(encoding="utf-8"))
        if not isinstance(data, Mapping) or not data:
            continue
        name, content = next(iter(data.items()))
        if isinstance(content, Mapping) and name not in RETROBOX_ONLY_SYSTEMS:
            found.append((str(name), content))
    return sorted(found, key=lambda item: item[0])


def _revision(core_dir: Path) -> str:
    """The commit of retrobox-core the data comes from (the date, if it is not a repository)."""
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
    root = ET.Element("systemList", version=_revision(core_dir))
    for name, content in _systems(core_dir / "share" / "systems"):
        _append_system(root, name, content)

    pretty = minidom.parseString(ET.tostring(root, "utf-8")).toprettyxml(indent="\t")
    lines = [
        line for line in pretty.splitlines()
        if line.strip() and not line.lstrip().startswith("<?xml")
    ]
    return "\n".join(['<?xml version="1.0" encoding="UTF-8"?>', *lines]) + "\n"


def main() -> int:
    """Write the database."""
    parser = argparse.ArgumentParser(description=__doc__.split("\n", maxsplit=1)[0])
    parser.add_argument("core_dir", type=Path, help="a checkout of retrobox-core")
    parser.add_argument(
        "-o", "--output", type=Path,
        default=Path(__file__).resolve().parent.parent / "resources" / "systems_db.xml",
    )
    arguments = parser.parse_args()

    if not (arguments.core_dir / "share" / "systems").is_dir():
        print(f"{arguments.core_dir}: no share/systems in it", file=sys.stderr)
        return 1

    arguments.output.write_text(build(arguments.core_dir), encoding="utf-8")
    print(f"{arguments.output}: written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
