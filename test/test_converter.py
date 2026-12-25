"""Round-trip tests for the native .map <-> .vmf converter."""

from __future__ import annotations

from pathlib import Path

from native_map_vmf import convert_file, parse_map, parse_vmf, write_map, write_vmf

FIXTURES = Path(__file__).resolve().parent / "fixtures"


def test_map_to_vmf_round_trip() -> None:
    src = FIXTURES / "p2_chamber.map"
    doc = parse_map(src.read_text(encoding="utf-8"))
    vmf = write_vmf(doc)
    back = parse_vmf(vmf)
    assert back.worldspawn.classname == "worldspawn"
    assert len(back.brushes) == 1
    assert len(back.brushes[0].sides) == 3
    assert [e.classname for e in back.entities] == ["info_player_start"]
    assert all(e.id for e in back.entities)


def test_vmf_to_map_round_trip() -> None:
    src = FIXTURES / "p2_chamber.vmf"
    doc = parse_vmf(src.read_text(encoding="utf-8"))
    assert doc.worldspawn.classname == "worldspawn"
    assert len(doc.brushes) == 1
    assert len(doc.brushes[0].sides) == 3
    assert [e.classname for e in doc.entities] == ["info_player_start"]
    assert all(e.id for e in doc.entities)


def test_cli_convert(tmp_path) -> None:
    out = tmp_path / "out.vmf"
    fmt = convert_file(FIXTURES / "p2_chamber.map", out)
    assert fmt == "vmf"
    assert out.exists()
    assert out.read_text(encoding="utf-8").startswith("// EasyHammer native .vmf converter")
