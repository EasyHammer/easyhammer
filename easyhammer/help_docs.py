"""Help system with official Valve docs links and user documentation."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict


@dataclass
class HelpTopic:
    title: str
    url: str
    summary: str


# Official Valve / Source documentation relevant to map making.
VALVE_DOCS: Dict[str, HelpTopic] = {
    "hammer_editor": HelpTopic(
        "Valve Hammer Editor (official)",
        "https://developer.valvesoftware.com/wiki/Hammer_Editor",
        "The official Source engine map editor documentation.",
    ),
    "vmf_format": HelpTopic(
        "Valve Map Format (VMF)",
        "https://developer.valvesoftware.com/wiki/VMF",
        "Technical specification of the .vmf map format used by Portal 2.",
    ),
    "map_format": HelpTopic(
        "Quake Map Format (.map)",
        "https://developer.valvesoftware.com/wiki/Map_format",
        "Reference for the legacy .map brush format.",
    ),
    "portal2_entities": HelpTopic(
        "Portal 2 Entities",
        "https://developer.valvesoftware.com/wiki/Category:Portal_2_Entities",
        "List of Portal 2 entities (func_button, prop_cube, light, etc.).",
    ),
    "vbsp": HelpTopic(
        "VBSP",
        "https://developer.valvesoftware.com/wiki/VBSP",
        "The Source map compiler that turns .vmf into playable levels.",
    ),
    "vrad": HelpTopic(
        "VRAD",
        "https://developer.valvesoftware.com/wiki/VRAD",
        "The Source rad/lighting compiler.",
    ),
    "vvis": HelpTopic(
        "VVIS",
        "https://developer.valvesoftware.com/wiki/VVIS",
        "The Source visibility compiler.",
    ),
    "fgd": HelpTopic(
        "Game Data Files (.fgd)",
        "https://developer.valvesoftware.com/wiki/FGD",
        "Entity definition files used by Hammer editors.",
    ),
    "bee24": HelpTopic(
        "BEE2.4 (BEEMod)",
        "https://github.com/EasyHammer/BEE2.4",
        "BEE2.4 model viewing and element creation (bundled clone).",
    ),
    "trenchbroom": HelpTopic(
        "TrenchBroom",
        "https://github.com/TrenchBroom/TrenchBroom",
        "Map editor core concepts (bundled clone).",
    ),
    "rathammer": HelpTopic(
        "RatHammer",
        "https://github.com/EasyHammer/rathammer",
        "Source Engine level editor concepts (bundled clone).",
    ),
}

USER_DOCS = """
# EasyHammer User Guide

## Welcome
EasyHammer is a unified, easy-to-learn Hammer editor for building Portal 2
testing chambers. It merges BEE2.4 (models/elements), TrenchBroom (map core)
and RatHammer ideas into one program.

## Getting started
1. File > New to create a map.
2. Use the "Prefabs" menu to drop a "Starter Chamber" (room + player start +
   button + cube + door).
3. Use the Entity browser to add lights, buttons, cubes, doors, elevators.
4. Use the Model browser (BEE2.4) to place prop models.
5. File > Export > Portal 2 (.vmf) to save your chamber.

## Controls
- Left panel: Entities, Models (BEE2.4), Textures, Prefabs.
- Center: Top / Front / Side 2D views and a 3D view.
- Right panel: properties of the selected item.
- Bottom: status bar and log.

## Portal 2 export
Export writes a native .vmf file. Compile it with vbsp/vvis/vrad from the
Source SDK to play it in Portal 2.

## Official Valve docs
Use Help > Valve Docs to open the official VMF, entity and compiler docs.

## About
Only the EasyHammer repository is committed to. BEE2.4, TrenchBroom and
RatHammer remain read-only clones.
"""


def get_topic(key: str) -> HelpTopic | None:
    return VALVE_DOCS.get(key)
