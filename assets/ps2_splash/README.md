# PS2 Boot Splash Screen (`mk64ps2_boot.png`)

Place an optional PNG image named **`mk64ps2_boot.png`** in this folder (`assets/ps2_splash/mk64ps2_boot.png`) to display a custom splash screen before the Nintendo 64 rotating logo during startup.

## Image Specifications
- **Filename:** `mk64ps2_boot.png` (optional — if omitted, the splash screen is compiled out cleanly and the game boots directly into the N64 logo).
- **Recommended Resolution:** `704 x 448` pixels (native PS2 `480i` framebuffer) or `640 x 480` pixels (automatically centered and fitted to `704 x 448` at build time).
- **Format:** 24-bit RGB or 32-bit RGBA `.png`.
- **Safe Margins:** Keep logos and credits at least `32 px` inside the edges so CRT overscan does not clip them, and keep the center area uncluttered so the hold-button resolution prompt (`"RESOLUTION SET TO 480I / 480P / 720P / 1080I"`) stays legible.
