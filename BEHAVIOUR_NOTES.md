# MK64PS2 Behaviour & Architecture Notes

## GS VRAM Layout & Video Mode Switching (`codigo/graficos/sintetizador_gs.c`)

- **Total GS VRAM:** 4,096 KB (`0x000000` – `0x400000`).
- **Fixed High-VRAM Partition (`0x280000+`):**
  - `0x000000 – 0x280000`: Framebuffers and Z-buffer (`720p` and `1080i` use `~0x240000` via single front buffer + `HSINT` banded rendering in 16-bit `CT16S`/`Z16S`).
  - `0x280000 – 0x2A0000` (`128 KB`): Shared Perf HUD & Video Options font texture (`gs_vram_meter()` / `gs_vram_video_menu()`).
  - `0x2A0000 – 0x3E0000` (`1,280 KB`): Dynamic `1024x320` texture atlas (`256` RGBA rows + `64` `PSMT8` CLUT rows).
  - `0x3E0000 – 0x400000` (`128 KB`): Track jumbotron render targets (`BYTES_VRAM_PANTALLAS_GIGANTES`).
- **Impact on `720p` and `1080i`:** Zero bytes lost (`1,280 KB` atlas preserved identically). Modes exceeding `0x280000` (such as double-buffered `480p 704x452` at `~0x2B0000`) clamp upward automatically.
- **Mode-Switch VBlank Quiesce:** `gs_apply_pending_video_mode()` calls `gs_wait_flip()` prior to tearing down `INTC_GS` and waits one full VBlank (`gsKit_vsync_wait()`) before `gsKit_deinit_global()` / `gs_init()` so `1080i <-> 720p <-> 480p` PCRTC clock switches happen cleanly during vertical blanking.
- **Rollback Reference:** Baseline prior to fixed VRAM floor and VBlank mode-switch sync is commit `888143b`.
