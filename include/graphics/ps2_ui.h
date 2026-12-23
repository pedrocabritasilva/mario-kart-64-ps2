#ifndef PS2_UI_H
#define PS2_UI_H

#include <ultra64.h>

typedef enum {
    PS2_UI_SPACE_CANVAS_4_3 = 0,
    PS2_UI_SPACE_FULLBLEED  = 1
} Ps2UiSpace;

typedef enum {
    PS2_UI_FMT_RGBA16        = 0,
    PS2_UI_FMT_CI8           = 1,
    PS2_UI_FMT_IA16          = 2,
    PS2_UI_FMT_RGBA32        = 3,
    PS2_UI_FMT_RGBA16_OPAQUE = 4,
    PS2_UI_FMT_I4            = 5  /* 4-bit grayscale intensity alpha (MK64 bitmap font) */
} Ps2UiFormat;

int ps2_ui_rect(s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                u8 r, u8 g, u8 b, u8 a, Ps2UiSpace space);

int ps2_ui_sprite(const void *tex_addr, const void *pal_addr, Ps2UiFormat fmt,
                  u32 tex_w, u32 tex_h, s32 uls, s32 ult, s32 lrs, s32 lrt,
                  s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                  u8 r, u8 g, u8 b, u8 a, int modulate, Ps2UiSpace space);


int ps2_ui_sprite_gradient(const void *tex_addr, const void *pal_addr, Ps2UiFormat fmt,
                           u32 tex_w, u32 tex_h, s32 uls, s32 ult, s32 lrs, s32 lrt,
                           s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                           u8 r, u8 g, u8 b, u8 a, u8 r2, u8 g2, u8 b2,
                           int modulate, Ps2UiSpace space);

#endif
