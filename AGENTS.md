# Repository & Build Rules for AI Agents

## 1. Active Branch & Version Control (Mandatory)
- **Active development branch is `hd-boot-menu`:** Never commit or push changes to `main` unless explicitly instructed by the user.
- **Commit and push before building an ISO:** Every standard build (`make` / `make iso`) MUST run from a clean Git working tree so the embedded `SMK64_BUILD_ID` inside the PS2 ELF (boot stamp, Select menu, crash screen) and the ISO filename (`releases/SLUS_999.99.MarioKart64PS2_<short_hash>.iso`) match an exact commit pushed to `origin/hd-boot-menu`.
- **RC builds are strictly opt-in:** Never create `YYYYMMDD_RC<N>` builds unless the user explicitly asks for a temporary/uncommitted test ISO (`make iso RC=1`).
- **Keep build artifacts out of Git:** Never track or commit `build/`, `releases/`, `compilaciones/`, `*.iso`, or temporary scratch files.

## 2. Codebase Terminology & Naming
- **Use SpaghettiKart / MK64 decomp English terminology:** Align identifiers, headers, filenames, and comments with the English `mk64` / SpaghettiKart decompilation conventions (e.g., `vehicle_paths_table.h`, `use_banana_bunch_item`). Do not introduce new Spanish or Spanglish names.

## Verified Gold Standard Baseline
- **Current Go-To Port Version:** `7c65836` (`7c658366c1a98477c25a67cd3230ccccc33182bb`) — Git tag `gold-standard-v2`
- **Release ISO:** `releases/SLUS_999.99.MarioKart64PS2_7c65836.iso`
- **Verified Features in This Baseline:**
  - Restored `0f0ea96` hardware `GSR_DTHE` dithering on opaque 3D terrain/sky (disabled on `mezcla_alpha` smoke/transparencies), restored `0f0ea96` transparency Z-buffer ordering (`zupd`) and decal depth (`+1024`), removed `y &= ~0x1Fu` 2-pixel vertex Y snap, and skipped redundant `GSR_FOGCOL`/`GSR_DTHE` GIF qwords in `gs_apply_state()`.
  - Single-quad `64x60` karts, system-wide `G_TX_MIRROR`, smooth `IA4`/`I4`/`I8` alpha, and `ultimo_prep` texture/TLUT pointer keying.
  - Toggleable GP pause menu (`GP_PAUSE_ENABLE_RETRY`, `GP_PAUSE_ENABLE_NEXT_COURSE`, `GP_PAUSE_ENABLE_OPTIONS` in `include/menus/menu_items.h`), Race-4 guard on `NEXT COURSE`, working `RETRY`, and universal Up/Down wrap-around across pause and post-race menus.
  - PS2 OSD menu with `< L1/L2 ... R1/R2 >` tabs, orange underlined active tab, real `△` glyph, isolated `[△] Misc Defaults` / `[△] Debug Defaults` hold resets, `SAVE CURRENT VIDEO SETTINGS (MC0)`, `VARIABLE LOD` = `OFF` default, `PERF HUD BG TRANSP` = `ON` default, and DualShock 1/2 rumble test pulse (excluding `pademu`/BT).
- **Centralized Rainbow Text Timing:** All bitmap font color cycling (`TEXTO_AZUL_VERDE_ROJO_CICLO_1` / `CICLO_2`) is controlled in one single place: `render_font_glyph()` inside `src/menus/menu_items/load_menu_textures.inc.c` using a smooth 16-step triangle-wave RGB interpolation (`((s32) temporizador_global >> 1) & 15`). Never tune rainbow text speed in individual callers.
- **Rule for Future Changes:** Never regress this baseline; test experimental work with `make iso RC=1` and revert anything that does not show a clear improvement.

## Engine Modernization & SpaghettiKart-Parity Roadmap
- **Native PS2 Texture & CLUT Pipeline:** Convert `RAW0` assets offline to little-endian + `CSM1`-swizzled `GS_PSM_T8` / `GS_PSM_T4` / `GS_PSM_CT16` so the GS samples directly via DMA without EE CPU `decode_texel_rgba32` loops or N64 TMEM emulation.
- **Scrolling UVs & 3D Stability:** Fix `G_SETTILESIZE` / `agregar_st` / `rebase_uv` scrolling on waterfalls, DK Jungle water, and boost ramps; audit remaining `0f0ea96` camera/projection diffs for 3D vertex stability.
- **Direct PS2 Geometry Path (Off F3DEX):** Gradually replace runtime F3DEX GBI display-list encoding/decoding in hot renderers (`draw_courses.c`, `draw_player.c`, `draw_objects.c`) with direct PS2 GS / VU0 vertex and texture submission.
- **SpaghettiKart Feature Parity:** Keep gameplay enhancements, HUD/camera options, and custom mode hooks cleanly separated in modular headers/files (following `GP_PAUSE_ENABLE_*` and `ps2_video_menu.c`) so SpaghettiKart features can be ported cleanly.

## Build & Release Rules
- Always run `make iso` when building for hardware or emulator testing so a fresh `.iso` is generated in `releases/`.
- Keep `hd-boot-menu` as the active development branch on `origin` and commit each isolated subsystem fix atomically before building the release ISO.
- Unified 3-band `128x32` GS Jumbotron capture (`src/graphics/giant_screens.c`) is used across both SD (`240p/480i/480p`) and HD (`720p/1080i`) video modes.
- Widescreen (`16:9`) adjustments must preserve `4:3` and `16:9 Centered` behavior untouched; `16:9 Full` HUD elements drawn through `guOrtho(0, 320, 0, 240)` require `0.75f` X-aspect compensation before rotation.
