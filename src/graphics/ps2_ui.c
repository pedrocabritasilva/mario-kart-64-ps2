#include "system/ps2_enhancements.h"
#include "graphics/ps2_ui.h"

extern int ps2_queue_sprite_gradient(const void *tex_addr, const void *pal_addr, u32 fmt,
                                     u32 tex_w, u32 tex_h, s32 uls, s32 ult, s32 lrs, s32 lrt,
                                     s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                                     u8 r, u8 g, u8 b, u8 a, u8 r2, u8 g2, u8 b2,
                                     int modulate, int ws_center);
extern int ps2_queue_sprite(const void *tex_addr, const void *pal_addr, u32 fmt,
                            u32 tex_w, u32 tex_h, s32 uls, s32 ult, s32 lrs, s32 lrt,
                            s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                            u8 r, u8 g, u8 b, u8 a, int modulate, int ws_center);

static inline int ps2_ui_resolve_ws_center(Ps2UiSpace space) {
    if (!mk64_widescreen) return 0;
    return (space == PS2_UI_SPACE_CANVAS_4_3) ? 1 : 0;
}

int ps2_ui_rect(s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                u8 r, u8 g, u8 b, u8 a, Ps2UiSpace space) {
    if (dst_w <= 0 || dst_h <= 0 || a == 0) return -1;
    return ps2_queue_sprite(NULL, NULL, 0, 1, 1, 0, 0, 1, 1,
                            dst_x, dst_y, dst_w, dst_h,
                            r, g, b, a, 0, ps2_ui_resolve_ws_center(space));
}

int ps2_ui_sprite(const void *tex_addr, const void *pal_addr, Ps2UiFormat fmt,
                  u32 tex_w, u32 tex_h, s32 uls, s32 ult, s32 lrs, s32 lrt,
                  s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                  u8 r, u8 g, u8 b, u8 a, int modulate, Ps2UiSpace space) {
    if (!tex_addr || dst_w <= 0 || dst_h <= 0) return -1;
    return ps2_queue_sprite(tex_addr, pal_addr, (u32) fmt, tex_w, tex_h,
                            uls, ult, lrs, lrt, dst_x, dst_y, dst_w, dst_h,
                            r, g, b, a, modulate, ps2_ui_resolve_ws_center(space));
}

int ps2_ui_sprite_gradient(const void *tex_addr, const void *pal_addr, Ps2UiFormat fmt,
                           u32 tex_w, u32 tex_h, s32 uls, s32 ult, s32 lrs, s32 lrt,
                           s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                           u8 r, u8 g, u8 b, u8 a, u8 r2, u8 g2, u8 b2,
                           int modulate, Ps2UiSpace space) {
    if (!tex_addr || dst_w <= 0 || dst_h <= 0) return -1;
    return ps2_queue_sprite_gradient(tex_addr, pal_addr, (u32) fmt, tex_w, tex_h,
                                     uls, ult, lrs, lrt, dst_x, dst_y, dst_w, dst_h,
                                     r, g, b, a, r2, g2, b2, modulate, ps2_ui_resolve_ws_center(space));
}
