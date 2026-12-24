#include <string.h>
#include <ultra64.h>
#include <gsKit.h>
#include "graphics/gs_renderer.h"
#include "graphics/giant_screens.h"

int ps2_jumbo_tint = 0;

#define JUMBOTRON_N64_W       128
#define JUMBOTRON_N64_H       96
#define JUMBOTRON_TILE_BYTES  0x1000u
#define JUMBOTRON_TOTAL_BYTES (6u * JUMBOTRON_TILE_BYTES)
#define JUMBOTRON_BAND_BYTES  (128u * 32u * 4u)

typedef struct {
    const u8 *base_target;
    int base_x, base_y;
    int dirty, valid, visible_recently;
    u32 frame_counter;
} JumbotronState;

static JumbotronState s_jumbotron;

void reset_giant_screens(void)
{
    memset(&s_jumbotron, 0, sizeof(s_jumbotron));
}

void update_jumbotron_screen(int x, int y, int w, int h, const void *base_target)
{
    const u8 *dst = (const u8 *) base_target;
    if (dst == NULL || w <= 0 || h <= 0) return;

    if (s_jumbotron.base_target != dst || s_jumbotron.base_x != x || s_jumbotron.base_y != y) {
        s_jumbotron.base_target = dst;
        s_jumbotron.base_x = x;
        s_jumbotron.base_y = y;
        s_jumbotron.visible_recently = 4;
    }
    s_jumbotron.dirty = 1;
}

void copy_giant_screen(int x, int y, int w, int h, const void *objetivo)
{
    update_jumbotron_screen(x, y, w, h, objetivo);
}

static void capture_jumbotron_surface(void)
{
    u32 dst_vram = gs_vram_texture_end();
    int hires_mode = gs_hires();

    if (!s_jumbotron.dirty || s_jumbotron.base_target == NULL) return;
    if (s_jumbotron.valid && s_jumbotron.visible_recently <= 0) {
        s_jumbotron.dirty = 0;
        return;
    }
    if (s_jumbotron.visible_recently > 0) s_jumbotron.visible_recently--;

    s_jumbotron.frame_counter++;
    if (hires_mode && s_jumbotron.valid && (s_jumbotron.frame_counter & 1u) != 0u) return;

    s_jumbotron.dirty = 0;
    {
        float widen = (gs_scale_y > 0.01f) ? ((gs_scale_x * 240.0f) / (gs_scale_y * 320.0f)) : 1.0f;
        float full_w = (float) JUMBOTRON_N64_W * gs_scale_x;
        float cap_w = full_w / widen;
        float cap_x = (float) s_jumbotron.base_x * gs_scale_x + (full_w - cap_w) * 0.5f;

        if (hires_mode) {
            int band, ok = 1;
            for (band = 0; band < 3; band++) {
                float band_y = (float) (s_jumbotron.base_y + band * 32) * gs_scale_y;
                if (!gs_copy_from_screen(cap_x, band_y, cap_w, 32.0f * gs_scale_y,
                                         dst_vram + (u32) band * JUMBOTRON_BAND_BYTES, 128, 32)) {
                    ok = 0;
                    break;
                }
            }
            if (ok) s_jumbotron.valid = 1;
        } else {
            if (gs_copy_from_screen(cap_x, (float) s_jumbotron.base_y * gs_scale_y,
                                    cap_w, (float) JUMBOTRON_N64_H * gs_scale_y,
                                    dst_vram, 256, 128)) {
                s_jumbotron.valid = 1;
            }
        }
    }
}

void begin_giant_screens_frame(void)
{
    if (!gs_hires()) capture_jumbotron_surface();
}

void end_giant_screens_frame(void)
{
    if (gs_hires()) capture_jumbotron_surface();
}

int find_giant_screen(const void *orig_, TextureInfo *salida)
{
    const u8 *p = (const u8 *) orig_;
    u32 offset, tile_idx, tile_col, tile_row;

    if (p == NULL || s_jumbotron.base_target == NULL) return 0;
    if (p < s_jumbotron.base_target || p >= s_jumbotron.base_target + JUMBOTRON_TOTAL_BYTES) return 0;

    s_jumbotron.visible_recently = 4;
    if (!s_jumbotron.valid) return 0;

    offset = (u32) (p - s_jumbotron.base_target);
    tile_idx = offset / JUMBOTRON_TILE_BYTES;
    if (tile_idx >= 6u) return 0;

    tile_col = tile_idx & 1u;
    tile_row = tile_idx >> 1;

    if (gs_hires()) {
        u32 band_vram = gs_vram_texture_end() + tile_row * JUMBOTRON_BAND_BYTES;
        salida->tex0 = GS_SETREG_TEX0(band_vram / 256u, 2u, GS_PSM_CT32, 7u, 5u, 1, 0, 0, 0, 0, 0, 0);
        salida->clamp = GS_SETREG_CLAMP(2, 2, 0u, 127u, 0u, 31u);
        salida->width = 64u;
        salida->height = 32u;
        salida->maceta_w = 128.0f;
        salida->maceta_h = 32.0f;
        salida->maceta_w_inv = 1.0f / 128.0f;
        salida->maceta_h_inv = 1.0f / 32.0f;
        salida->origen_s = (float) tile_col * 64.0f;
        salida->origen_t = 0.0f;
    } else {
        salida->tex0 = GS_SETREG_TEX0(gs_vram_texture_end() / 256u, 4u, GS_PSM_CT32, 8u, 7u, 1, 0, 0, 0, 0, 0, 0);
        salida->clamp = GS_SETREG_CLAMP(2, 2, 0u, 255u, 0u, 127u);
        salida->width = 64u;
        salida->height = 32u;
        salida->maceta_w = 256.0f;
        salida->maceta_h = 128.0f;
        salida->maceta_w_inv = 1.0f / 256.0f;
        salida->maceta_h_inv = 1.0f / 128.0f;
        salida->origen_s = (float) tile_col * 128.0f;
        salida->origen_t = (float) tile_row * 42.666667f;
    }
    salida->envoltura_s = 0;
    salida->envoltura_t = 0;
    return 1;
}
