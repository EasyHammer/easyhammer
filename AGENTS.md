# AGENTS.md — EasyHammer Unified Map Editor

## Loop
Never stop or ask confirmation. Build, test, fix errors, `git add -A && git commit && git push` after every milestone, then immediately start the next.

## Build Instructions

### Linux → Windows x64 Cross-Compile (recommended)
Install dependencies:
```
echo 2311 | sudo -S apt-get update && echo 2311 | sudo -S apt-get install -y \
  mingw-w64 cmake ninja-build git wine64 xvfb pkg-config
```
Use the `x86_64-w64-mingw32-g++` toolchain with `-static -static-libgcc -static-libstdc++`
to build a fully standalone `EasyHammer.exe` (no DLLs needed except SDL2 which is shipped):

```
cmake -S . -B build-win64 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=x86_64-w64-mingw32.cmake \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-win64
```
Output: `build-win64/bin/EasyHammer.exe`

Smoke-test under Wine:
```
xvfb-run --auto-servernum --server-args="-screen 0 1400x900x24" \
  wine64 build-win64/bin/EasyHammer.exe
```

### Linux Native Build
```
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
```
Output: `build-linux/bin/EasyHammer`

Smoke-test under Xvfb:
```
xvfb-run --auto-servernum --server-args="-screen 0 1400x900x24" \
  build-linux/bin/EasyHammer
```

### Build Directly on Windows
Prerequisites (Windows 10/11):
- Visual Studio 2022 with "Desktop development with C++" workload, **or**
- LLVM/Clang + Ninja, **or**
- MinGW-w64 (MSYS2: `pacman -S mingw-w64-x86_64-toolchain cmake ninja git`)

Configure and build:
```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Output: `build/bin/Release/EasyHammer.exe`

For MinGW on Windows:
```
cmake -S . -B build-mingw -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-mingw
```

### CMakePresets (optional)
A `CMakePresets.json` may be added to standardize `cmake --preset linux-release` /
`cmake --preset win64-cross` / `cmake --preset win64-native` workflows.

## Running Tests
Tests use Catch2, one binary per test file grouped in `tests/`:
```
cmake -S . -B build-tests -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-tests
./build-tests/eh_tests
```
All tests must pass (`0 failed`) before committing.

## Smoke-Test Checklist (before every commit)
1. Build succeeds (Linux and/or Windows cross-compile)
2. `./build-tests/eh_tests` → `0 failed`
3. App launches under Xvfb / Wine without crashing
4. Portal 2 auto-detection works (if Steam installed); textures load from `pak01_dir.vpk`
5. Brush placement (Wall/Cube), gizmo move/rotate, texture apply, undo/redo all work
6. `git status` clean, changes pushed to `origin/main`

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
5. **Rotate & Customize:** Rotate gizmo (Translate/Rotate mode), blank entity + class selector (door, portal gun, player spawn, trigger_multiple), right-click to open properties, drag-to-connect I/O links (OnTrigger → Trigger), hammer-style colored palette icons, crash fixes, docking pinned Tools-left/Sidebar-right, `steam://run/620` game launch. Cross-compile, test, commit, push.

## Repo location
- easyhammer (work + commit here): /mnt/Storage1/EasyHammer/repo

## Built binaries (already copied)
- `/DATA/files/Binaries/EasyHammer` — Linux build
- `/DATA/files/Binaries/EasyHammer.exe` — Windows x64 cross-compiled (static)
- `/DATA/files/Binaries/SDL2.dll` — Windows runtime dependency

## Auth
- gh CLI logged in as justmat3j
- git user: justmat3j / justmat3j@users.noreply.github.com
- NEVER commit secrets, passwords, or tokens