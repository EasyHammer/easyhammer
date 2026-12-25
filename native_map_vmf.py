"""
native_map_vmf.py
=================
Native .map <-> .vmf file converter for the EasyHammer unified map editor.

This module reads and writes both the Quake/GoldSrc-style ``.map`` format
and the Valve Source ``.vmf`` (Valve Map Format) used by Portal 2 and other
Source engine games. It is pure-Python (no third-party dependencies) so it
works on Linux, Windows, and macOS.

Formats supported (best-effort):
  * .map  - brush-based map entities with "(x y z)" vertex planes
  * .vmf  - Valve Map Format with solids, sides, and entities

Usage
-----
    python -m native_map_vmf convert input.map output.vmf
    python -m native_map_vmf convert input.vmf output.map
    python -m native_map_vmf --help

Only the "easyhammer" repository is committed to. BEE2.4, TrenchBroom and
rathammer are read-only clones and are never committed to.
"""

from __future__ import annotations

import argparse
import math
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, Tuple


# ---------------------------------------------------------------------------
# Vector / plane helpers
# ---------------------------------------------------------------------------

@dataclass(frozen=True)
class Vec3:
    x: float
    y: float
    z: float

    def __iter__(self):
        return iter((self.x, self.y, self.z))

    @classmethod
    def parse(cls, s: str) -> "Vec3":
        parts = s.split()
        if len(parts) != 3:
            raise ValueError(f"Expected 3 components, got {parts!r}")
        return cls(float(parts[0]), float(parts[1]), float(parts[2]))

    def to_map(self) -> str:
        return f"({self.x} {self.y} {self.z})"

    def to_vmf(self) -> str:
        return f"{self.x} {self.y} {self.z}"

    def __str__(self) -> str:
        return self.to_vmf()


@dataclass
class Plane:
    """A plane defined by three points (a .map brush side plane)."""
    p1: Vec3
    p2: Vec3
    p3: Vec3

    @classmethod
    def parse_triple(cls, a: str, b: str, c: str) -> "Plane":
        return Plane(Vec3.parse(a), Vec3.parse(b), Vec3.parse(c))


# ---------------------------------------------------------------------------
# Brush side
# ---------------------------------------------------------------------------

@dataclass
class BrushSide:
    """A single side of a brush."""
    plane: Plane
    texture: str
    u_axis: Vec3
    u_shift: float
    v_axis: Vec3
    v_shift: float
    rotation: float
    scale: float

    # vmf-specific
    vmf_u_shift: float = 0.0
    vmf_v_shift: float = 0.0

    def to_map_line(self) -> str:
        return (
            f"{self.plane.p1.to_map()} {self.plane.p2.to_map()} {self.plane.p3.to_map()} "
            f"{self.texture} "
            f"{self.u_axis.to_vmf()} {self.u_shift} "
            f"{self.v_axis.to_vmf()} {self.v_shift} "
            f"{self.rotation} {self.scale}"
        )


@dataclass
class Brush:
    sides: List[BrushSide] = field(default_factory=list)


# ---------------------------------------------------------------------------
# Entity
# ---------------------------------------------------------------------------

@dataclass
class Entity:
    classname: str = ""
    origin: Optional[Vec3] = None
    id: str = ""
    # arbitrary keyvalues
    kv: Dict[str, str] = field(default_factory=dict)

    def get(self, key: str, default: str = "") -> str:
        return self.kv.get(key, default)

    def set(self, key: str, value: str) -> None:
        self.kv[key] = value


# ---------------------------------------------------------------------------
# Map document (unified internal representation)
# ---------------------------------------------------------------------------

@dataclass
class MapDocument:
    worldspawn: Entity = field(default_factory=Entity)
    entities: List[Entity] = field(default_factory=list)
    brushes: List[Brush] = field(default_factory=list)  # brushes belonging to worldspawn
    version: str = "100"
    editor_version: str = "400"
    editor_build: str = "4857"


# ===========================================================================
# .map parsing (Quake / GoldSrc style)
# ===========================================================================

_MAP_TEXTURE_RE = re.compile(r'^\S+')


def _is_map_comment(line: str) -> bool:
    return line.lstrip().startswith("//")


def parse_map(text: str) -> MapDocument:
    """Parse a .map text into a MapDocument."""
    doc = MapDocument()
    lines = text.splitlines()
    i = 0
    n = len(lines)

    while i < n:
        line = lines[i].rstrip("\n")
        stripped = line.strip()

        if not stripped or _is_map_comment(stripped):
            i += 1
            continue

        if stripped == "{":
            # Could be an entity or a brush.
            ent, i = _parse_map_entity_or_brush(lines, i, n)
            if ent is None:
                continue
            if ent.classname == "worldspawn":
                # worldspawn brushes belong to the world, not the entity
                world_brushes = getattr(ent, "_brushes", None)
                if world_brushes:
                    doc.brushes.extend(world_brushes)
                    try:
                        del ent._brushes
                    except AttributeError:
                        pass
                doc.worldspawn = ent
            else:
                doc.entities.append(ent)
        else:
            i += 1

    return doc


def _parse_map_entity_or_brush(lines: List[str], i: int, n: int) -> Tuple[Optional[Entity], int]:
    """Parse one brace-delimited block starting at lines[i] == '{'.

    Returns (entity, new_index). entity may be None if it was a bare brush.
    """
    # collect keyvalues until we hit a brush (starts with '(') or '}'
    kv: Dict[str, str] = {}
    classname = ""
    origin: Optional[Vec3] = None
    ent_id = ""

    i += 1  # skip '{'
    brushes: List[Brush] = []

    while i < n:
        stripped = lines[i].strip()
        if not stripped or _is_map_comment(stripped):
            i += 1
            continue
        if stripped == "}":
            i += 1
            break
        if stripped == "{":
            # A nested brace block inside an entity is a brush: { side... }
            brush, i = _parse_map_brush(lines, i, n)
            if brush:
                brushes.append(brush)
            continue
        # keyvalue: "key" "value"
        m = re.match(r'^"([^"]*)"\s+"([^"]*)"$', stripped)
        if m:
            key, val = m.group(1), m.group(2)
            kv[key] = val
            if key == "classname":
                classname = val
            elif key == "origin":
                try:
                    origin = Vec3.parse(val)
                except ValueError:
                    origin = None
            elif key == "id":
                ent_id = val
            i += 1
            continue
        i += 1

    ent = Entity(classname=classname, origin=origin, id=ent_id, kv=kv)
    # attach brushes to worldspawn; other entities keep their brushes in kv? 
    # We store brushes on the entity via a hidden attribute.
    if brushes:
        ent._brushes = brushes  # type: ignore[attr-defined]
    return ent, i


def _parse_map_brush(lines: List[str], i: int, n: int) -> Tuple[Optional[Brush], int]:
    """Parse a brush block:
        {
          (p1) (p2) (p3) texture uaxis ushift vaxis vshift rotation scale
          ...
        }
    """
    brush = Brush()
    i += 1  # skip outer '{' of brush
    while i < n:
        stripped = lines[i].strip()
        if not stripped or _is_map_comment(stripped):
            i += 1
            continue
        if stripped == "}":
            i += 1
            break
        # expect a side line
        # (x y z) (x y z) (x y z) TEXTURE ux uy uz ushift vx vy vz vshift rot scale
        m = re.match(
            r'^\(\s*([^)]+?)\s*\)\s*\(\s*([^)]+?)\s*\)\s*\(\s*([^)]+?)\s*\)\s+(\S+)'
            r'\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s+(\S+)\s*$',
            stripped,
        )
        if not m:
            # try looser parse
            i += 1
            continue
        p1 = Vec3.parse(m.group(1))
        p2 = Vec3.parse(m.group(2))
        p3 = Vec3.parse(m.group(3))
        texture = m.group(4)
        u_axis = Vec3(float(m.group(5)), float(m.group(6)), float(m.group(7)))
        u_shift = float(m.group(8))
        v_axis = Vec3(float(m.group(9)), float(m.group(10)), float(m.group(11)))
        v_shift = float(m.group(12))
        rotation = float(m.group(13))
        scale = float(m.group(14))
        brush.sides.append(BrushSide(
            plane=Plane(p1, p2, p3),
            texture=texture,
            u_axis=u_axis,
            u_shift=u_shift,
            v_axis=v_axis,
            v_shift=v_shift,
            rotation=rotation,
            scale=scale,
        ))
        i += 1
    return brush, i


# ===========================================================================
# .map writing
# ===========================================================================

def _fmt_vec_map(v: Vec3) -> str:
    # round to avoid noise but keep precision
    return f"({v.x} {v.y} {v.z})"


def write_map(doc: MapDocument) -> str:
    out: List[str] = []
    out.append("// EasyHammer native .map converter")
    out.append("// Converted from .vmf / .map")
    out.append("")
    out.append("{")
    out.append('  "classname" "worldspawn"')
    out.append('  "id" "1"')
    if doc.worldspawn.origin is not None:
        out.append(f'  "origin" "{doc.worldspawn.origin.to_vmf()}"')
    for k, v in doc.worldspawn.kv.items():
        if k in ("classname", "id", "origin"):
            continue
        out.append(f'  "{k}" "{v}"')
    # world brushes
    for brush in doc.brushes:
        out.append("  {")
        for side in brush.sides:
            out.append(f"    {side.to_map_line()}")
        out.append("  }")
    out.append("}")

    # entities
    for ent in doc.entities:
        out.append("{")
        if ent.classname:
            out.append(f'  "classname" "{ent.classname}"')
        if ent.id:
            out.append(f'  "id" "{ent.id}"')
        if ent.origin is not None:
            out.append(f'  "origin" "{ent.origin.to_vmf()}"')
        for k, v in ent.kv.items():
            if k in ("classname", "id", "origin"):
                continue
            out.append(f'  "{k}" "{v}"')
        # entity brushes
        brushes = getattr(ent, "_brushes", None)
        if brushes:
            for brush in brushes:
                out.append("  {")
                for side in brush.sides:
                    out.append(f"    {side.to_map_line()}")
                out.append("  }")
        out.append("}")
    return "\n".join(out) + "\n"


# ===========================================================================
# .vmf parsing
# ===========================================================================

# VMF is brace-based. A block is introduced by a keyword then "{":
#   versioninfo { ... }
#   world { ... solids ... }
#   entity { ... [solids] }
#   solid { ... sides ... }
#   side { ... }
# Keyvalues inside are "key" "value".

_IDENT_RE = re.compile(r'^"([^"]*)"\s+"((?:[^"\\]|\\.)*)"$')
# Block keywords that carry typed nested content.
_NESTED_BLOCK_KEYWORDS = {"world", "entity", "solid", "side"}


def _skip_blanks_and_comments(lines: List[str], i: int, n: int) -> int:
    while i < n:
        s = lines[i].strip()
        if not s or s.startswith("//"):
            i += 1
        else:
            break
    return i


def _parse_kv_line(stripped: str) -> Optional[Tuple[str, str]]:
    m = _IDENT_RE.match(stripped)
    if m:
        return m.group(1), m.group(2)
    return None


def _parse_vmf_block_contents(lines: List[str], i: int, n: int) -> Tuple[Dict, int]:
    """Parse the contents of a {...} block (the opening "{" was already consumed).

    Returns (block_dict, new_index) where block_dict has "_type", "kv" and any
    nested typed children.
    """
    kv: Dict[str, str] = {}
    children: List[Dict] = []
    i = _skip_blanks_and_comments(lines, i, n)
    while i < n:
        stripped = lines[i].strip()
        if not stripped or stripped.startswith("//"):
            i += 1
            continue
        if stripped == "}":
            i += 1
            break
        if stripped == "{":
            # bare nested block without a keyword - treat as generic child
            child, i = _parse_vmf_block_contents(lines, i + 1, n)
            children.append(child)
            continue
        if stripped in _NESTED_BLOCK_KEYWORDS:
            # typed nested block: keyword then "{"
            block_type = stripped
            i += 1
            i = _skip_blanks_and_comments(lines, i, n)
            if i < n and lines[i].strip() == "{":
                i += 1  # consume "{"
            child, i = _parse_vmf_block_contents(lines, i, n)
            child["_type"] = block_type
            children.append(child)
            continue
        # keyvalue
        parsed = _parse_kv_line(stripped)
        if parsed:
            key, val = parsed
            kv[key] = val
            i += 1
            continue
        i += 1
    return {"_type": "", "kv": kv, "children": children}, i


def parse_vmf(text: str) -> MapDocument:
    """Parse a .vmf text into a MapDocument."""
    doc = MapDocument()
    lines = text.splitlines()
    n = len(lines)
    i = 0

    while i < n:
        stripped = lines[i].strip()
        if not stripped or stripped.startswith("//"):
            i += 1
            continue
        if stripped == "}" or stripped == "{":
            i += 1
            continue
        # A top-level block keyword (versioninfo, world, entity, ...)
        block_type = stripped
        i += 1
        i = _skip_blanks_and_comments(lines, i, n)
        if i < n and lines[i].strip() == "{":
            i += 1  # consume "{"
        block, i = _parse_vmf_block_contents(lines, i, n)
        block["_type"] = block_type

        bt = block_type.lower()
        if bt == "world":
            doc.worldspawn = _block_to_entity(block)
            for child in block.get("children", []):
                if child.get("_type") == "solid":
                    doc.brushes.append(_solid_to_brush(child))
        elif bt == "entity":
            ent = _block_to_entity(block)
            for child in block.get("children", []):
                if child.get("_type") == "solid":
                    brushes = getattr(ent, "_brushes", None)
                    if brushes is None:
                        brushes = []
                        ent._brushes = brushes  # type: ignore[attr-defined]
                    brushes.append(_solid_to_brush(child))
            doc.entities.append(ent)
        # versioninfo / visgroups / viewsettings / logical_world are metadata;
        # we intentionally do not turn them into map entities.
    return doc


def _block_to_entity(block: Dict) -> Entity:
    ent = Entity()
    kv = block.get("kv", {})
    ent.classname = kv.get("classname", "")
    ent.id = kv.get("id", "")
    origin = kv.get("origin", "")
    if origin:
        try:
            ent.origin = Vec3.parse(origin)
        except ValueError:
            ent.origin = None
    for k, v in kv.items():
        if k in ("classname", "id", "origin"):
            continue
        ent.kv[k] = v
    return ent


def _solid_to_brush(solid: Dict) -> Brush:
    brush = Brush()
    kv = solid.get("kv", {})
    sides = [c for c in solid.get("children", []) if c.get("_type") == "side"]
    for side in sides:
        side_kv = side.get("kv", {})
        plane = _parse_vmf_plane(side_kv)
        texture = side_kv.get("material", side_kv.get("texture", ""))
        # VMF stores uaxis/vaxis as "x y z shift" (4 values)
        u_axis, u_shift = _split_axis_shift(side_kv.get("uaxis", "1 0 0 0"))
        v_axis, v_shift = _split_axis_shift(side_kv.get("vaxis", "0 1 0 0"))
        rotation = float(side_kv.get("rotation", "0") or 0)
        scale = float(side_kv.get("scale", "1") or 1)
        brush.sides.append(BrushSide(
            plane=plane, texture=texture, u_axis=u_axis, u_shift=u_shift,
            v_axis=v_axis, v_shift=v_shift, rotation=rotation, scale=scale,
            vmf_u_shift=u_shift,
            vmf_v_shift=v_shift,
        ))
    return brush


def _split_axis_shift(value: str) -> Tuple[Vec3, float]:
    """Split a VMF axis string "x y z shift" into a Vec3 and a shift float."""
    parts = value.split()
    if len(parts) >= 4:
        return Vec3(float(parts[0]), float(parts[1]), float(parts[2])), float(parts[3])
    if len(parts) == 3:
        return Vec3.parse(value), 0.0
    return Vec3(1, 0, 0), 0.0



def _parse_vmf_plane(side_kv: Dict[str, str]) -> Plane:
    """Reconstruct a 3-point plane from a side's keyvalues.

    VMF stores a side's plane implicitly. When a "plane" key with 9 numbers is
    present we use it; otherwise we fall back to an axis-aligned plane.
    """
    plane_str = side_kv.get("plane", "")
    if plane_str:
        parts = plane_str.split()
        if len(parts) == 9:
            try:
                return Plane(
                    Vec3(float(parts[0]), float(parts[1]), float(parts[2])),
                    Vec3(float(parts[3]), float(parts[4]), float(parts[5])),
                    Vec3(float(parts[6]), float(parts[7]), float(parts[8])),
                )
            except ValueError:
                pass
    # fallback axis-aligned plane in XY at z=0
    return Plane(Vec3(0, 0, 0), Vec3(1, 0, 0), Vec3(0, 1, 0))


# ===========================================================================
# .vmf writing
# ===========================================================================

def _escape_vmf(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def write_vmf(doc: MapDocument) -> str:
    out: List[str] = []
    out.append("// EasyHammer native .vmf converter")
    out.append("versioninfo")
    out.append("{")
    out.append(f'  "editorversion" "{doc.editor_version}"')
    out.append(f'  "editorbuild" "{doc.editor_build}"')
    out.append(f'  "mapversion" "{doc.version}"')
    out.append(f'  "formatversion" "{doc.version}"')
    out.append('  "prefab" "0"')
    out.append("}")
    out.append("")
    out.append("visgroups")
    out.append("{")
    out.append('  "id" "1"')
    out.append('  "name" "Default"')
    out.append("}")
    out.append("")
    out.append("visgroupshown")
    out.append("{")
    out.append('  "id" "1"')
    out.append("}")
    out.append("")
    out.append("logical_world")
    out.append("{")
    out.append("}")
    out.append("")
    out.append("viewsettings")
    out.append("{")
    out.append('  "zoom" "1"')
    out.append('  "camera" "0 0 0"')
    out.append("}")
    out.append("")

    # world
    out.append("world")
    out.append("{")
    out.append(f'  "id" "1"')
    out.append(f'  "classname" "worldspawn"')
    if doc.worldspawn.origin is not None:
        out.append(f'  "origin" "{doc.worldspawn.origin.to_vmf()}"')
    for k, v in doc.worldspawn.kv.items():
        if k in ("classname", "id", "origin"):
            continue
        out.append(f'  "{_escape_vmf(k)}" "{_escape_vmf(v)}"')
    # solids
    solid_id = 2
    for brush in doc.brushes:
        solid_id = _write_vmf_solid(out, brush, solid_id)
    out.append("}")
    out.append("")

    # entities
    ent_id = solid_id
    for ent in doc.entities:
        ent_id += 1
        out.append("entity")
        out.append("{")
        out.append(f'  "id" "{ent_id}"')
        if ent.classname:
            out.append(f'  "classname" "{_escape_vmf(ent.classname)}"')
        if ent.origin is not None:
            out.append(f'  "origin" "{ent.origin.to_vmf()}"')
        if ent.id:
            out.append(f'  "targetname" "{_escape_vmf(ent.id)}"')
        for k, v in ent.kv.items():
            if k in ("classname", "id", "origin"):
                continue
            out.append(f'  "{_escape_vmf(k)}" "{_escape_vmf(v)}"')
        brushes = getattr(ent, "_brushes", None)
        if brushes:
            for brush in brushes:
                # give each entity-owned solid its own id
                ent_id += 1
                ent_id = _write_vmf_solid(out, brush, ent_id)
        out.append("}")
        out.append("")

    return "\n".join(out) + "\n"


def _write_vmf_solid(out: List[str], brush: Brush, start_id: int) -> int:
    sid = start_id
    out.append("solid")
    out.append("{")
    out.append(f'  "id" "{sid}"')
    side_id = 1
    for side in brush.sides:
        out.append("  side")
        out.append("  {")
        out.append(f'    "id" "{side_id}"')
        out.append(f'    "plane" "{side.plane.p1.to_vmf()} {side.plane.p2.to_vmf()} {side.plane.p3.to_vmf()}"')
        out.append(f'    "material" "{_escape_vmf(side.texture)}"')
        out.append(f'    "uaxis" "{side.u_axis.to_vmf()} {side.u_shift}"')
        out.append(f'    "vaxis" "{side.v_axis.to_vmf()} {side.v_shift}"')
        out.append(f'    "rotation" "{side.rotation}"')
        out.append(f'    "scale" "{side.scale}"')
        out.append("  }")
        side_id += 1
    out.append("}")
    return sid + 1


# ===========================================================================
# High-level convert
# ===========================================================================

def detect_format(text: str) -> str:
    """Return 'vmf' or 'map' based on content heuristics."""
    lines = text.splitlines()
    # Scan the first few non-comment lines for VMF-specific markers.
    for line in lines[:8]:
        s = line.strip()
        if not s or s.startswith("//"):
            continue
        if s in ("versioninfo", "world", "entity", "solid", "side"):
            return "vmf"
        if s.startswith('"classname"') or s.startswith('"id"'):
            # Could be either; .map entities usually lead with classname too,
            # but VMF top-level blocks use keywords first. Default to map.
            return "map"
    # Fall back to map (Quake/GoldSrc style).
    return "map"


def convert(text: str, src_fmt: Optional[str] = None) -> Tuple[str, str]:
    """Convert map text. Returns (output_text, dst_format)."""
    if src_fmt is None:
        src_fmt = detect_format(text)
    if src_fmt == "vmf":
        doc = parse_vmf(text)
        return write_map(doc), "map"
    else:
        doc = parse_map(text)
        return write_vmf(doc), "vmf"


def convert_file(src: Path, dst: Path, src_fmt: Optional[str] = None,
                 dst_fmt: Optional[str] = None) -> str:
    """Convert a file. Returns the destination format used."""
    text = src.read_text(encoding="utf-8", errors="replace")
    if src_fmt is None:
        src_fmt = detect_format(text)
    if dst_fmt is None:
        dst_fmt = "vmf" if src_fmt == "map" else "map"
    out_text, _ = convert(text, src_fmt)
    dst.write_text(out_text, encoding="utf-8")
    return dst_fmt


# ===========================================================================
# CLI
# ===========================================================================

def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        prog="native_map_vmf",
        description="Native .map <-> .vmf converter for EasyHammer.",
    )
    parser.add_argument("convert", nargs="?", help="Use 'convert' to convert a file")
    parser.add_argument("input", nargs="?", help="Input file (.map or .vmf)")
    parser.add_argument("output", nargs="?", help="Output file")
    parser.add_argument("--from", dest="src_fmt", choices=["map", "vmf"],
                        help="Force source format")
    parser.add_argument("--to", dest="dst_fmt", choices=["map", "vmf"],
                        help="Force destination format")
    args = parser.parse_args(argv)

    if args.convert != "convert" or not args.input or not args.output:
        parser.print_help()
        return 2

    src = Path(args.input)
    dst = Path(args.output)
    if not src.exists():
        print(f"error: input file not found: {src}", file=sys.stderr)
        return 1
    try:
        out_fmt = convert_file(src, dst, args.src_fmt, args.dst_fmt)
        print(f"Converted {src} ({args.src_fmt or 'auto'}) -> {dst} ({out_fmt})")
        return 0
    except Exception as exc:  # noqa: BLE001
        print(f"error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
