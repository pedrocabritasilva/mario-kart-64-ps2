#ifndef GRAPHICS_GS_TEXTURES_H
#define GRAPHICS_GS_TEXTURES_H

#include <tamtypes.h>

typedef struct {
    u8 fmt, siz;
    u16 line, tmem;
    u8 palette, cms, cmt, masks, maskt, shifts, shiftt;
    u16 uls, ult, lrs, lrt;
} TileRdp;

extern TileRdp tiles_rdp[8];

typedef struct {
    u64 tex0, clamp;
    u32 width, height;
    float maceta_w, maceta_h, maceta_w_inv, maceta_h_inv;
    float origen_s, origen_t;
    u8 envoltura_s, envoltura_t;
} TextureInfo;

typedef struct {
    u32 decodificaciones, golpes, entradas_cache, bytes_carga, hash_bytes;
    u32 golpes_memo, bytes_hash_paleta, firmas_paleta_usadas, claves_calculadas;
    u32 firmas_carga_usadas, bytes_firmas, golpes_memo_sig, malo_memo_sig;
} EstadisticasTmem;

extern EstadisticasTmem estadisticas_tmem;

#define BLANCO_RGB_TMEM        1
#define TMEM_PARA_RECT         2
#define NORMAL_PASADA_TMEM     0
#define REGISTRO_PASADA_TMEM   1
#define REPETICION_PASADA_TMEM 2

void gs_tex_init(void);
void gs_tex_begin_frame(void);
void gs_tex_rebuild_atlas(void);
void gs_tex_set_image(const void *addr, u32 fmt, u32 siz, u32 width);
void gs_tex_set_tile(u32 w0, u32 w1);
void gs_tex_set_tile_size(u32 w0, u32 w1);
void gs_tex_load_block(u32 w0, u32 w1);
void gs_tex_load_tile(u32 w0, u32 w1);
void gs_tex_load_tlut(u32 w0, u32 w1);
int gs_tex_prepare(int tile, int tlut_mode, int flags, TextureInfo *out);
void gs_tex_begin_pass(int mode);
u32 gs_tex_series(void);
u32 gs_tex_bind_gen(void);
int gs_tex_pass_failed(void);
void gs_tex_notify_ram_write(const void *dst, u32 size);
void gs_tex_register_static(const void *start, u32 size, int permanent);
void gs_tex_set_static_range(const void *start, u32 size);
int gs_tex_is_static_src(const void *orig, u32 len, u32 *gen);
const void *gs_tex_current_image(u32 *width_siz_fmt);
const void *gs_tex_current_tlut(void);
int gs_vram_alloc_rect(u32 w, u32 h, u32 align_x, int page_aligned,
                       u16 *out_x, u16 *out_y, u32 *out_tbp, u32 *out_tbw, u32 *out_th);
void gs_tex_cache_usage(u32 *entries, u32 *bytes, u32 *capacity);

#endif
