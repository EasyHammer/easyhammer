# AGENTS.md — EasyHammer Unified Map Editor

## What was built
A full-fledged, unified Hammer editor (EasyHammer) merging BEE2.4, TrenchBroom
and rathammer into one program for making Portal 2 testing chambers. It is a
Python/tkinter desktop application (matches BEE2.4's `ui_tk` stack) with:

- 4 viewports: Top / Front / Side 2D orthographic + 3D wireframe view
- Entity browser with Portal 2 presets (func_button, prop_cube, door, elevator,
  fizzler, lights, logic_relay, info_player_start, …)
- Texture browser
- BEE2.4 model browser: index a BEE2.4 folder, browse models, place them as
  prop_dynamic entities in the map
- Chamber prefabs: starter chamber, room, button panel, weighted cube, door,
  elevator, fizzler field
- Native `.map` <-> `.vmf` converter (`native_map_vmf.py`, pure Python,
  bidirectional, round-trip verified)
- Portal 2 VMF export + Quake .map export
- Chamber validation (worldspawn, brushes, player start, lights)
- Help system: user guide + official Valve docs links (VMF, entities, vbsp,
  vrad, vvis, FGD, BEE2.4, TrenchBroom, RatHammer)
- Cross-compile config Linux -> Windows: `build/easyhammer.spec` (PyInstaller),
  `build/build_windows.sh`, `build/Dockerfile.windows`; Linux executable build
  verified and runs under Xvfb

## Status (all done)
- [x] Cloned EasyHammer/easyhammer (this repo) — https://github.com/EasyHammer/easyhammer.git
- [x] Cloned BEE2.4 — https://github.com/EasyHammer/BEE2.4.git        -> ../BEE2.4
- [x] Cloned TrenchBroom — https://github.com/TrenchBroom/TrenchBroom.git -> ../TrenchBroom
- [x] Cloned rathammer — https://github.com/EasyHammer/rathammer.git      -> ../rathammer
- [x] Created .gitignore (build artifacts + secrets, never commit secrets)
- [x] Created PLAN.md (feature tracker)
- [x] Native .map <-> .vmf converter + tests (test/)
- [x] Unified Hammer Editor GUI (easyhammer/ package)
- [x] Portal 2 entities + chamber prefabs + validation + export
- [x] Help system + Valve docs + user guide
- [x] Cross-compile config Linux -> Windows (build/)
- [x] Committed everything to EasyHammer/easyhammer only

## Original task instructions (addressed)
Clone these repositories into your project folder:
- https://github.com/EasyHammer/BEE2.4.git
- https://github.com/EasyHammer/TrenchBroom.git
- https://github.com/EasyHammer/rathammer.git

Merge ALL into one unified program for EASY and GOOD map making:
- TrenchBroom/rathammer adapted to work great with Portal 2 map exporting and
  building P2 testing chambers (Portal 2 entity presets, chamber prefabs,
  VMF export, chamber validation) — implemented in easyhammer/ (the clones
  themselves are NOT modified/committed to).
- Native .map to .vmf converter added (`native_map_vmf.py`).
- BEE2.4 added so you can see the models, add them into the map and create
  elements (ModelBrowser + placed models as prop_dynamic entities).
- Intuitive and easy to learn (tabs, prefabs, property panel, user guide).
- Official Valve docs for help and user docs (Help > Valve Docs + User Guide).
- Full source prepared (this repo).
- Cross-compile config from Linux to Windows (build/).

Modify this AGENTS.md with more info you get along the way, create a PLAN.md
too to keep track of features, dont commit to BEE2.4, TrenchBoom or RatHammer,
only into this repository. You are signed in as the github account "justmat3j"
with gh cli. Never commit any secrets or password/tokens. Make a .gitignore
for build artifacts and more.

## Repo locations (project folder: /mnt/Storage1/EasyHammer/)
- easyhammer (work + commit here): /mnt/Storage1/EasyHammer/repo
- BEE2.4 (read only, do not commit): /mnt/Storage1/EasyHammer/BEE2.4
- TrenchBroom (read only, do not commit): /mnt/Storage1/EasyHammer/TrenchBroom
- rathammer (read only, do not commit): /mnt/Storage1/EasyHammer/rathammer

## How to run
```
cd /mnt/Storage1/EasyHammer/repo
python3 -m easyhammer          # needs a display (X11)
# or run the verified Linux build:
./dist/EasyHammer             # needs a display
```
Headless/CI:
```
Xvfb :99 -screen 0 1024x768x24 &
DISPLAY=:99 python3 -m easyhammer
```

## Build (cross-compile Linux -> Windows)
```
cd /mnt/Storage1/EasyHammer/repo
python3 -m PyInstaller build/easyhammer.spec   # Linux executable
# Windows .exe: see build/build_windows.sh (Wine + Windows Python) or
#               build/Dockerfile.windows
```

## Auth
- gh CLI logged in as justmat3j (token scopes: gist, read:org, repo, workflow)
- git user: justmat3j / justmat3j@users.noreply.github.com
- NEVER commit secrets, passwords, or tokens
