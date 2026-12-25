# AGENTS.md — EasyHammer Unified Map Editor

## Loop
Never stop or ask confirmation. Build, test, fix errors, `git add -A && git commit && git push` after every milestone, then immediately start the next.

## Cross-Compile (Linux -> Windows x64)
Install `mingw-w64 cmake ninja-build git wine64 xvfb pkg-config`:
`echo 2311 | sudo -S apt-get update && echo 2311 | sudo -S apt-get install -y mingw-w64 cmake ninja-build git wine64 xvfb pkg-config`
Use a CMake `x86_64-w64-mingw32-g++` toolchain with `-static -static-libgcc -static-libstdc++` to build `build-win64/EasyHammer.exe` standalone.

## Tech Stack
C++20, CMake `FetchContent` (`SDL2`, `glad`, `glm`, `imgui` docking branch, `sourcepp`: `kvpp`, `fgdpp`, `vpkpp`, `vtfpp`, `mdlpp`).

## Glitch-Free Hammer++ CAD UI
Render all 4 viewports to offscreen FBOs resized strictly on `ImGui::GetContentRegionAvail()` changes.
Zero AI web-app slop: `0px` rounding, `1px` borders, `4px` padding, Hammer dark charcoal `#1E1E1E`, `#141414` 2D grids, RGB X/Y/Z axes.

## Modes
Global `EditorMode` (`Beginner` vs `Advanced`) toggle in menu/status bar without losing map state.

## Milestones
1. **Core & UI:** Init C++20 CMake + MinGW toolchain. Build Hammer 4-viewport dock layout: 3D Perspective (Top-Left, WASD+RMB fly, textured/shaded/wireframe), 2D Top X/Y (Top-Right), 2D Front Y/Z (Bottom-Left), 2D Side X/Z (Bottom-Right), Left Tool Palette, Top Bar, Right Sidebar (Textures, VisGroups, Properties), and Beginner/Advanced toggle. Cross-compile `EasyHammer.exe`, smoke-test with `xvfb-run wine64`, commit, push.
2. **Geometry & VMF:** Brush/solid math, Undo/Redo stack, Selection/Transform gizmos, Block tool (drag 2D + Enter), Clipping tool, Vertex Manipulation (Advanced), lossless `.vmf` read/write (`kvpp`) + Win32 file dialogs. Unit test VMF round-trip & plane math, cross-compile, commit, push.
3. **Portal 2 Assets & FGD:** Auto-detect Windows Steam Portal 2 path (Registry + `libraryfolders.vdf` + manual setting). Mount `pak01_dir.vpk` (`vpkpp`/`vtfpp`) for real textures in browser/3D view. Parse `portal2.fgd` (`fgdpp`) for Entity Tool & Properties (SmartEdit in Beginner vs Raw KeyValues/Flags in Advanced). Add Beginner Curated Palette (Walls, Cube, Button, Faith Plate, Laser, Funnel, Light Bridge, Exit Door, 16/32 grid snap). Cross-compile, test, commit, push.
4. **I/O, Helpers & Compile:** Entity I/O editor + visual 2D/3D link lines (drag-to-connect in Beginner). Render Faith Plate (`trigger_catapult`) trajectory arcs, laser beams, funnel/bridge previews, `.lin` pointfile leak visualizer, and Cordon bounds. Add `F9` Run Map dialog executing Windows `vbsp.exe`, `vvis.exe`, `vrad.exe` via Win32 `CreateProcess` with Fast/Full/HDR presets, live stdout/stderr log, leak detection, and launching `portal2.exe -dev -console +map <mapname>`. Test, cross-compile, commit, push.

## Repo location
- easyhammer (work + commit here): /mnt/Storage1/EasyHammer/repo

## Auth
- gh CLI logged in as justmat3j
- git user: justmat3j / justmat3j@users.noreply.github.com
- NEVER commit secrets, passwords, or tokens
