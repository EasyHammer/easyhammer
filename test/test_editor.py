"""Integration tests for the EasyHammer editor (headless, no display needed)."""

from __future__ import annotations

from easyhammer.entities import PORTAL2_ENTITIES, spawn_entity
from easyhammer.model_browser import model_browser
from easyhammer.p2_export import export_portal2_vmf, validate_chamber
from easyhammer.prefabs import PREFABS, testing_chamber_starter
from easyhammer.project import Vec3, new_project
from native_map_vmf import parse_map, parse_vmf, write_map


def test_full_chamber_workflow():
    """New project -> starter prefab -> place model -> validate -> export VMF."""
    p = new_project("Chamber 01")

    prefab = testing_chamber_starter(Vec3(0, 0, 0))
    for b in prefab.brushes:
        p.add_brush(b)
    for e in prefab.entities:
        if e.classname:
            p.add_entity(e)

    # place a BEE2.4-style model as prop_dynamic
    mref = model_browser.place(
        type("M", (), {"name": "cube.mdl", "path": "models/cube.mdl",
                       "category": "props"})(),
        Vec3(128, 128, 64),
    )
    p.add_model(mref)
    p.add_entity(model_browser.to_entity(mref))

    # validate
    report = validate_chamber(p)
    assert report.valid, [i.message for i in report.issues]

    # export VMF (Portal 2) and round-trip it
    vmf = export_portal2_vmf(p)
    assert vmf.startswith("// EasyHammer Portal 2 export")
    doc = parse_vmf(vmf)
    assert doc.worldspawn.classname == "worldspawn"
    assert len(doc.brushes) == len(p.doc.brushes)
    back = parse_map(write_map(doc))
    assert back.worldspawn.classname == "worldspawn"

    # export Quake .map
    map_text = p.export_map()
    assert '"classname" "worldspawn"' in map_text


def test_portal2_entity_presets():
    assert len(PORTAL2_ENTITIES) > 10
    classes = {e.classname for e in PORTAL2_ENTITIES}
    for needed in ("func_button", "prop_cube", "info_player_start",
                   "light", "func_door", "func_elevator", "prop_fizzler"):
        assert needed in classes, needed
    for d in PORTAL2_ENTITIES:
        ent = spawn_entity(d.classname)
        assert ent.classname == d.classname
        assert ent.id


def test_all_prefabs_run():
    for name, func in PREFABS.items():
        res = func(Vec3(0, 0, 0))
        assert isinstance(res.brushes, list)
        assert isinstance(res.entities, list)
