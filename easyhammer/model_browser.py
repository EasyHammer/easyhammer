"""BEE2.4 model browser and placement.

Integrates BEE2.4 models into EasyHammer: browse the BEE2.4 clone's model
sources, preview them, and place them as prop_dynamic entities in the map.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional

from .project import Entity, ModelRef, Vec3


@dataclass
class ModelEntry:
    name: str
    path: str          # path to the model file (relative to BEE2.4 root)
    category: str      # e.g. "props", "chars", "weapons"
    size: Vec3 = field(default_factory=lambda: Vec3(0, 0, 0))


class ModelBrowser:
    """Scans BEE2.4 for usable models and manages placed model instances."""

    def __init__(self, bee24_root: Optional[str | Path] = None):
        self.bee24_root = Path(bee24_root) if bee24_root else None
        self.models: List[ModelEntry] = []
        self._indexed = False

    def set_root(self, root: str | Path) -> None:
        self.bee24_root = Path(root)
        self._indexed = False

    def index(self) -> List[ModelEntry]:
        """Index model files under the BEE2.4 root."""
        self.models = []
        if not self.bee24_root or not self.bee24_root.exists():
            return self.models
        exts = {".mdl", ".vmdl", ".obj", ".fbx", ".smd", ".dmxl", ".dmx"}
        for f in sorted(self.bee24_root.rglob("*")):
            if f.is_file() and f.suffix.lower() in exts:
                rel = f.relative_to(self.bee24_root).as_posix()
                category = rel.split("/")[0] if "/" in rel else "root"
                self.models.append(ModelEntry(name=f.name, path=rel, category=category))
        self._indexed = True
        return self.models

    def categories(self) -> List[str]:
        cats = sorted({m.category for m in self.models})
        return cats

    def filter_by_category(self, category: str) -> List[ModelEntry]:
        if category == "all":
            return self.models
        return [m for m in self.models if m.category == category]

    def place(self, entry: ModelEntry, origin: Vec3) -> ModelRef:
        m = ModelRef(model_path=entry.path, origin=origin)
        return m

    def to_entity(self, mref: ModelRef, ent_id: str = "") -> Entity:
        """Convert a placed model ref into a prop_dynamic entity."""
        ent = Entity(classname="prop_dynamic", id=ent_id, origin=mref.origin)
        ent.set("model", mref.model_path)
        ent.set("targetname", mref.id)
        for k, v in mref.kv.items():
            ent.set(k, v)
        return ent


# Singleton used by the UI
model_browser = ModelBrowser()
