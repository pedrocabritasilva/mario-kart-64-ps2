# Mario Kart 64 PS2 (HD / Widescreen / QoL Edition)

Decompiled **Mario Kart 64** port for **PlayStation 2**, featuring live in-game video resolution switching (`240p` to `1080i`), `16:9` widescreen support, `60 FPS` frame interpolation, DualShock rumble, `pademu` USB/Bluetooth controller support, and modern gameplay QoL options. No external N64 ROM is required to build.

All credit for the original PS2 port goes to [anthoo582](https://github.com), and [freshollie](https://github.com) for the initial HD, widescreen, and rumble work.

## Features

- **Full Game:** All 20 tracks, 8 drivers, and modes (Grand Prix, Time Trials, 2–4P VS, and Battle Mode), plus **All-Cup Tour** and **200cc** modes.
- **Live In-Game Video & Misc Menu (`Select`):** Switch output resolutions (`240p`, `480i`, `480p`, `720p`, `1080i`), scanline presets, `4:3` / `16:9` aspect ratios, and `60 FPS` interpolation on the fly without rebooting.
- **Modern QoL & Controls:**
  - **Rearview Mirror (`Triangle`):** Instant rear camera with centered driver framing.
  - **Auto-Hold Item & Smart Shell Behaviour:** Automatically trails holdable items behind your kart (with automatic post-race cleanup) and lets you throw Red Shells backward by holding Down.
  - **MK8 Horn:** Honk with a visual wind puff when your item slot is empty.
  - **Auto-Accelerate, Stoppable Item Roulette, & CPU Rubberbanding Toggle.**
- **Controller & Multitap Support:** Works with DualShock 1/2, PS2 Multitap (`SCPH-10090` / `SCPH-70110`) for up to 4 players, and **OPL `PADEMU` USB / Bluetooth** controllers.
- **Native PS2 Audio & Saves:** Original N64 audio sequences mixed at 48 kHz via `audsrv`, with Memory Card save support.

## Internal Rendering Resolutions

| Mode | PS2 GS Signal | Render Resolution | Render Method |
|---|---|---|---|
| `240p` | `GS_MODE_NTSC` (Non-Int) | `320 x 224` (`320/704 LD`) | Single-pass |
| `480i` | `GS_MODE_NTSC` (Interlaced) | `704 x 452` | Single-pass |
| `480p` | `GS_MODE_DTV_480P` (Prog) | `704 x 452` (`640` / `848`) | Single-pass |
| `720p` | `GS_MODE_DTV_720P` (Prog) | `1280 x 720` (`1280x360 LD`) | 3-band hires |
| `1080i` | `GS_MODE_DTV_1080I` (Int) | `1920 x 540` / field (`1280` / `960`) | 3-band hires |

- `480p`, `720p`, and `1080i` require component cables or a compatible PS2-to-HDMI adapter.
- `60 FPS` mode interpolates frames between the original `30 Hz` physics ticks and automatically steps down if a heavy scene drops frames.

## Controls

| Action | DualShock 1 / 2 | Notes |
|---|---|---|
| **Accelerate** | `Cross (X)` | Or hands-free via `Auto-Accelerate` in `[MISC]` |
| **Brake / Reverse** | `Square` | — |
| **Hop / Drift** | `R1` | — |
| **Use Item / MK8 Horn** | `L1`, `L2`, `R2`, `Circle` | Horns when item slot is empty and roulette is idle |
| **Rearview Mirror** | `Triangle` | Toggleable in `[MISC]` |
| **Steering** | `Left Stick` / `D-Pad` | — |
| **Camera Distance** | `Right Stick Up / Down` | — |
| **HUD / Minimap Toggle** | `Right Stick Left` | — |
| **Pause** | `Start` | — |
| **PS2 Video & Misc Menu** | `Select` | Opens live Video, Misc, and Debug settings |
| **Toggle Performance HUD** | `R3` | Cycles FPS / Compact / Full Debug overlay |
| **Emergency 480i Reset** | Hold `X + Square + Triangle + Circle` | Failsafe reset to `480i` if an unsupported mode is selected |

## Multitap & PADEMU Topology

| Setup | Player 1 | Player 2 | Player 3 | Player 4 |
|---|---|---|---|---|
| **Multitap on Port 1 (or PADEMU)** | `1-A` | `1-B` | `1-C` | `1-D` |
| **Multitap only on Port 2** | `Port 1` | `2-A` | `2-B` | `2-C` |
| **Standard Ports 1 & 2** | `Port 1` | `Port 2` | — | — |

## Building from Source

### Requirements
- PS2 toolchain ([ps2dev](https://github.com)): `mips64r5900el-ps2-elf-gcc`, `ps2sdk`, and `gsKit` installed in `/usr/local/ps2dev` or `$PS2DEV`.
- Host tools: `gcc`, `make`, `python3`, `iconv`, and `mkisofs` (`cdrtools`).

### Build Commands

```bash
. tools/env.sh
make -j\$(nproc)
make iso
```

`make` outputs `build/ps2/mk64.elf` and `MK64ROM.BIN`. `make iso` packages the bootable image into `releases/SLUS_999.99.MarioKart64PS2_<commit>.iso` and copies an OPL-ready image to `releases/disc/OPL/CD/`.

| Command | Description |
|---|---|
| `make DEBUG=1` | Enables on-screen performance profiler and `printf` logging |
| `make MONOLITICO=1` | Builds a standalone ELF with the ROM embedded (for `uLaunchELF` without ISO) |
| `make test` | Runs host-side unit tests (color combiner, train/boat paths) |
| `make clean` | Removes `build/` |

## Project Structure

| Directory | Contents |
|---|---|
| `src/system/` | Boot sequence, main loop, threads, VBlank sync, ROM loader, Memory Card saves |
| `src/system/libultra/` | Portable `libultra` compatibility layer |
| `src/graphics/` | F3DEX display list interpreter, texture cache, color combiner, GS renderer, PS2 Video Menu |
| `src/audio/` | N64 sound engine, C audio microcode, `audsrv` 48 kHz output |
| `src/racing/` | Race logic, kart physics, collisions, camera, items, actors, AI, MK8 horn |
| `src/menus/`, `src/ending/` | Title/character/track menus, podium ceremony, and credits |
| `src/input/` | Device-agnostic PS2 controller layer (`PS2InputDevice`, `GameInputAction`, multitap, `pademu`, rumble) |
| `src/debug/` | Performance HUD, screen text renderer, crash screen, memory stats |
| `include/` | Public headers grouped by subsystem |
| `assets/` | Extracted tracks, textures, sound banks, and sequences |
