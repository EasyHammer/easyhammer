# easyhammer

EasyHammer — a unified, easy-to-learn map editor merging BEE2.4, TrenchBroom
and rathammer into one program for making maps (with a focus on Portal 2 /
Source engine testing chambers).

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
  `portal2.fgd`. RMB or Esc cancels placement.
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
  (Ctrl+Z / Ctrl+Y).
- **Map I/O:** open/save `.vmf` (Ctrl+O / Ctrl+S) preserving brush planes,
  per-face materials and entity keyvalues; FGD loading.
- **Helpers & compile:** entity I/O link lines, Faith Plate trajectory arcs,
  laser beams, funnel/light bridge previews, `.lin` pointfile leak visualizer,
  cordon bounds and the F9 compile/run dialog, all driven by the loaded FGD.

### Keyboard shortcuts

| Key | Action |
| --- | --- |
| `1`–`5` | Selection / Block / Clipping / Vertex (Advanced) / Entity tool |
| `F7` | Toggle Texture Applier / Viewer |
| `Ctrl+Z` / `Ctrl+Y` | Undo / Redo |
| `Ctrl+S` / `Ctrl+O` | Save / Open VMF file |
| `Delete` | Delete selection |
| `Esc` | Cancel placement / active drag |
| `Enter` | Commit Block or Clip drag |

### Editing

Tools and Sidebar dock to the left and right on first launch. Drag their title
bars to move or redock them. Select an object and drag a colored arrow to move
it on the corresponding axis. Switch Transform to Rotate to use the rings.
Escape cancels an active transform.

Place a Blank entity, then right-click it to open Properties. Choose its class
and use Connections to select an event, destination, and action. For example,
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
