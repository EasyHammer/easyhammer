# PLAN.md — EasyHammer Unified Map Editor

Tracks features and progress for merging BEE2.4, TrenchBroom, and rathammer
into one unified program for easy, good map making. Work happens only in this
repository (EasyHammer/easyhammer). Do NOT commit to BEE2.4, TrenchBroom, or
rathammer.

## Source repositories (cloned into project folder, NOT committed to)
- https://github.com/EasyHammer/BEE2.4.git        -> ./BEE2.4  (model viewing, elements)
- https://github.com/TrenchBroom/TrenchBroom.git   -> ./TrenchBroom (map editor core, Portal 2 export)
- https://github.com/EasyHammer/rathammer.git      -> ./rathammer (rat/Quake tooling)

## Goal
One unified, intuitive, easy-to-learn map editor with:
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
- [x] Native .map <-> .vmf converter (native_map_vmf.py: pure Python, bidirectional, round-trip verified)
- [ ] Portal 2 map export support (TrenchBroom + rathammer mods)
- [ ] Portal 2 testing chamber building workflow
- [ ] BEE2.4 integration: view models, add to map, create elements
- [ ] Intuitive UI / easy to learn
- [ ] Official Valve docs integration (help + user docs)
- [ ] Cross-compile config Linux -> Windows
- [ ] Commit everything to EasyHammer/easyhammer only

## Rules
- Commit only to EasyHammer/easyhammer (this repo)
- Never commit to BEE2.4, TrenchBroom, rathammer
- Never commit secrets, passwords, or tokens
- Signed in as github account "justmat3j" with gh cli

## Notes
- git user currently configured as alt-VI / alt-vi@users.noreply.github.com
- gh token scopes: gist, read:org, repo, workflow
- Token expires 2026-12-25T19:42:37Z
