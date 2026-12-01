#ifndef GRAFICOS_MENU_VIDEO_PS2_H
#define GRAFICOS_MENU_VIDEO_PS2_H

#include <tamtypes.h>

extern int smk64_widescreen;
extern int smk64_menu_ws_centered;

int ps2_video_menu_is_open(void);
void ps2_video_menu_open(void);
void ps2_audio_menu_open(void);
void ps2_video_menu_input(u32 raw_buttons);
void ps2_video_menu_draw(void);
void ps2_video_menu_invalidate_texture(void);

#endif
