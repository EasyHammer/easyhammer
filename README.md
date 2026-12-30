# easyhammer

EasyHammer — a unified, easy-to-learn map editor merging BEE2.4, TrenchBroom
and rathammer into one program for making maps (with a focus on Portal 2 /
Source engine testing chambers).

>## MCP server (WIP)
>
>The native editor hosts a localhost Streamable HTTP MCP server. Open **File →
>Settings → MCP Server**, enable the server, then use **Add to Codex** or **Add
>to Claude Code** to register the local endpoint. Restart the coding agent after
>registration. Available tools: `inspect_map` and `set_entity_property`; edits
>are saved directly to the supplied VMF file.

## EasyHammer Editor (`EasyHammer.exe`)

A standalone Windows x64 C++20/ImGui map editor for Portal 2. Drop
`EasyHammer.exe` next to `portal2.exe` (or into `Portal 2/bin`) — it links SDL2
and the C++ runtime statically, so no extra DLLs are required.

### Features

- **Hammer-style dock layout:** 3D Perspective (WASD + RMB fly, wheel zoom),
  2D Top X/Y, 2D Front Y/Z, 2D Side X/Z viewports rendered into independent
  FBOs, with dark charcoal theme and 0px rounding.
- **2D grids everywhere:** every orthographic view draws a snapping-aware
  minor/major grid, RGB axes, per-view pan (MMB drag) and zoom-to-cursor
  (mouse wheel). The view origin/scale is tracked per viewport.
- **Beginner palette (placeable everything):** one-click Wall (128×16×128
  panel), Cube (64³ block), Button, Faith Plate, Laser, Funnel, Light Bridge
  and Exit Door entities. Click a palette button, then click in any viewport;
  brushes snap to the grid and entities inherit the matching FGD class from
  `portal2.fgd`. Faith Plate creates both the visible animated
  `models/props/faith_plate.mdl` prop and its `trigger_catapult` volume, with
  player/physics launch defaults, an `info_target` destination, and an
  `OnCatapulted` animation connection. The assembly moves, rotates, selects,
  deletes, and undoes as one object. Set its Launch target offset in Properties
  to aim the fling and see the trajectory preview update. Opening an older VMF
  repairs an incomplete Faith Plate by restoring its missing trigger settings,
  launch target, model, and animation connection; press Ctrl+S to write those
  repairs back to the VMF.
  RMB or Esc cancels placement.
- **Friendly first launch:** an empty map offers a one-click starter chamber
  with a sealed room, player start, and light. The Help menu lists viewport
  controls, `F` frames the selected object in the 3D view, and one Undo removes
  or restores the whole starter chamber as a single action. Opening a VMF or
  creating the starter chamber frames the 3D camera and all three 2D views on
  the map automatically.
- **Real 3D entity previews:** when Portal 2 assets are mounted, entity meshes
  and their VTF base textures are rendered from the game VPK, including the
  placement ghost in the 3D view. Portal lasers
  show a beam, catapults show their launch arc, and funnels and bridges show
  effect previews. Schematic previews remain available when a model is missing.
- **Placement info:** status bar shows active tool, placement mode, snap,
  brush/entity counts, selection count and FPS; viewports show live ghost
  previews, selection labels and entity class names.
- **Texture Applier + Viewer (F7):** a floating window with a large preview of
  the selected texture (decoded from the mounted VPK / `materials/*.vtf`),
  a searchable thumbnail browser, a face selector (All Faces or a single
  ±X/±Y/±Z face), and **Apply Texture** to the current brush selection. The
  sidebar also has texture thumbnails, filtering and Apply to Selected.
- **Portal 2 assets:** Steam path auto-detection (registry, libraryfolders.vdf,
  manual path), `pak01_dir.vpk` mounting with a built-in VPK/VTF decoder
  (DXT1/3/5 + uncompressed), and `portal2.fgd` parsing for entity lists.
- **Geometry tools:** Block tool (drag a rectangle in a 2D view, Enter to
  commit), Clipping tool (drag clip line, Enter to split/keep), Vertex tool
  (Advanced mode), transform gizmo with single-step undo, Delete, Undo/Redo
  (Ctrl+Z / Ctrl+Y). Rotation rings have wider, easier-to-hit targets. Scale
  mode uses visible square axis handles plus a center handle for uniform
  scaling. Deleting a generated Faith Plate also removes its model and undo
  restores its properties and connections.
- **Map I/O:** open/save `.vmf` (Ctrl+O / Ctrl+S) preserving brush planes,
  per-face materials and entity keyvalues. After the first save, Ctrl+S updates
  that file directly; Ctrl+Shift+S chooses another path. The title bar shows the
  current map name. New/Open prompts before replacing a non-empty map and offers
  a direct save action. FGD loading is also supported.
- **Helpers & compile:** entity I/O link lines, Faith Plate trajectory arcs,
  laser beams, funnel/light bridge previews, `.lin` pointfile leak visualizer,
  cordon bounds and the F9 compile/run dialog, all driven by the loaded FGD.
  Compile jobs run in the background so the editor stays responsive while the
  map builds; completion and leak details appear in the compile log. F9 starts
  with the current VMF's filename as the in-game map name.

### Keyboard shortcuts

| Key | Action |
| --- | --- |
| `1`–`5` | Selection / Block / Clipping / Vertex (Advanced) / Entity tool |
| `F7` | Toggle Texture Applier / Viewer |
| `F` | Frame selected object in the 3D view |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
| `Ctrl+N` | New map |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save As |
| `Ctrl+O` | Open VMF file |
| `Delete` | Delete selection |
| `Esc` | Cancel placement / active drag |
| `Enter` | Commit Block or Clip drag |

### Editing

Tools and Sidebar dock to the left and right on first launch. Drag their title
bars to move or redock them. Select an object and drag a colored arrow to move
it on the corresponding axis. Switch Transform to Rotate to use the rings.
Escape cancels an active transform.

Place a Blank entity, then double-click it with the left mouse button to open
Properties. Choose its class and use Connections to select an event,
destination, and action. For example,
place a Button and an Exit Door, then connect the button's OnPressed to the
door's Open input. Add OnUnPressed to Close if the door should close on release.
Alt+drag between entities also creates a connection. Save the map as a VMF to
preserve connections.

### Build and test on Windows

Install CMake, Git, and Visual Studio 2022 Build Tools with Desktop development
with C++ and the Windows SDK. The first configure downloads dependencies.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The executable is in `build/bin/Release/EasyHammer.exe`. For a single-config
Linux build, use `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, then
`cmake --build build` and `ctest --test-dir build --output-on-failure`.
## Repositories (project folder)

- easyhammer (work + commit here): the unified editor
- BEE2.4, TrenchBroom, rathammer: read-only clones, never committed to

## Converter

Convert between Quake/GoldSrc `.map` and Valve Source `.vmf`:

    python3 native_map_vmf.py convert input.map output.vmf

See `CONVERTER.md` for details.

## Rules

- Commit only to EasyHammer/easyhammer.
- Never commit to BEE2.4, TrenchBroom, or rathammer.
- Never commit secrets, passwords, or tokens.
- Signed in as github account "justmat3j" with gh cli.
