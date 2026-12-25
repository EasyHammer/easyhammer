# PLAN.md — EasyHammer Unified Map Editor

Tracks features and progress for merging BEE2.4, TrenchBroom, and rathammer
into one unified program for easy, good map making. Work happens only in this
repository (EasyHammer/easyhammer). Do NOT commit to BEE2.4, TrenchBroom, or
rathammer.

## Source repositories (cloned into project folder, NOT committed to)
- https://github.com/EasyHammer/BEE2.4.git        -> ../BEE2.4  (model viewing, elements)
- https://github.com/TrenchBroom/TrenchBroom.git   -> ../TrenchBroom (map editor core, Portal 2 export)
- https://github.com/EasyHammer/rathammer.git      -> ../rathammer (rat/Quake tooling)

## Goal
One unified, intuitive, easy-to-learn Hammer editor with:
- Native .map <-> .vmf converter
- Portal 2 map exporting + P2 testing chamber building
- BEE2.4 model viewing / placement / element creation
- Official Valve docs for help and user docs
- Full source + cross-compile config (Linux -> Windows)

## Feature checklist
- [x] Clone easyhammer repo
- [x] Clone BEE2.4, TrenchBroom, rathammer into project folder
- [x] Create .gitignore (build artifacts + secrets)
- [x] Create PLAN.md (this file)
- [x] Update AGENTS.md with progress info
- [x] Explore each codebase (structure, language, build system)
- [x] Design unified program architecture (Python/tkinter, matches BEE2.4 ui_tk)
- [x] Native .map <-> .vmf converter (native_map_vmf.py, pure Python, bidirectional, round-trip verified, tests in test/)
- [x] Unified Hammer Editor GUI (tkinter): 2D Top/Front/Side + 3D viewports, entity browser, texture browser, BEE2.4 model browser, properties, prefabs, import/export
- [x] Portal 2 entity presets (button, cube, door, elevator, fizzler, lights, logic, etc.)
- [x] Portal 2 testing-chamber prefabs (starter chamber, room, button panel, weighted cube, door, elevator, fizzler)
- [x] Chamber validation (missing worldspawn/brushes/player start/lights)
- [x] Portal 2 VMF export + Quake .map export
- [x] Help system + official Valve docs links + user guide
- [x] Cross-compile config Linux -> Windows (PyInstaller spec + build_windows.sh + Dockerfile.windows; Linux .exe build verified)
- [x] Commit everything to EasyHammer/easyhammer only

## Remaining (optional polish)
- [ ] Windows .exe via Wine + Windows Python (build_windows.sh documents steps; needs Windows Python under Wine)
- [ ] 3D view with a real GL backend (currently wireframe projection)
- [ ] Brush carving / clipping tools
- [ ] VBSP/VRAD/VVIS compile integration

## Rules
- Commit only to EasyHammer/easyhammer (this repo)
- Never commit to BEE2.4, TrenchBroom, rathammer
- Never commit secrets, passwords, or tokens
- Signed in as github account "justmat3j" with gh cli

## Repo locations (project folder: /mnt/Storage1/EasyHammer/)
- easyhammer (work + commit here): /mnt/Storage1/EasyHammer/repo
- BEE2.4 (read only, do not commit): /mnt/Storage1/EasyHammer/BEE2.4
- TrenchBroom (read only, do not commit): /mnt/Storage1/EasyHammer/TrenchBroom
- rathammer (read only, do not commit): /mnt/Storage1/EasyHammer/rathammer

## Auth
- gh CLI logged in as justmat3j (token scopes: gist, read:org, repo, workflow)
- git user: justmat3j / justmat3j@users.noreply.github.com
- NEVER commit secrets, passwords, or tokens
