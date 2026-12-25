# easyhammer

EasyHammer — a unified, easy-to-learn map editor merging BEE2.4, TrenchBroom
and rathammer into one program for making maps (with a focus on Portal 2 /
Source engine testing chambers).

## Status (see AGENTS.md and PLAN.md)

- Cloned: `EasyHammer/easyhammer`, `EasyHammer/BEE2.4`, `TrenchBroom/TrenchBroom`, `EasyHammer/rathammer`
- Done: `.gitignore`, `PLAN.md`, updated `AGENTS.md`
- Done: native `.map <-> .vmf` converter (`native_map_vmf.py`, see `CONVERTER.md`)
- In progress: unified editor architecture, Portal 2 export, BEE2.4 model integration, cross-compile (Linux -> Windows)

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
