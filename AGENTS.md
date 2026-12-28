# Repository & Build Rules for AI Agents

## 1. Active Branch & Version Control (Mandatory)
- **Active development branch is `hd-boot-menu`:** Never commit or push changes to `main` unless explicitly instructed by the user.
- **Commit and push before building an ISO:** Every standard build (`make` / `make iso`) MUST run from a clean Git working tree so the embedded `SMK64_BUILD_ID` inside the PS2 ELF (boot stamp, Select menu, crash screen) and the ISO filename (`releases/SLUS_999.99.MarioKart64PS2_<short_hash>.iso`) match an exact commit pushed to `origin/hd-boot-menu`.
- **RC builds are strictly opt-in:** Never create `YYYYMMDD_RC<N>` builds unless the user explicitly asks for a temporary/uncommitted test ISO (`make iso RC=1`).
- **Keep build artifacts out of Git:** Never track or commit `build/`, `releases/`, `compilaciones/`, `*.iso`, or temporary scratch files.

## 2. Codebase Terminology & Naming
- **Use SpaghettiKart / MK64 decomp English terminology:** Align identifiers, headers, filenames, and comments with the English `mk64` / SpaghettiKart decompilation conventions (e.g., `vehicle_paths_table.h`, `use_banana_bunch_item`). Do not introduce new Spanish or Spanglish names.

## Verified Gold Standard Baseline
- **Current Go-To Port Version:** `18d3507` (`18d3507bcc8a373773a50c3902ca492572c24146`) — Git tag `gold-standard-v1`
- **Release ISO:** `releases/SLUS_999.99.MarioKart64PS2_18d3507.iso`
- **Verified Features in This Baseline:**
  - Single-quad `64x60` karts, system-wide `G_TX_MIRROR`, smooth `IA4`/`I4`/`I8` alpha, and `ultimo_prep` texture/TLUT pointer keying (fixes distant racer swaps, track cycling, Lakitu, trees, cows, and moles).
  - Toggleable GP pause menu (`GP_PAUSE_ENABLE_RETRY`, `GP_PAUSE_ENABLE_NEXT_COURSE`, `GP_PAUSE_ENABLE_OPTIONS` in `include/menus/menu_items.h`), Race-4 guard on `NEXT COURSE`, working `RETRY`, and universal Up/Down wrap-around across pause and post-race menus.
  - PS2 OSD menu with `< L1/L2 ... R1/R2 >` tabs, orange underlined active tab, real `△` glyph, isolated `[△] Misc Defaults` / `[△] Debug Defaults` hold resets, `SAVE CURRENT VIDEO SETTINGS (MC0)`, `VARIABLE LOD` = `OFF` default, `PERF HUD BG TRANSP` = `ON` default, and DualShock 1/2 rumble test pulse (excluding `pademu`/BT).
- **Rule for Future Changes:** Never regress this baseline; test experimental work with `make iso RC=1` and revert anything that does not show a clear improvement.
