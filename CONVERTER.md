# Native .map <-> .vmf Converter

`native_map_vmf.py` is a pure-Python, dependency-free converter between the
Quake/GoldSrc ``.map`` format and the Valve Source ``.vmf`` format (used by
Portal 2 and other Source engine games). It runs on Linux, Windows and macOS
with Python 3.

## Usage

```
python3 native_map_vmf.py convert input.map output.vmf
python3 native_map_vmf.py convert input.vmf output.map
python3 native_map_vmf.py convert input.map output.map --from map --to vmf
```

Options:
- ``convert INPUT OUTPUT``   convert a file (format auto-detected)
- ``--from {map,vmf}``       force source format
- ``--to {map,vmf}``         force destination format

## What is converted

- Worldspawn and its brushes (solids in VMF)
- Brush sides: planes, textures/materials, U/V axis, shifts, rotation, scale
- Entities: classname, origin, id/targetname and arbitrary keyvalues
  (e.g. ``model`` for ``prop_dynamic``)

VMF-only metadata blocks (``versioninfo``, ``visgroups``, ``viewsettings``,
``logical_world``) are preserved on write but are not turned into map entities.

## Round-trip

``map -> vmf -> map`` and ``vmf -> map -> vmf`` preserve brushes, sides and
entities (entity IDs are regenerated on write).

## Tests

```
python3 -m pytest test/test_converter.py
```
(requires `pytest`, or run `test/test_converter.py` directly)

## Notes

- Pure Python: no wx/Qt/Zig/C++ needed to convert files.
- The full editor merge (BEE2.4 + TrenchBroom + rathammer) is tracked in
  `PLAN.md`; only this repository (EasyHammer/easyhammer) is committed to.
