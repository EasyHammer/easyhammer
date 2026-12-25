"""Portal 2 / Source entity definitions for EasyHammer.

Presets make it easy to place testing-chamber entities. Each entry describes
the classname, default keyvalues and a human-readable label.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Dict, List

from .project import Entity


@dataclass
class EntityDef:
    classname: str
    label: str
    category: str
    default_kv: Dict[str, str] = field(default_factory=dict)
    description: str = ""
    origin: tuple = (0, 0, 0)

    def spawn(self, ent_id: str = "") -> Entity:
        import uuid

        ent = Entity(classname=self.classname, id=ent_id or str(uuid.uuid4())[:8], origin=None)
        for k, v in self.default_kv.items():
            ent.set(k, v)
        if self.origin != (0, 0, 0):
            from .project import Vec3

            ent.origin = Vec3(*self.origin)
        return ent


# --------------------------------------------------------------------------- #
# Portal 2 testing-chamber entities
# --------------------------------------------------------------------------- #

PORTAL2_ENTITIES: List[EntityDef] = [
    # --- player / spawn ----------------------------------------------------
    EntityDef(
        "info_player_start",
        "Player Start",
        "Player",
        {},
        "Where the player begins the chamber.",
        origin=(128, 128, 128),
    ),
    EntityDef(
        "info_player_deathmatch",
        "Player Deathmatch Start",
        "Player",
        {},
        "Multiplayer start point.",
        origin=(128, 128, 128),
    ),
    # --- logic / game ------------------------------------------------------
    EntityDef(
        "game_end",
        "Game End",
        "Logic",
        {},
        "Ends the game when triggered (victory).",
        origin=(0, 0, 0),
    ),
    EntityDef(
        "logic_relay",
        "Logic Relay",
        "Logic",
        {},
        "Relays triggers between entities.",
        origin=(0, 0, 0),
    ),
    EntityDef(
        "logic_branch",
        "Logic Branch",
        "Logic",
        {},
        "Switches behavior based on a true/false state.",
        origin=(0, 0, 0),
    ),
    EntityDef(
        "logic_timer",
        "Logic Timer",
        "Logic",
        {"RefireTime": "1", "Disabled": "0"},
        "Fires outputs on a repeating timer.",
        origin=(0, 0, 0),
    ),
    EntityDef(
        "logic_case",
        "Logic Case",
        "Logic",
        {},
        "Picks one of several outputs based on an input value.",
        origin=(0, 0, 0),
    ),
    # --- buttons / inputs --------------------------------------------------
    EntityDef(
        "func_button",
        "Button",
        "Inputs",
        {"lip": "0", "speed": "100", "wait": "1", "health": "0"},
        "A pressable button used to trigger chamber events.",
        origin=(128, 128, 64),
    ),
    EntityDef(
        "prop_button",
        "Prop Button",
        "Inputs",
        {},
        "A physical prop button for testing chambers.",
        origin=(128, 128, 64),
    ),
    # --- cubes / pickups ---------------------------------------------------
    EntityDef(
        "prop_cube",
        "Weighted Cube",
        "Cubes",
        {},
        "The classic Aperture weighted storage cube.",
        origin=(128, 128, 64),
    ),
    EntityDef(
        "prop_cube_buttons",
        "Weighted Cube (Button)",
        "Cubes",
        {},
        "Cube variant with a button on top.",
        origin=(128, 128, 64),
    ),
    EntityDef(
        "prop_cube_prison",
        "Weighted Cube (Prison)",
        "Cubes",
        {},
        "Prison cube used in old Aperture chambers.",
        origin=(128, 128, 64),
    ),
    # --- portals -----------------------------------------------------------
    EntityDef(
        "prop_portal",
        "Portal",
        "Portals",
        {},
        "Portal surface emitter.",
        origin=(0, 0, 0),
    ),
    # --- doors / elevators -------------------------------------------------
    EntityDef(
        "func_door",
        "Door",
        "Doors",
        {"speed": "100", "wait": "3", "lip": "0"},
        "A sliding door.",
        origin=(256, 128, 64),
    ),
    EntityDef(
        "func_elevator",
        "Elevator",
        "Doors",
        {"speed": "50", "wait": "3"},
        "A testing-chamber elevator platform.",
        origin=(256, 128, 64),
    ),
    # --- hazards -----------------------------------------------------------
    EntityDef(
        "prop_fizzler",
        "Fizzler",
        "Hazards",
        {},
        "Energy field that destroys objects passing through.",
        origin=(0, 0, 0),
    ),
    EntityDef(
        "prop_survival",
        "Survival Prop",
        "Hazards",
        {},
        "Indestructible prop.",
        origin=(0, 0, 0),
    ),
    # --- physics / props ---------------------------------------------------
    EntityDef(
        "prop_dynamic",
        "Dynamic Prop",
        "Props",
        {"model": ""},
        "A non-physics animated/model prop.",
        origin=(0, 0, 0),
    ),
    EntityDef(
        "prop_physics",
        "Physics Prop",
        "Props",
        {"model": ""},
        "A physics-interactive prop.",
        origin=(0, 0, 0),
    ),
    EntityDef(
        "prop_physics_override",
        "Physics Prop Override",
        "Props",
        {"model": ""},
        "Physics prop with overridden properties.",
        origin=(0, 0, 0),
    ),
    # --- light -------------------------------------------------------------
    EntityDef(
        "light",
        "Light",
        "Lighting",
        {"_light": "200 200 200 500"},
        "A light source for the chamber.",
        origin=(256, 256, 256),
    ),
    EntityDef(
        "light_spot",
        "Spot Light",
        "Lighting",
        {"_light": "255 255 255 800"},
        "A directional spot light.",
        origin=(256, 256, 256),
    ),
    # --- camera / cinematic ------------------------------------------------
    EntityDef(
        "point_camera",
        "Camera",
        "Cinematic",
        {},
        "A viewpoint for cutscenes/monitoring.",
        origin=(0, 0, 0),
    ),
]


def entity_defs_by_category() -> Dict[str, List[EntityDef]]:
    cats: Dict[str, List[EntityDef]] = {}
    for d in PORTAL2_ENTITIES:
        cats.setdefault(d.category, []).append(d)
    return cats


def find_def(classname: str) -> EntityDef | None:
    for d in PORTAL2_ENTITIES:
        if d.classname == classname:
            return d
    return None


def spawn_entity(classname: str, ent_id: str = "") -> Entity | None:
    d = find_def(classname)
    if d is None:
        return None
    return d.spawn(ent_id)
