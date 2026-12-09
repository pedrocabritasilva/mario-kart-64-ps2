Mario Kart 64 HD PS2 (freshollie build November 2nd, 2026)

All credit goes to anthoo582 (OG PS2 Port) and freshollie (widescreen and HD mode implementations, rendering corrections/improvements, rumble support).


Main Github:

- https://github.com/anthoo582/mario-kart-64-ps2/ (anthoo582)

HD/widescreen/rumble version: (-THIS BUILD-)

- https://github.com/anthoo582/mario-kart-64-ps2/pull/11 (freshollie, pull request: 02/11/2026)

Notes:

- In-game resolution toggle is not implemented so the games boot with the resolution stated in the filename, pick the best for you.
- Same applies for 4x3 and/or 16x9 versions
- Menus are always 4x3
- Progressive scan will only work with either component cables or HD-HDMI signal converters
- 60 fps mode is present in all builds and is toggled on and off pressing the right stick (R3), logic still operates at 30 fps.
- Less resolution means worse graphics but better framerate, further optimization is sure to be possible to negate this.
- ELF's were generated first and are possible/can be converted back... but there are too many files already.

Internal resolution details:

====================================================================================================
 MARIO KART 64 PS2 - INTERNAL RENDERING RESOLUTIONS (sintetizador_gs.c)
====================================================================================================
 MODE       | PS2 GS SIGNAL            | RENDER RESOLUTION | TOTAL PIXELS        | RENDER METHOD
------------+--------------------------+-------------------+---------------------+------------------
 240p       | GS_MODE_NTSC (Non-Int)   | 320 x 224         | 71,680 px           | Single-pass
 480i       | GS_MODE_NTSC (Interlaced)| 704 x 452         | 318,208 px          | Single-pass
 480p       | GS_MODE_DTV_480P (Prog)  | 704 x 452         | 318,208 px          | Single-pass
 720p       | GS_MODE_DTV_720P (Prog)  | 1280 x 720        | 921,600 px          | 3-band hires
 1080i      | GS_MODE_DTV_1080I (Int)  | 1920 x 540 /field | 1,036,800 px /field | 3-band hires
====================================================================================================

NOTES:
- 240p wasn't tested because the HDTV I tested on is too modern to recognize it. This is a mode best suited for CRT's and should match the original N64 resolution
- 480i/480p render at 704x452 because 704 is a multiple of 64 (PS2 GS page width) while still fitting within the PS2's 4 MB VRAM.
- 1080i renders 1920x540 per 60Hz field (alternating even/odd lines) to form a 1920x1080 frame.
- 720p & 1080i use 3-band multi-pass rendering (hires = 1) to stay within the PS2's 4 MB VRAM limit.
- 576i and 576p at 50Hz were tested and they didn't work properly and 60Hz with these resolutions is not supported on PS2 reducing it's usefulness.
- 1920x1080i and 1280x720 can be built to be 4x3 full screen or pillarboxed, but both seem redundant for most use cases bar saving a bit of resources by pillarboxing.

Controls:

======================================================================
 MARIO KART 64 PS2 - CONTROLS
======================================================================
 N64       | DUALSHOCK 2                     | What it does
-----------+---------------------------------+------------------------
 A         | ✕ (Cross)                       | Throttle
 B         | □ (Square)                      | Brake
 Z         | L1, L2 and ○ (Circle)           | Use items
 R         | R1 and R2                       | Jump/Slide
 L         | Select                          | Toggle BGM volume
 Start     | Start                           | Pause Menu
 Joystick  | Left joystick and D-Pad         | Steering the Kart
 C ⏶      | △ Triangle/Right Joystick Up ⏶  | Camera Distance
 C ⏵      | Right Joystick Right ⏵          | Different HUD's 
 C ⏴      | Right Joystick Left ⏴           | Not used/mapped
 C ⏷      | Right Joystick Down ⏷           | Use items (same as Z)
======================================================================

PS2 specific shortcut:

R3: 60 FPS Toggle on/off

Multitap:

================================================================================
 MARIO KART 64 PS2 - MULTITAP
================================================================================
Each player remains fixed to their connector, even if another controller is
disconnected:

 MULTITAP        | PLAYER 1 | PLAYER 2 | PLAYER 3 | PLAYER 4
-----------------+----------+----------+----------+----------
 On port 1       | 1-A      | 1-B      | 1-C      | 1-D
 Only on port 2  | Port 1   | 2-A      | 2-B      | 2-C
 No multitap     | Port 1   | Port 2   | —        | —
================================================================================

NOTES:
- The multitap is detected at boot and checked again once per second.
- Uses the XSIO2MAN, XPADMAN, XMTAPMAN, XMCMAN, and XMCSERV modules from the BIOS;
  if the BIOS does not include them, the game loads SIO2MAN and PADMAN and works
  with two controllers.