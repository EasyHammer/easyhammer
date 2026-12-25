"""Texture browser for brush faces."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Dict, List


@dataclass
class TextureEntry:
    name: str
    path: str = ""


class TextureBrowser:
    """Simple texture list. In a full build this would load .vtf/.vtm
    thumbnails from game content (Portal 2 materials)."""

    DEFAULT_TEXTURES = [
        "tools/toolsskybox",
        "tools/toolsnodraw",
        "dev/dev_blendmeasure",
        "dev/dev_monitor_generic",
        "portal/dwall01",
        "portal/dwall02",
        "portal/floor_tilesshort01",
        "models/props/panel",
        "models/debris/panel",
        "models/effects/fizzler",
    ]

    def __init__(self):
        self.textures: List[TextureEntry] = [
            TextureEntry(name=t) for t in self.DEFAULT_TEXTURES
        ]

    def search(self, query: str) -> List[TextureEntry]:
        q = query.lower()
        return [t for t in self.textures if q in t.name.lower()]

    def all(self) -> List[TextureEntry]:
        return self.textures


texture_browser = TextureBrowser()
