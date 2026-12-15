#ifndef GRAPHICS_TEXTURE_MEMORY_H
#define GRAPHICS_TEXTURE_MEMORY_H

#include <tamtypes.h>

/* N64 RDP tile descriptor state (set via G_SETTILE / G_SETTILESIZE). */
typedef struct {
    u8 fmt, siz;
    u16 line;      /* row stride in 64-bit words */
    u16 tmem;      /* TMEM offset in 64-bit words */
    u8 palette;
    u8 cms, cmt;
    u8 masks, maskt;
    u8 shifts, shiftt;
    u16 uls, ult, lrs, lrt;
} TileRdp;

extern TileRdp tiles_rdp[8];

/* Resolved PS2 GS VRAM texture slot and UV atlas transform. */
typedef struct {
    u64 tex0;      /* TBP/TBW/PSM/TW/TH fields ready; caller supplies TFX/TCC */
    u64 clamp;     /* GS wrap/clamp modes and atlas sub-region bounds */
    u32 width, height;  /* decoded region dimensions in texels */
    float maceta_w, maceta_h;   /* GS power-of-two texture dimensions */
    float maceta_w_inv, maceta_h_inv;
    float origen_s, origen_t;   /* sub-region origin inside the GS atlas */
    u8 envoltura_s, envoltura_t;    /* 1 if axis wraps (G_TX_WRAP) */
} TextureInfo;

void tmem_inicializar(void);
void tmem_begin_frame(void);
void tmem_fijar_imagen(const void *addr, u32 fmt, u32 siz, u32 width);
void tmem_fijar_tile(u32 w0, u32 w1);
void tmem_fijar_tamanio_tile(u32 w0, u32 w1);
void tmem_cargar_bloque(u32 w0, u32 w1);
void tmem_cargar_tile(u32 w0, u32 w1);
void tmem_cargar_tlut(u32 w0, u32 w1);

#define BLANCO_RGB_TMEM 1 /* only texel alpha is sampled; use white RGB slot */
#define TMEM_PARA_RECT  2 /* requested by G_TEXRECT */
int preparar_textura(int tile, int tlut_mode, int flags, TextureInfo *out);

#define NORMAL_PASADA_TMEM     0
#define REGISTRO_PASADA_TMEM   1
#define REPETICION_PASADA_TMEM 2
void pasada_empezar_tmem(int mode);
u32 cargar_serie_tmem(void);
int tmem_pasada_fallido(void);

typedef struct {
    u32 decodificaciones;
    u32 golpes;
    u32 entradas_cache;
    u32 bytes_carga;
    u32 hash_bytes;
    u32 golpes_memo;
    u32 bytes_hash_paleta;
    u32 firmas_paleta_usadas;
    u32 claves_calculadas;
    u32 firmas_carga_usadas;
    u32 bytes_firmas;
    u32 golpes_memo_sig;
    u32 malo_memo_sig;
} EstadisticasTmem;
extern EstadisticasTmem estadisticas_tmem;
extern u32 loads_malo_tmem;

void ps2_tmem_estatico_rango(const void *start, u32 size);
void escribir_ram_tmem_ps2(const void *dst, u32 size);
void ps2_tmem_estatico_bloque(const void *start, u32 size, int permanent);
int estatico_origen_tmem(const void *orig, u32 len, u32 *gen);
const void *tmem_timg(u32 *width_siz_fmt);

#ifdef SMK64_MEDIDOR
void tmem_uso_cache(u32 *entries, u32 *bytes, u32 *capacity);
#endif

#endif
