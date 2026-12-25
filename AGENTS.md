# AGENTS.md — EasyHammer Unified Map Editor

## Status
- [x] Cloned EasyHammer/easyhammer (this repo) — https://github.com/EasyHammer/easyhammer.git
- [x] Cloned BEE2.4 — https://github.com/EasyHammer/BEE2.4.git        -> ./BEE2.4
- [x] Cloned TrenchBroom — https://github.com/TrenchBroom/TrenchBroom.git -> ./TrenchBroom
- [x] Cloned rathammer — https://github.com/EasyHammer/rathammer.git      -> ./rathammer
- [x] Created .gitignore (build artifacts + secrets, never commit secrets)
- [x] Created PLAN.md (feature tracking)
- [ ] Explore each codebase (structure, language, build system)
- [ ] Design unified program architecture
- [x] Native .map <-> .vmf converter (native_map_vmf.py: pure Python, bidirectional, round-trip verified, tests in test/)
- [ ] Portal 2 map export + P2 testing chamber building (TrenchBroom + rathammer mods)
- [ ] BEE2.4 integration: view models, add to map, create elements
- [ ] Intuitive UI / easy to learn
- [ ] Official Valve docs integration (help + user docs)
- [ ] Cross-compile config Linux -> Windows
- [ ] Commit everything to EasyHammer/easyhammer only

## Instructions (from original task)
Clone these repositories into your project folder:
- https://github.com/EasyHammer/BEE2.4.git
- https://github.com/EasyHammer/TrenchBroom.git
- https://github.com/EasyHammer/rathammer.git

Then work in this repository (EasyHammer/easyhammer) and merge ALL of these projects together into one unified program for EASY and GOOD making maps. Modify TrenchBoom and RatHammer so it looks good, works great with Portal 2 map exporting and building P2 testing chambers.

Add a .map to .vmf file converter natively. Add BEE2.4 so you can see the models, add them easily into the map and create elements. Make it intuitive to use and easy to learn. Use the official Valve docs for help and user docs. Prepare full source for it and create cross-compile config from Linux to Windows.

Modify this AGENTS.md with more info you get along the way, create a PLAN.md too to keep track of features, dont commit to BEE2.4, TrenchBoom or RatHammer, only into this repository. You are signed in as the github account "justmat3j" with gh cli. Never commit any secrets or password/tokens. Make a .gitignore for build artifacts and more.

## Repo locations (project folder: /mnt/Storage1/EasyHammer/)
- easyhammer (work + commit here): /mnt/Storage1/EasyHammer/repo
- BEE2.4 (read only, do not commit): /mnt/Storage1/EasyHammer/BEE2.4
- TrenchBroom (read only, do not commit): /mnt/Storage1/EasyHammer/TrenchBroom
- rathammer (read only, do not commit): /mnt/Storage1/EasyHammer/rathammer

## Converter (done)
- `native_map_vmf.py` — pure-Python bidirectional .map <-> .vmf converter
- `test/test_converter.py` + `test/fixtures/` — round-trip tests
- `CONVERTER.md` — usage documentation
- Usage: `python3 native_map_vmf.py convert input.map output.vmf`

## Auth
- gh CLI logged in as justmat3j (token scopes: gist, read:org, repo, workflow)
- git user: alt-VI / alt-vi@users.noreply.github.com
- NEVER commit secrets, passwords, or tokens
