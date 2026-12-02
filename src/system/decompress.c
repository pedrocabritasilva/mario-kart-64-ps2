#include <stdint.h>
#include <string.h>

#include <ultra64.h>

#include "graphics/texture_memory.h"
#include "system/ps2_system.h"

#define LONGITUD_CABECERA_MIO0 16
#define DCACHE_SLOTS 96
#include <stdlib.h>
#define DCACHE_POOL_BYTES (6 * 1024 * 1024)
static u8 *dcache_pool = NULL;
static u32 dcache_used = 0;
static struct { u32 h0, h1, size, off; } dcache_tab[DCACHE_SLOTS];
static int dcache_n = 0;
static u32 dcache_hash(const u8 *p, u32 n, u32 seed) { u32 h = seed, i, lim = n < 256 ? n : 256; for (i = 0; i < lim; i++) h = h * 16777619u ^ p[i]; if (n > 256) { for (i = n - 128; i < n; i++) h = h * 16777619u ^ p[i]; } return h ? h : 1; }

int codificar_mio0(const unsigned char *in, unsigned int longitud, unsigned char *salida);
void decodificar_tkmk00(uint8_t *tkmk, uint8_t *tmp_buf, uint8_t *rgba16, int32_t alpha_color);

static u32 leer_be_u32(const u8 *p)
{
    return ((u32) p[0] << 24) | ((u32) p[1] << 16) | ((u32) p[2] << 8) | p[3];
}

static void mio0decode_impl(u8 *orig_, u8 *dst);

void mio0decode(u8 *orig_, u8 *dst)
{
    u32 size = leer_be_u32(&orig_[4]), csz = leer_be_u32(&orig_[12]) + 64, h0 = dcache_hash(orig_, csz, 0x4D494F30u), h1 = size;
    int i;
    escribir_ram_tmem_ps2(dst, size);
    if (!dcache_pool) dcache_pool = (u8 *) memalign(64, DCACHE_POOL_BYTES);
    if (!dcache_pool) { mio0decode_impl(orig_, dst); escribir_ram_tmem_ps2(dst, size); return; }
    for (i = 0; i < dcache_n; i++) if (dcache_tab[i].h0 == h0 && dcache_tab[i].h1 == h1 && dcache_tab[i].size == size) { memcpy(dst, &dcache_pool[dcache_tab[i].off], size); escribir_ram_tmem_ps2(dst, size); return; }
    mio0decode_impl(orig_, dst);
    if (dcache_n < DCACHE_SLOTS && dcache_used + ((size + 63u) & ~63u) <= DCACHE_POOL_BYTES) { dcache_tab[dcache_n].h0 = h0; dcache_tab[dcache_n].h1 = h1; dcache_tab[dcache_n].size = size; dcache_tab[dcache_n].off = dcache_used; memcpy(&dcache_pool[dcache_used], dst, size); dcache_used += (size + 63u) & ~63u; dcache_n++; }
    escribir_ram_tmem_ps2(dst, size);
}

static void mio0decode_impl(u8 *orig_, u8 *dst)
{
    u32 tamanio_dest;
    u32 desplazamiento_comp;
    u32 desplazamiento_sin_comp;
    u32 escrito = 0;
    u32 indice_bit = 0;
    u32 indice_comp = 0;
    u32 indice_sin_comp = 0;
    const u8 *bits = &orig_[LONGITUD_CABECERA_MIO0];

    if (orig_[0] != 'M' || orig_[1] != 'I' || orig_[2] != 'O' || orig_[3] != '0') {
        registrar("mio0decode: cabecera invalida en %p", orig_);
        detener_por_error("datos MIO0 corruptos");
    }

    tamanio_dest = leer_be_u32(&orig_[4]);
    desplazamiento_comp = leer_be_u32(&orig_[8]);
    desplazamiento_sin_comp = leer_be_u32(&orig_[12]);

    while (escrito < tamanio_dest) {
        if (bits[indice_bit >> 3] & (0x80 >> (indice_bit & 7))) {
            dst[escrito++] = orig_[desplazamiento_sin_comp + indice_sin_comp++];
        } else {
            const u8 *v = &orig_[desplazamiento_comp + indice_comp];
            u32 longitud = (v[0] >> 4) + 3;
            u32 distancia = (((u32) (v[0] & 0x0F)) << 8) + v[1] + 1;
            u8 *salida = &dst[escrito];
            const u8 *from = salida - distancia;
            u32 i;

            indice_comp += 2;
            for (i = 0; i < longitud; i++) {
                salida[i] = from[i];
            }
            escrito += longitud;
        }
        indice_bit++;
    }
}

void funcion_80040030(u8 *orig_, u8 *dst)
{
    mio0decode(orig_, dst);
}

static const u8 *orig_codificacion;

s32 funcion_80040174(void *buffer, s32 size, s32 dest)
{
    (void) dest;
    /* En N64 esta etapa preparaba el diccionario en `dest` */
    orig_codificacion = (const u8 *) buffer;
    return size;
}

s32 mio0encode(s32 entrada, s32 size, s32 dest)
{
    (void) entrada;
    if (orig_codificacion == NULL || size <= 0) {
        return 0;
    }
    return codificar_mio0(orig_codificacion, (unsigned int) size, (unsigned char *) (uintptr_t) dest);
}

void tkmk00decode(u32 *orig_, u8 *tmp_buffer, u16 *salida_rgba_16, s32 alpha_color_2)
{
    const u8 *h = (const u8 *) orig_;
    u32 size = (u32) ((h[8] << 8) | h[9]) * (u32) ((h[10] << 8) | h[11]) * 2;
    u32 h0 = dcache_hash(h, 512, 0x544B4D4Bu ^ (u32) alpha_color_2), h1 = size ^ ((u32) alpha_color_2 << 16);
    int i;
    escribir_ram_tmem_ps2(salida_rgba_16, size);
    if (!dcache_pool) dcache_pool = (u8 *) memalign(64, DCACHE_POOL_BYTES);
    for (i = 0; i < dcache_n; i++) if (dcache_tab[i].h0 == h0 && dcache_tab[i].h1 == h1 && dcache_tab[i].size == size) { memcpy(salida_rgba_16, &dcache_pool[dcache_tab[i].off], size); escribir_ram_tmem_ps2(salida_rgba_16, size); return; }
    decodificar_tkmk00((uint8_t *) orig_, tmp_buffer, (uint8_t *) salida_rgba_16, alpha_color_2);
    if (dcache_n < DCACHE_SLOTS && dcache_used + ((size + 63u) & ~63u) <= DCACHE_POOL_BYTES) { dcache_tab[dcache_n].h0 = h0; dcache_tab[dcache_n].h1 = h1; dcache_tab[dcache_n].size = size; dcache_tab[dcache_n].off = dcache_used; memcpy(&dcache_pool[dcache_used], salida_rgba_16, size); dcache_used += (size + 63u) & ~63u; dcache_n++; }
    escribir_ram_tmem_ps2(salida_rgba_16, size);
}
