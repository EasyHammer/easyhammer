"""Portal 2 testing-chamber prefabs.

Each prefab returns a list of (Brush) and (Entity) that can be dropped into a
project at a given origin. This makes chamber building fast and intuitive.
"""

from __future__ import annotations

from dataclasses import dataclass
from typing import List, Tuple

from .project import Brush, BrushSide, Entity, Plane, Vec3


def _side(p1: Vec3, p2: Vec3, p3: Vec3, tex: str = "tools/toolsskybox") -> BrushSide:
    return BrushSide(
        plane=Plane(p1, p2, p3),
        texture=tex,
        u_axis=Vec3(1, 0, 0),
        u_shift=0,
        v_axis=Vec3(0, 1, 0),
        v_shift=0,
        rotation=0,
        scale=1,
    )


def _box(minp: Vec3, maxp: Vec3, tex: str = "tools/toolsskybox") -> Brush:
    """Build a box brush from min/max corners."""
    x0, y0, z0 = minp.x, minp.y, minp.z
    x1, y1, z1 = maxp.x, maxp.y, maxp.z
    b = Brush()
    # bottom
    b.sides.append(_side(Vec3(x0, y0, z0), Vec3(x1, y0, z0), Vec3(x1, y1, z0), tex))
    # top
    b.sides.append(_side(Vec3(x0, y0, z1), Vec3(x0, y1, z1), Vec3(x1, y1, z1), tex))
    # front
    b.sides.append(_side(Vec3(x0, y0, z0), Vec3(x0, y0, z1), Vec3(x1, y0, z1), tex))
    # back
    b.sides.append(_side(Vec3(x1, y1, z0), Vec3(x1, y1, z1), Vec3(x0, y1, z1), tex))
    # left
    b.sides.append(_side(Vec3(x0, y0, z0), Vec3(x0, y1, z0), Vec3(x0, y1, z1), tex))
    # right
    b.sides.append(_side(Vec3(x1, y1, z0), Vec3(x1, y0, z0), Vec3(x1, y0, z1), tex))
    return b


@dataclass
class PrefabResult:
    brushes: List[Brush]
    entities: List[Entity]


# --------------------------------------------------------------------------- #
# Prefabs
# --------------------------------------------------------------------------- #

def simple_room(origin: Vec3 = Vec3(0, 0, 0), size: Vec3 = Vec3(512, 512, 512)) -> PrefabResult:
    """A sealed testing-chamber room with a concrete wall texture."""
    minp = origin
    maxp = Vec3(origin.x + size.x, origin.y + size.y, origin.z + size.z)
    b = _box(minp, maxp, "concrete/concrete_bts_modular_wall001a")
    # make interior faces nodraw except floor
    return PrefabResult(brushes=[b], entities=[])


def button_panel(origin: Vec3 = Vec3(0, 0, 0)) -> PrefabResult:
    """A func_button mounted on a small wall panel."""
    ox, oy, oz = origin.x, origin.y, origin.z
    panel = _box(
        Vec3(ox - 64, oy - 8, oz),
        Vec3(ox + 64, oy + 8, oz + 128),
        "models/debris/panel_texture",
    )
    ent = Entity(classname="func_button", id="", origin=Vec3(ox, oy, oz + 64))
    ent.set("lip", "0")
    ent.set("speed", "100")
    ent.set("wait", "1")
    ent.set("targetname", "chamber_button")
    return PrefabResult(brushes=[panel], entities=[ent])


def weighted_cube(origin: Vec3 = Vec3(0, 0, 0)) -> PrefabResult:
    """A weighted storage cube on a small pedestal."""
    ox, oy, oz = origin.x, origin.y, origin.z
    pedestal = _box(Vec3(ox - 16, oy - 16, oz), Vec3(ox + 16, oy + 16, oz + 8),
                    "models/debris/pedestal")
    ent = Entity(classname="prop_cube", id="", origin=Vec3(ox, oy, oz + 20))
    return PrefabResult(brushes=[pedestal], entities=[ent])


def door(origin: Vec3 = Vec3(0, 0, 0), size: Vec3 = Vec3(64, 16, 128)) -> PrefabResult:
    """A sliding func_door."""
    ox, oy, oz = origin.x, origin.y, origin.z
    d = _box(Vec3(ox, oy, oz), Vec3(ox + size.x, oy + size.y, oz + size.z),
             "models/props/door_texture")
    ent = Entity(classname="func_door", id="", origin=Vec3(ox, oy, oz))
    ent.set("speed", "100")
    ent.set("wait", "3")
    ent.set("lip", "0")
    ent.set("targetname", "chamber_door")
    return PrefabResult(brushes=[d], entities=[ent])


def elevator(origin: Vec3 = Vec3(0, 0, 0), size: Vec3 = Vec3(128, 128, 16)) -> PrefabResult:
    """A testing-chamber elevator platform."""
    ox, oy, oz = origin.x, origin.y, origin.z
    plat = _box(Vec3(ox, oy, oz), Vec3(ox + size.x, oy + size.y, oz + size.z),
                "models/props/elevator_platform")
    ent = Entity(classname="func_elevator", id="", origin=Vec3(ox + size.x / 2, oy + size.y / 2, oz))
    ent.set("speed", "50")
    ent.set("wait", "3")
    ent.set("targetname", "chamber_elevator")
    return PrefabResult(brushes=[plat], entities=[ent])


def fizzler_field(origin: Vec3 = Vec3(0, 0, 0), size: Vec3 = Vec3(256, 8, 256)) -> PrefabResult:
    """A fizzler energy field (kill trigger)."""
    ox, oy, oz = origin.x, origin.y, origin.z
    f = _box(Vec3(ox, oy, oz), Vec3(ox + size.x, oy + size.y, oz + size.z),
             "models/effects/fizzler")
    ent = Entity(classname="prop_fizzler", id="", origin=Vec3(ox + size.x / 2, oy + size.y / 2, oz))
    return PrefabResult(brushes=[f], entities=[ent])


def testing_chamber_starter(origin: Vec3 = Vec3(0, 0, 0)) -> PrefabResult:
    """A complete starter chamber: room + player start + button + cube + door."""
    ox, oy, oz = origin.x, origin.y, origin.z
    room = simple_room(Vec3(ox, oy, oz), Vec3(1024, 1024, 768))
    start = Entity(classname="info_player_start", id="",
                   origin=Vec3(ox + 512, oy + 512, oz + 64))
    light = Entity(classname="light", id="",
                   origin=Vec3(ox + 512, oy + 512, oz + 700))
    light.set("_light", "200 200 200 800")
    btn = button_panel(Vec3(ox + 900, oy + 512, oz + 64))
    cube = weighted_cube(Vec3(ox + 400, oy + 400, oz + 64))
    dr = door(Vec3(ox + 512, oy + 990, oz + 100))
    # light entity already has origin set
    entities = [start, light, btn.entities[0] if btn.entities else Entity(), cube.entities[0] if cube.entities else Entity(), dr.entities[0] if dr.entities else Entity()]
    entities = [e for e in entities if e.classname]
    brushes = room.brushes + btn.brushes + cube.brushes + dr.brushes
    return PrefabResult(brushes=brushes, entities=entities)


PREFABS = {
    "simple_room": simple_room,
    "button_panel": button_panel,
    "weighted_cube": weighted_cube,
    "door": door,
    "elevator": elevator,
    "fizzler_field": fizzler_field,
    "testing_chamber_starter": testing_chamber_starter,
}
