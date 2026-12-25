"""Map document data model for EasyHammer.

Unified in-memory representation of a map: brushes (solids), entities,
textures, models and the conversions between .map (Quake/GoldSrc) and
.vmf (Valve Source / Portal 2).
"""

from __future__ import annotations

import math
import uuid
from dataclasses import dataclass, field
from typing import Dict, List, Optional

# Re-export the native converter types so the rest of the app uses one model.
from native_map_vmf import (  # noqa: F401  (re-exported for convenience)
    Brush,
    BrushSide,
    Entity,
    MapDocument,
    Plane,
    Vec3,
    parse_map,
    parse_vmf,
    write_map,
    write_vmf,
)


@dataclass
class Texture:
    name: str
    path: str = ""
    width: int = 0
    height: int = 0


@dataclass
class ModelRef:
    """A placed model instance (BEE2.4 integration)."""
    id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    model_path: str = ""
    origin: Vec3 = field(default_factory=lambda: Vec3(0, 0, 0))
    angles: Vec3 = field(default_factory=lambda: Vec3(0, 0, 0))
    scale: Vec3 = field(default_factory=lambda: Vec3(1, 1, 1))
    skin: int = 0
    body: int = 0
    kv: Dict[str, str] = field(default_factory=dict)


class Project:
    """A single map under construction."""

    def __init__(self, name: str = "untitled"):
        self.name = name
        self.path: Optional[str] = None
        self.doc = MapDocument()
        # worldspawn textures used in this map
        self.textures: Dict[str, Texture] = {}
        # placed models (BEE2.4 integration)
        self.models: List[ModelRef] = []
        # active texture for new brushes
        self.active_texture = "tools/toolsskybox"
        self.modified = False

    # ------------------------------------------------------------------ #
    # brushes
    # ------------------------------------------------------------------ #
    def add_brush(self, brush: Brush) -> None:
        self.doc.brushes.append(brush)
        self.modified = True

    def remove_brush(self, index: int) -> None:
        if 0 <= index < len(self.doc.brushes):
            self.doc.brushes.pop(index)
            self.modified = True

    # ------------------------------------------------------------------ #
    # entities
    # ------------------------------------------------------------------ #
    def add_entity(self, ent: Entity) -> None:
        if not ent.id:
            ent.id = str(uuid.uuid4())[:8]
        self.doc.entities.append(ent)
        self.modified = True

    def remove_entity(self, index: int) -> None:
        if 0 <= index < len(self.doc.entities):
            self.doc.entities.pop(index)
            self.modified = True

    def find_entity(self, ent_id: str) -> Optional[Entity]:
        for ent in self.doc.entities:
            if ent.id == ent_id:
                return ent
        return None

    # ------------------------------------------------------------------ #
    # models (BEE2.4)
    # ------------------------------------------------------------------ #
    def add_model(self, model: ModelRef) -> None:
        self.models.append(model)
        self.modified = True

    def remove_model(self, model_id: str) -> None:
        self.models = [m for m in self.models if m.id != model_id]
        self.modified = True

    # ------------------------------------------------------------------ #
    # IO
    # ------------------------------------------------------------------ #
    def load_map(self, text: str, fmt: str = "map") -> None:
        if fmt == "vmf":
            self.doc = parse_vmf(text)
        else:
            self.doc = parse_map(text)
        self.modified = False

    def export_vmf(self) -> str:
        return write_vmf(self.doc)

    def export_map(self) -> str:
        return write_map(self.doc)

    def to_dict(self) -> dict:
        return {
            "name": self.name,
            "textures": {k: v.__dict__ for k, v in self.textures.items()},
            "active_texture": self.active_texture,
            "models": [m.__dict__ for m in self.models],
        }

    @classmethod
    def from_dict(cls, data: dict) -> "Project":
        p = cls(data.get("name", "untitled"))
        p.active_texture = data.get("active_texture", "tools/toolsskybox")
        for name, td in data.get("textures", {}).items():
            p.textures[name] = Texture(**td)
        for md in data.get("models", []):
            m = ModelRef(**md)
            if isinstance(m.origin, dict):
                m.origin = Vec3(**m.origin)
            if isinstance(m.angles, dict):
                m.angles = Vec3(**m.angles)
            if isinstance(m.scale, dict):
                m.scale = Vec3(**m.scale)
            p.models.append(m)
        return p


def new_project(name: str = "untitled") -> Project:
    """Create a new project with a default worldspawn and a small room."""
    p = Project(name)
    p.doc.worldspawn.classname = "worldspawn"
    p.doc.worldspawn.id = "1"
    # default lighting entity
    light = Entity(classname="light", origin=Vec3(256, 256, 256), id="2")
    light.set("_light", "200 200 200 500")
    p.add_entity(light)
    start = Entity(classname="info_player_start", origin=Vec3(128, 128, 128), id="3")
    p.add_entity(start)
    return p
