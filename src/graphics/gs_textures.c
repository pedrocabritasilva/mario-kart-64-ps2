#include <gsKit.h>
#include <gs_psm.h>
#include <gs_gp.h>
#include <gs_psm.h>
#include <kernel.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include "graphics/gs_renderer.h"
#include "graphics/gs_textures.h"
#include "graphics/giant_screens.h"

#define ATLAS_W       1024u
#define ATLAS_TBW     16u
#define ATLAS_COL_W   32u
#define ATLAS_COLS    (ATLAS_W / ATLAS_COL_W)
#define SHELF_CLASSES 9
#define CACHE_SLOTS   512

typedef struct { u8 open; u16 x, y, x_fin; } GsShelf;
typedef struct {
    u8 valid;
    u64 hash;
    const void *src, *pal;
    u16 ax, ay, w, h;
    u8 wrap_s, wrap_t, white_rgb;
    u32 last_pass;
} GsTexEntry;

TileRdp tiles_rdp[8];
EstadisticasTmem estadisticas_tmem;

static struct { const u8 *addr; u32 fmt, siz, width; } s_img;
static const u8 *s_tile_addr[8];
static u32 s_tile_stride[8];
static const u8 *s_bound_tex_addr;
static u32 s_bound_tex_stride;
static const u8 *s_tlut_addr;

static u32 s_atlas_tbp, s_atlas_rows, s_atlas_th;
static u32 s_pass_serial = 1, s_ram_gen = 1;
static int s_pass_mode = NORMAL_PASADA_TMEM, s_pass_failed = 0;

static GsShelf s_shelf[SHELF_CLASSES], s_shelf_page[SHELF_CLASSES];
static GsTexEntry s_cache[CACHE_SLOTS];
static u32 s_ring_y, s_ring_c;
static u32 s_upload_buf[512 * 256] __attribute__((aligned(64)));

extern void *segmentado_a_duplicado_virtual(const void *addr);

static const u8 *resolve_ptr(const void *p)
{
    const u8 *r;
    if (p == NULL) return NULL;
    r = ((uintptr_t) p < 0x10000000u) ? (const u8 *) segmentado_a_duplicado_virtual(p) : (const u8 *) p;
    if ((uintptr_t) r < 0x00100000u) return NULL;
    return r;
}

static void evict_atlas_rect(u32 x0, u32 x1, u32 y0, u32 y1)
{
    extern void ps2_evict_sprite_rect(u32 x0, u32 x1, u32 y0, u32 y1);
    int i;
    ps2_evict_sprite_rect(x0, x1, y0, y1);
    for (i = 0; i < CACHE_SLOTS; i++) {
        GsTexEntry *e = &s_cache[i];
        if (e->valid && e->ax < x1 && x0 < (u32) e->ax + e->w && e->ay < y1 && y0 < (u32) e->ay + e->h) e->valid = 0;
    }
    for (i = 0; i < SHELF_CLASSES; i++) {
        GsShelf *sh = &s_shelf[i];
        if (sh->open && sh->y < y1 && y0 < (u32) sh->y + (1u << i) && sh->x < x1 && x0 < sh->x_fin) sh->open = 0;
        sh = &s_shelf_page[i];
        if (sh->open && sh->y < y1 && y0 < (u32) sh->y + (1u << i) && sh->x < x1 && x0 < sh->x_fin) sh->open = 0;
    }
}

static u32 shelf_age(u32 c0, u32 cols, u32 y0, u32 h)
{
    extern u32 ps2_sprite_rect_min_age(u32 x0, u32 x1, u32 y0, u32 y1, u32 cur_pass);
    u32 x0 = c0 * ATLAS_COL_W, x1 = x0 + cols * ATLAS_COL_W, y1 = y0 + h;
    u32 min_age = ps2_sprite_rect_min_age(x0, x1, y0, y1, s_pass_serial);
    int i;
    for (i = 0; i < CACHE_SLOTS; i++) {
        const GsTexEntry *e = &s_cache[i];
        if (e->valid && e->ax < x1 && x0 < (u32) e->ax + e->w && e->ay < y1 && y0 < (u32) e->ay + e->h) {
            u32 age = (s_pass_serial >= e->last_pass) ? (s_pass_serial - e->last_pass) : 0u;
            if (age < min_age) min_age = age;
        }
    }
    return min_age;
}

int gs_vram_alloc_rect(u32 w, u32 h, u32 align_x, int page_aligned,
                       u16 *out_x, u16 *out_y, u32 *out_tbp, u32 *out_tbw, u32 *out_th)
{
    u32 cls = 0, sh_h, x, cols;
    GsShelf *sh;

    if (s_atlas_rows == 0) gs_tex_begin_frame();
    if (w == 0 || h == 0 || w > ATLAS_W || h > s_atlas_rows) return 0;
    if (h <= 32u) {
        while ((1u << cls) < h) cls++;
        if (page_aligned) { if (cls < 5) cls = 5; align_x = 64; }
        sh_h = 1u << cls;
    } else {
        cls = 5u + ((h - 1u) >> 5);
        if (cls >= SHELF_CLASSES) cls = SHELF_CLASSES - 1;
        if (page_aligned) align_x = 64;
        sh_h = (h + 31u) & ~31u;
    }
    if (align_x == 0) align_x = 1;
    if (sh_h > s_atlas_rows) return 0;

    cols = (w + ATLAS_COL_W - 1u) / ATLAS_COL_W;
    sh = page_aligned ? &s_shelf_page[cls] : &s_shelf[cls];
    if (sh->open) {
        x = (sh->x + align_x - 1u) & ~(align_x - 1u);
        if (x + w <= sh->x_fin) goto place;
        sh->open = 0;
    }
    {
        u32 bands = s_atlas_rows / sh_h, pos_c = ATLAS_COLS - cols + 1u, total = bands * pos_c;
        u32 row = (s_ring_y / sh_h) % bands, i, start, best = 0, best_age = 0;
        int found = 0;

        if (s_ring_c >= pos_c) { s_ring_c = 0; row = (row + 1u) % bands; }
        start = row * pos_c + s_ring_c;
        for (i = 0; i < total; i++) {
            u32 p = (start + i) % total, c0 = p % pos_c, cy = (p / pos_c) * sh_h, age;
            if ((c0 * ATLAS_COL_W) & (align_x - 1u)) continue;
            age = shelf_age(c0, cols, cy, sh_h);
            if (age == 0) continue;
            if (!found || age > best_age) { found = 1; best_age = age; best = p; if (age >= 120u) break; }
        }
        if (!found) return 0;
        x = (best % pos_c) * ATLAS_COL_W;
        sh->y = (u16) ((best / pos_c) * sh_h);
        sh->x_fin = (u16) (x + cols * ATLAS_COL_W);
        evict_atlas_rect(x, sh->x_fin, sh->y, sh->y + sh_h);
        s_ring_y = sh->y;
        s_ring_c = (best % pos_c) + cols;
        sh->open = 1;
    }
place:
    sh->x = (u16) (x + w);
    *out_x = (u16) x;
    *out_y = sh->y;
    if (out_tbp) *out_tbp = s_atlas_tbp;
    if (out_tbw) *out_tbw = ATLAS_TBW;
    if (out_th) *out_th = s_atlas_th;
    return 1;
}

void gs_tex_rebuild_atlas(void)
{
    memset(s_tile_addr, 0, sizeof(s_tile_addr));
    s_bound_tex_addr = NULL;
    s_img.addr = NULL;
    extern void gs_invalidate_state(void);
    extern void ps2_interp_reset_estado(void);
    extern void ps2_reset_sprite_cache(void);
    memset(s_cache, 0, sizeof(s_cache));
    memset(s_shelf, 0, sizeof(s_shelf));
    memset(s_shelf_page, 0, sizeof(s_shelf_page));
    s_atlas_rows = 0;
    s_ring_y = 0;
    s_ring_c = 0;
    ps2_reset_sprite_cache();
    gs_invalidate_state();
    reset_giant_screens();
    ps2_interp_reset_estado();
}

void gs_tex_init(void)
{
    memset(tiles_rdp, 0, sizeof(tiles_rdp));
    memset(&s_img, 0, sizeof(s_img));
    memset(s_tile_addr, 0, sizeof(s_tile_addr)); memset(s_tile_stride, 0, sizeof(s_tile_stride)); s_bound_tex_addr = NULL; s_bound_tex_stride = 0;
    s_tlut_addr = NULL;
    gs_tex_rebuild_atlas();
}

void gs_tex_begin_frame(void)
{
    u32 base = gs_vram_texture_start();
    u32 end = gs_vram_texture_end();
    u32 rows = (end > base) ? (((end - base) / 256u) / (ATLAS_TBW * 32u)) * 32u : 0u;
    if (rows > 256u) rows = 256u;
    if (rows < 32u) rows = 32u;
    if (s_atlas_tbp != base / 256u || s_atlas_rows != rows) {
        memset(s_cache, 0, sizeof(s_cache));
        memset(s_shelf, 0, sizeof(s_shelf));
        memset(s_shelf_page, 0, sizeof(s_shelf_page));
        s_atlas_tbp = base / 256u;
        s_atlas_rows = rows;
        s_atlas_th = 0;
        while ((1u << s_atlas_th) < s_atlas_rows) s_atlas_th++;
    }
    s_pass_serial++;
}

const void *gs_tex_current_addr(int tile_idx)
{
    int tidx = tile_idx & 7;
    return s_tile_addr[tidx] ? (const void *) s_tile_addr[tidx]
                             : (s_bound_tex_addr ? (const void *) s_bound_tex_addr : (const void *) s_img.addr);
}

void gs_tex_set_image(const void *addr, u32 fmt, u32 siz, u32 width)
{
    s_img.addr = (const u8 *) addr;
    s_img.fmt = fmt;
    s_img.siz = siz;
    s_img.width = width;
    if (fmt == 0 && siz == 2 && width == 1 && addr != NULL) {
        s_tlut_addr = (const u8 *) addr;
    } else if (addr != NULL) {
        s_bound_tex_addr = (const u8 *) addr;
        s_bound_tex_stride = (width > 1u) ? width : 0u;
    }
}

void gs_tex_set_tile(u32 w0, u32 w1)
{
    u32 idx = (w1 >> 24) & 7u;
    TileRdp *t = &tiles_rdp[idx];
    t->fmt = (w0 >> 21) & 7u;
    t->siz = (w0 >> 19) & 3u;
    t->line = (w0 >> 9) & 0x1FFu;
    t->tmem = w0 & 0x1FFu;
    t->palette = (w1 >> 20) & 0xFu;
    t->cmt = (w1 >> 18) & 3u;
    t->maskt = (w1 >> 14) & 0xFu;
    t->shiftt = (w1 >> 10) & 0xFu;
    t->cms = (w1 >> 8) & 3u;
    t->masks = (w1 >> 4) & 0xFu;
    t->shifts = w1 & 0xFu;
}

void gs_tex_set_tile_size(u32 w0, u32 w1)
{
    u32 idx = (w1 >> 24) & 7u;
    TileRdp *t = &tiles_rdp[idx];
    t->uls = (w0 >> 12) & 0xFFFu;
    t->ult = w0 & 0xFFFu;
    t->lrs = (w1 >> 12) & 0xFFFu;
    t->lrt = w1 & 0xFFFu;
}

static void bind_loaded_tile(u32 idx)
{
    int i;
    if (s_img.addr == NULL) return;
    s_bound_tex_addr = s_img.addr;
    s_bound_tex_stride = s_img.width;
    for (i = 0; i < 8; i++) {
        if (i == (int) idx || tiles_rdp[i].tmem == tiles_rdp[idx].tmem) {
            s_tile_addr[i] = s_img.addr;
            s_tile_stride[i] = s_img.width;
        }
    }
}

void gs_tex_load_block(u32 w0, u32 w1)
{
    u32 idx = (w1 >> 24) & 7u;
    int i;
    (void) w0;
    if (s_img.addr != NULL) {
        s_bound_tex_addr = s_img.addr;
        s_bound_tex_stride = 0;
        for (i = 0; i < 8; i++) {
            if (i == (int) idx || tiles_rdp[i].tmem == tiles_rdp[idx].tmem) {
                s_tile_addr[i] = s_img.addr;
                s_tile_stride[i] = 0;
            }
        }
    }
}

void gs_tex_load_tile(u32 w0, u32 w1)
{
    u32 idx = (w1 >> 24) & 7u;
    TileRdp *t = &tiles_rdp[idx];
    t->uls = (w0 >> 12) & 0xFFFu;
    t->ult = w0 & 0xFFFu;
    t->lrs = (w1 >> 12) & 0xFFFu;
    t->lrt = w1 & 0xFFFu;
    bind_loaded_tile(idx);
}

void gs_tex_load_tlut(u32 w0, u32 w1)
{
    (void) w0;
    (void) w1;
    if (s_img.addr != NULL) s_tlut_addr = s_img.addr;
}

static u32 decode_texel_rgba32(const u8 *src, u32 stride, u32 x, u32 y, u32 fmt, u32 siz, const u8 *pal, u32 pal_off)
{
    u32 idx = y * stride + x;
    if (fmt == 0u) {
        if (siz == 2u) {
            const u8 *p = src + idx * 2u;
            u16 c = ((u16) p[0] << 8) | (u16) p[1];
            u32 r = ((c >> 11) & 0x1Fu) * 255u / 31u;
            u32 g = ((c >> 6) & 0x1Fu) * 255u / 31u;
            u32 b = ((c >> 1) & 0x1Fu) * 255u / 31u;
            return r | (g << 8) | (b << 16) | ((c & 1u) ? 0x80000000u : 0u);
        } else {
            const u8 *p = src + idx * 4u;
            u32 a = ((u32) p[3] + 1u) >> 1;
            return p[0] | ((u32) p[1] << 8) | ((u32) p[2] << 16) | ((a > 0x80u ? 0x80u : a) << 24);
        }
    } else if (fmt == 2u) {
        u8 ci = (siz == 0u) ? ((src[idx >> 1] >> ((idx & 1u) ? 0 : 4)) & 0xFu) : src[idx];
        if (!pal) return (u32) ci * 0x010101u | 0x80000000u;
        {
            const u8 *pe = pal + (pal_off + ci) * 2u;
            u16 c = ((u16) pe[0] << 8) | (u16) pe[1];
            u32 r = ((c >> 11) & 0x1Fu) * 255u / 31u;
            u32 g = ((c >> 6) & 0x1Fu) * 255u / 31u;
            u32 b = ((c >> 1) & 0x1Fu) * 255u / 31u;
            return r | (g << 8) | (b << 16) | ((c & 1u) ? 0x80000000u : 0u);
        }
    } else if (fmt == 3u) {
        if (siz == 0u) {
            u8 v = (src[idx >> 1] >> ((idx & 1u) ? 0 : 4)) & 0xFu;
            u32 i4 = v * 17u;
            return i4 | (i4 << 8) | (i4 << 16) | ((v & 1u) ? 0x80000000u : 0u);
        } else if (siz == 1u) {
            u8 v = src[idx];
            u32 i4 = (v >> 4) * 17u;
            u32 a = ((v & 0xFu) * 0x80u) / 15u;
            return i4 | (i4 << 8) | (i4 << 16) | (a << 24);
        } else {
            const u8 *p = src + idx * 2u;
            u32 a = ((u32) p[1] + 1u) >> 1;
            return p[0] | ((u32) p[0] << 8) | ((u32) p[0] << 16) | ((a > 0x80u ? 0x80u : a) << 24);
        }
    } else {
        u32 v = (siz == 0u) ? (((src[idx >> 1] >> ((idx & 1u) ? 0 : 4)) & 0xFu) * 17u) : src[idx];
        u32 a = v ? 0x80u : 0u;
        return v | (v << 8) | (v << 16) | (a << 24);
    }
}

static u64 hash_region(const u8 *src, u32 stride, u32 u0, u32 v0, u32 w, u32 h, u32 fmt, u32 siz, const u8 *pal, u32 white_rgb)
{
    u64 k = 14695981039346656037ULL ^ ((u64) (uintptr_t) src) ^ (((u64) (uintptr_t) pal) << 7);
    u32 bpp_shift = (siz == 3u) ? 2u : ((siz == 2u) ? 1u : 0u);
    u32 y, x, step_y = (w * h <= 4096u) ? 1u : ((h > 16u) ? (h >> 4) : 1u);
    k ^= ((u64) u0 << 48) ^ ((u64) v0 << 36) ^ ((u64) w << 24) ^ ((u64) h << 12);
    k ^= ((u64) stride << 6) ^ ((u64) fmt << 3) ^ ((u64) siz << 1) ^ (u64) white_rgb;
    if (src) {
        for (y = 0; y < h; y += step_y) {
            const u8 *row = src + (((v0 + y) * stride + u0) << bpp_shift);
            u32 rb = (w << bpp_shift);
            u32 step_x = (w * h <= 4096u) ? 4u : ((rb > 32u) ? (rb >> 3) : 4u);
            for (x = 0; x + 4u <= rb; x += step_x) {
                u32 vw = (u32) row[x] | ((u32) row[x + 1] << 8) | ((u32) row[x + 2] << 16) | ((u32) row[x + 3] << 24);
                k = (k ^ vw) * 1099511628211ULL;
            }
        }
    }
    if (pal) {
        u32 p0 = (u32) pal[0] | ((u32) pal[1] << 8) | ((u32) pal[2] << 16) | ((u32) pal[3] << 24);
        u32 p1 = (u32) pal[16] | ((u32) pal[17] << 8) | ((u32) pal[18] << 16) | ((u32) pal[19] << 24);
        k = (k ^ p0 ^ ((u64) p1 << 32)) * 1099511628211ULL;
    }
    return k * 11400714819323198485ULL;
}

static void fill_tex_info(const GsTexEntry *e, TextureInfo *out)
{
    int rep_s = (e->wrap_s && (e->w & (e->w - 1u)) == 0u && (e->ax & (e->w - 1u)) == 0u);
    int rep_t = (e->wrap_t && (e->h & (e->h - 1u)) == 0u && (e->ay & (e->h - 1u)) == 0u);
    u32 wms = rep_s ? 3u : 2u;
    u32 wmt = rep_t ? 3u : 2u;
    u32 minu = rep_s ? (e->w - 1u) : (u32) e->ax;
    u32 maxu = rep_s ? (u32) e->ax : ((u32) e->ax + e->w - 1u);
    u32 minv = rep_t ? (e->h - 1u) : (u32) e->ay;
    u32 maxv = rep_t ? (u32) e->ay : ((u32) e->ay + e->h - 1u);
    out->tex0 = GS_SETREG_TEX0(s_atlas_tbp, ATLAS_TBW, GS_PSM_32, 10, s_atlas_th, 1, 0, 0, 0, 0, 0, 0);
    out->clamp = GS_SETREG_CLAMP(wms, wmt, minu, maxu, minv, maxv);
    out->width = e->w;
    out->height = e->h;
    out->maceta_w = (float) ATLAS_W;
    out->maceta_h = (float) (1u << s_atlas_th);
    out->maceta_w_inv = 1.0f / out->maceta_w;
    out->maceta_h_inv = 1.0f / out->maceta_h;
    out->origen_s = (float) e->ax;
    out->origen_t = (float) e->ay;
    out->envoltura_s = e->wrap_s;
    out->envoltura_t = e->wrap_t;
}

int gs_tex_prepare(int tile_idx, int tlut_mode, int flags, TextureInfo *out)
{
    int tidx = tile_idx & 7;
    const TileRdp *t = &tiles_rdp[tidx];
    const u8 *raw_src = s_tile_addr[tidx] ? s_tile_addr[tidx] : (s_bound_tex_addr ? s_bound_tex_addr : s_img.addr);
    u32 tile_st = s_tile_addr[tidx] ? s_tile_stride[tidx] : s_bound_tex_stride;
    const u8 *src = resolve_ptr(raw_src);
    const u8 *pal = (tlut_mode != 0 || t->fmt == 2u) ? resolve_ptr(s_tlut_addr) : NULL;
    u32 u0 = t->uls >> 2, v0 = t->ult >> 2;
    u32 w = ((t->lrs - t->uls) >> 2) + 1u;
    u32 line_texels = (t->line != 0u) ? (((u32) t->line * 8u) << (t->siz == 0u ? 1u : 0u)) >> (t->siz == 2u ? 1u : (t->siz == 3u ? 2u : 0u)) : 0u;
    u32 stride = (tile_st > 1u) ? tile_st : ((line_texels > w) ? line_texels : w);
    u32 h = ((t->lrt - t->ult) >> 2) + 1u;
    u8 wrap_s = ((t->cms & 2u) == 0u && t->masks != 0u) ? 1u : 0u;
    u8 wrap_t = ((t->cmt & 2u) == 0u && t->maskt != 0u) ? 1u : 0u;
    u8 white_rgb = (flags & BLANCO_RGB_TMEM) ? 1u : 0u;
    u64 chash;
    int i, free_slot = -1, oldest = 0;

    if (s_atlas_rows == 0) gs_tex_begin_frame();
    if (find_giant_screen(raw_src, out)) return 1;
    if (!src || w == 0 || h == 0 || w > 512u || h > 256u) return 0;
    if (stride == 0) stride = w;

    chash = hash_region(src, stride, u0, v0, w, h, t->fmt, t->siz, pal, white_rgb);
    for (i = 0; i < CACHE_SLOTS; i++) {
        if (s_cache[i].valid && s_cache[i].hash == chash && s_cache[i].w == w && s_cache[i].h == h &&
            s_cache[i].wrap_s == wrap_s && s_cache[i].wrap_t == wrap_t && s_cache[i].white_rgb == white_rgb) {
            s_cache[i].last_pass = s_pass_serial;
            estadisticas_tmem.golpes++;
            fill_tex_info(&s_cache[i], out);
            return 1;
        }
        if (!s_cache[i].valid && free_slot < 0) free_slot = i;
        if (s_cache[i].last_pass < s_cache[oldest].last_pass) oldest = i;
    }

    if (s_pass_mode == REGISTRO_PASADA_TMEM || !gs_upload_fits(w * h * 4u)) { s_pass_failed = 1; return 0; }

    {
        u16 ax = 0, ay = 0;
        u32 tbp = 0, tbw = 0, th = 0, y, x, pal_off = (t->siz == 0u) ? ((u32) t->palette * 16u) : 0u;
        int slot = (free_slot >= 0) ? free_slot : oldest;

        u32 req_align = ((w & (w - 1u)) == 0u && w > 64u) ? w : 64u;
        if (!gs_vram_alloc_rect(w, h, req_align, 0, &ax, &ay, &tbp, &tbw, &th)) {
            if (gs_hires()) { s_pass_failed = 1; return 0; }
            gs_tex_rebuild_atlas();
            gs_tex_begin_frame();
            if (!gs_vram_alloc_rect(w, h, req_align, 0, &ax, &ay, &tbp, &tbw, &th)) { s_pass_failed = 1; return 0; }
        }
        for (y = 0; y < h; y++) {
            u32 *dst_row = s_upload_buf + y * w;
            for (x = 0; x < w; x++) {
                u32 px = decode_texel_rgba32(src, stride, u0 + x, v0 + y, t->fmt, t->siz, pal, pal_off);
                if (white_rgb) px = (px & 0xFF000000u) | 0x00FFFFFFu;
                dst_row[x] = px;
            }
        }
        FlushCache(0);
        gs_upload_image(tbp, tbw, GS_PSM_32, ax, ay, s_upload_buf, w, h, w * h * 4u);
        s_cache[slot] = (GsTexEntry){ 1, chash, src, pal, ax, ay, (u16) w, (u16) h, wrap_s, wrap_t, white_rgb, s_pass_serial };
        estadisticas_tmem.decodificaciones++;
        fill_tex_info(&s_cache[slot], out);
        return 1;
    }
}

void gs_tex_begin_pass(int mode) { s_pass_mode = mode; s_pass_failed = 0; }
u32 gs_tex_series(void) { return s_pass_serial ^ (s_ram_gen << 16); }
int gs_tex_pass_failed(void) { return s_pass_failed; }
void gs_tex_notify_ram_write(const void *dst, u32 size)
{
    const u8 *p0 = resolve_ptr(dst);
    const u8 *p1 = p0 ? (p0 + size) : NULL;
    int i;
    s_ram_gen++;
    if (!p0 || size == 0) return;
    for (i = 0; i < CACHE_SLOTS; i++) {
        if (s_cache[i].valid) {
            const u8 *s = (const u8 *) s_cache[i].src;
            const u8 *pl = (const u8 *) s_cache[i].pal;
            if ((s >= p0 && s < p1) || (pl && pl >= p0 && pl < p1)) {
                s_cache[i].valid = 0;
            }
        }
    }
}
void gs_tex_register_static(const void *start, u32 size, int permanent) { (void) start; (void) size; (void) permanent; }
void gs_tex_set_static_range(const void *start, u32 size) { (void) start; (void) size; }
int gs_tex_is_static_src(const void *orig, u32 len, u32 *gen) { (void) orig; (void) len; if (gen) *gen = s_ram_gen; return 1; }
const void *gs_tex_current_image(u32 *width_siz_fmt) { if (width_siz_fmt) *width_siz_fmt = (s_img.width << 16) | (s_img.siz << 8) | s_img.fmt; return s_img.addr; }
const void *gs_tex_current_tlut(void) { return s_tlut_addr; }

void gs_tex_cache_usage(u32 *entries, u32 *bytes, u32 *capacity)
{
    u32 cnt = 0, used = 0;
    int i;
    for (i = 0; i < CACHE_SLOTS; i++) {
        if (s_cache[i].valid) { cnt++; used += (u32) s_cache[i].w * (u32) s_cache[i].h * 4u; }
    }
    if (entries) *entries = cnt;
    if (bytes) *bytes = used;
    if (capacity) *capacity = ATLAS_W * s_atlas_rows * 4u;
}
