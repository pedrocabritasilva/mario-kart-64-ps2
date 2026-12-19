#include <string.h>

#include <ultra64.h>
#include <gsKit.h>

#include "graphics/gs_renderer.h"
#include "graphics/giant_screens.h"

#define JUMBOTRON_N64_W 128
#define JUMBOTRON_N64_H 96
#define JUMBOTRON_TILE_BYTES 0x1000u
#define JUMBOTRON_TOTAL_BYTES (6u * JUMBOTRON_TILE_BYTES)

typedef struct {
    const u8 *base_target;
    int base_x;
    int base_y;
    int dirty;
    int valid;
    u32 frame_counter;
} JumbotronState;

static JumbotronState s_jumbotron;

void reset_giant_screens(void)
{
    memset(&s_jumbotron, 0, sizeof(s_jumbotron));
}

void copy_giant_screen(int x, int y, int w, int h, const void *objetivo)
{
    const u8 *dst = (const u8 *) objetivo;
    int tile_col, tile_row, tile_idx;

    if (dst == NULL || w != 64 || h != 32) {
        return;
    }

    if (s_jumbotron.base_target == NULL) {
        s_jumbotron.base_x = x;
        s_jumbotron.base_y = y;
        s_jumbotron.base_target = dst;
    }

    tile_col = (x - s_jumbotron.base_x) / 64;
    tile_row = (y - s_jumbotron.base_y) / 32;
    if (tile_col < 0 || tile_col > 1 || tile_row < 0 || tile_row > 2) {
        s_jumbotron.base_x = x;
        s_jumbotron.base_y = y;
        s_jumbotron.base_target = dst;
        s_jumbotron.valid = 0;
        tile_col = 0;
        tile_row = 0;
    }

    tile_idx = tile_row * 2 + tile_col;
    s_jumbotron.base_target = dst - (u32) tile_idx * JUMBOTRON_TILE_BYTES;
    s_jumbotron.dirty = 1;
}

static void capture_jumbotron_surface(void)
{
    u32 dst_vram = gs_vram_texture_end();
    int hires_mode = gs_hires();
    int dw = hires_mode ? 128 : 256;
    int dh = hires_mode ? 96 : 192;

    if (!s_jumbotron.dirty || s_jumbotron.base_target == NULL) {
        return;
    }

    s_jumbotron.frame_counter++;
    if (hires_mode && s_jumbotron.valid && (s_jumbotron.frame_counter & 1u) != 0u) {
        return;
    }

    s_jumbotron.dirty = 0;
    {
        
        float widen = (gs_scale_y > 0.01f) ? ((gs_scale_x * 240.0f) / (gs_scale_y * 320.0f)) : 1.0f;
        float full_w = (float) JUMBOTRON_N64_W * gs_scale_x;
        float cap_w = full_w / widen;
        float cap_x = (float) s_jumbotron.base_x * gs_scale_x + (full_w - cap_w) * 0.5f;
        if (gs_copy_from_screen(cap_x,
                                (float) s_jumbotron.base_y * gs_scale_y,
                                cap_w,
                                (float) JUMBOTRON_N64_H * gs_scale_y,
                                dst_vram, dw, dh)) {
            s_jumbotron.valid = 1;
        }
    }
}

void begin_giant_screens_frame(void)
{
    if (!gs_hires()) {
        capture_jumbotron_surface();
    }
}

void end_giant_screens_frame(void)
{
    if (gs_hires()) {
        capture_jumbotron_surface();
    }
}

int find_giant_screen(const void *orig_, TextureInfo *salida)
{
    const u8 *p = (const u8 *) orig_;
    u32 offset, tile_idx, tile_col, tile_row;
    int hires_mode = gs_hires();
    u32 tw = hires_mode ? 7u : 8u;
    u32 th = hires_mode ? 7u : 8u;
    u32 tbw = hires_mode ? 2u : 4u;
    float scale = hires_mode ? 1.0f : 2.0f;
    float tile_w = 64.0f * scale;
    float tile_h = 32.0f * scale;
    float ox, oy;

    if (p == NULL || !s_jumbotron.valid || s_jumbotron.base_target == NULL) {
        return 0;
    }
    if (p < s_jumbotron.base_target || p >= s_jumbotron.base_target + JUMBOTRON_TOTAL_BYTES) {
        return 0;
    }

    offset = (u32) (p - s_jumbotron.base_target);
    tile_idx = offset / JUMBOTRON_TILE_BYTES;
    if (tile_idx >= 6u) {
        return 0;
    }

    tile_col = tile_idx & 1u;
    tile_row = tile_idx >> 1;
    ox = (float) tile_col * tile_w;
    oy = (float) tile_row * tile_h;

    salida->tex0 = GS_SETREG_TEX0(gs_vram_texture_end() / 256u, tbw, GS_PSM_CT32, tw, th, 1, 0, 0, 0, 0, 0, 0);
    salida->clamp = GS_SETREG_CLAMP(2, 2, (u32) ox, (u32) (ox + tile_w) - 1u, (u32) oy, (u32) (oy + tile_h) - 1u);
    salida->width = (u32) tile_w;
    salida->height = (u32) tile_h;
    salida->maceta_w = (float) (1u << tw);
    salida->maceta_h = (float) (1u << th);
    salida->maceta_w_inv = 1.0f / salida->maceta_w;
    salida->maceta_h_inv = 1.0f / salida->maceta_h;
    salida->origen_s = ox;
    salida->origen_t = oy;
    salida->envoltura_s = 0;
    salida->envoltura_t = 0;
    return 1;
}
