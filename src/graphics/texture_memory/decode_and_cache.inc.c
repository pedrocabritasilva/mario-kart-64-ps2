// Decodificar y cache

static void decode_row(const TileRdp *tile, u32 t, u32 count, u32 *out, const u32 *lut, int is_ia16, u32 white_mask)
{
    u32 base = tile->tmem * 8 + t * tile->line * 8;
    u32 swap_halves = (t & 1) ? 4 : 0;
    u32 s = 0;
    u32 word_idx = base >> 3;

    switch (tile->siz) {
        case G_IM_SIZ_4b:
            for (; s + 16 <= count; s += 16, word_idx++) {
                u64 v = tmem_64[word_idx & (PALABRAS_TMEM - 1)];
                u32 k;
                if (swap_halves) v = swap_u64_halves(v);
                for (k = 0; k < 8; k++, v >>= 8) {
                    out[s + k * 2] = lut[(v >> 4) & 0xF];
                    out[s + k * 2 + 1] = lut[v & 0xF];
                }
            }
            for (; s + 1 < count; s += 2) {
                u32 n = s_tmem[((base + (s >> 1)) ^ swap_halves) & 0xFFF];
                out[s] = lut[n >> 4];
                out[s + 1] = lut[n & 0xF];
            }
            if (s < count) {
                out[s] = lut[s_tmem[((base + (s >> 1)) ^ swap_halves) & 0xFFF] >> 4];
            }
            break;
        case G_IM_SIZ_8b:
            for (; s + 8 <= count; s += 8, word_idx++) {
                u64 v = tmem_64[word_idx & (PALABRAS_TMEM - 1)];
                if (swap_halves) v = swap_u64_halves(v);
                out[s] = lut[v & 0xFF];
                out[s + 1] = lut[(v >> 8) & 0xFF];
                out[s + 2] = lut[(v >> 16) & 0xFF];
                out[s + 3] = lut[(v >> 24) & 0xFF];
                out[s + 4] = lut[(v >> 32) & 0xFF];
                out[s + 5] = lut[(v >> 40) & 0xFF];
                out[s + 6] = lut[(v >> 48) & 0xFF];
                out[s + 7] = lut[v >> 56];
            }
            for (; s < count; s++) {
                out[s] = lut[s_tmem[((base + s) ^ swap_halves) & 0xFFF]];
            }
            break;
        case G_IM_SIZ_16b:
            if (is_ia16) {
                for (; s + 4 <= count; s += 4, word_idx++) {
                    u64 v = tmem_64[word_idx & (PALABRAS_TMEM - 1)];
                    if (swap_halves) v = swap_u64_halves(v);
                    out[s]     = from_ia16(__builtin_bswap16((u16)v)) | white_mask;
                    out[s + 1] = from_ia16(__builtin_bswap16((u16)(v >> 16))) | white_mask;
                    out[s + 2] = from_ia16(__builtin_bswap16((u16)(v >> 32))) | white_mask;
                    out[s + 3] = from_ia16(__builtin_bswap16((u16)(v >> 48))) | white_mask;
                }
            } else {
                for (; s + 4 <= count; s += 4, word_idx++) {
                    u64 v = tmem_64[word_idx & (PALABRAS_TMEM - 1)];
                    if (swap_halves) v = swap_u64_halves(v);
                    out[s]     = from_rgba16(__builtin_bswap16((u16)v)) | white_mask;
                    out[s + 1] = from_rgba16(__builtin_bswap16((u16)(v >> 16))) | white_mask;
                    out[s + 2] = from_rgba16(__builtin_bswap16((u16)(v >> 32))) | white_mask;
                    out[s + 3] = from_rgba16(__builtin_bswap16((u16)(v >> 48))) | white_mask;
                }
            }
            for (; s < count; s++) {
                u32 c = tmem16((base + s * 2) ^ swap_halves);
                out[s] = (is_ia16 ? from_ia16(c) : from_rgba16(c)) | white_mask;
            }
            break;
        default:
            for (s = 0; s < count; s++) {
                u32 a = ((base + s * 2) ^ swap_halves) & 0x7FF;

                out[s] = (s_tmem[a] | (s_tmem[a + 1] << 8) | (s_tmem[0x800 + a] << 16) | alpha_gs[s_tmem[0x800 + a + 1]]) | white_mask;
            }
            break;
    }
}

#define TAMANIO_CACHE 1024
#define MAX_DECODIFICACION (256 * 256)

typedef struct {
    u32 key[2];
    u16 x, y;      /* hueco en el atlas, en texels */
    u16 ranura_w, ranura_h;
    u32 w, h;
    u64 clamp;
    u8 envoltura_s, envoltura_t;
    u8 valido;
    u32 pasada_usado;  /* ultima pasada que la uso (serie_pasada) */
    const u8 *src; /* RAM de la que se cargo (reutilizacion del hueco) */
    u8 nativo;     /* hueco alineado a pagina con TEX0 propio y REPEAT del GS */
    u8 tw, th;     /* log2 del tamano (TEX0 propio) */
} CacheEntry;

static CacheEntry s_cache[TAMANIO_CACHE];
static u32 decode_buf[MAX_DECODIFICACION] __attribute__((aligned(16)));

/* Memo de las ultimas preparaciones */
#define TAMANIO_MEMO 512

typedef struct {
    u32 version;
    u32 k0, seed;
    CacheEntry *e;
    const u8 *orig;
    u32 ek0, ek1, orig_sig;
} PrepMemo;

static PrepMemo memo[TAMANIO_MEMO];
static u32 siguiente_memo;

/* Atlas de texturas */
static u32 ilog2_ceil(u32 v)
{
    u32 n = 0;

    while ((1u << n) < v) {
        n++;
    }
    return n;
}

#define ATLAS_W     1024
#define ATLAS_TBW   (ATLAS_W / 64)
#define ATLAS_TW    10
#define ATLAS_MAX_H 512 /* TH del GS: 9 */
#define CLASSES_ESTANTE 10 /* alturas 1..512 */

static u32 atlas_tbp;   /* bloque de 256 bytes donde empieza */
/* Texturas con paleta nativas del GS */
#define RENGLONES_POOL_CI   96
#define RANURAS_IDX_CI   48  /* PSMT8 up to 64x64: 16 blocks each */
#define RANURAS_CLUT_CI  64  /* 256-color CT32 CLUT: 4 blocks */
#define CI_CLUT_BASE   (RANURAS_IDX_CI * 16)
#define CI4_IDX_SLOTS    96  /* PSMT4 up to 64x32: 4 blocks each */
#define CI4_CLUT_SLOTS  128  /* 16-color CT32 CLUT: 1 block each */
#define CI4_IDX_BASE   1024
#define CI4_CLUT_BASE  (CI4_IDX_BASE + CI4_IDX_SLOTS * 4)
static u32 ci_tbp;      /* 0: sin reserva */
static u32 bg320_tbp;   /* 0: sin reserva (160 KB: 320x240 CT16S o PSMT8+CLUT) */
static u32 bg320_hash;  /* firma del fondo 320x240 actual */
static u32 logo256_tbp;
static u32 logo256_hash;
static int bg320_es_ci8;
static u32 bg320_buf[320 * 240] __attribute__((aligned(16)));
static u32 bg320_clut[256] __attribute__((aligned(16)));
static u32 atlas_rows;  /* filas utiles */
static u32 atlas_th;
static u32 anillo_y, anillo_c; /* ultima franja abierta: fila y columna siguiente */

/* El atlas se reparte en columnas: al abrir una estanteria solo se desaloja su franja dentro de
   las columnas que ocupa, no el ancho entero (una textura de 128 filas desalojaba 512 KB). */
#define ATLAS_COL_W 256
#define ATLAS_COLS  (ATLAS_W / ATLAS_COL_W)

typedef struct {
    u16 y, x, x_fin;
    u8 open;
} Estante;

static Estante estante[CLASSES_ESTANTE];
/* Estantes de huecos alineados a pagina (64x32) */
static Estante estante_pagina[CLASSES_ESTANTE];

/* Ultima pasada que uso alguna textura de cada fila de cada columna del atlas. */
static u32 uso_celda[ATLAS_COLS][ATLAS_MAX_H];

static inline void marcar_uso_atlas(u32 x, u32 w, u32 y, u32 h)
{
    u32 c, c_fin = (x + w + ATLAS_COL_W - 1) / ATLAS_COL_W;
    u32 fin = y + h < ATLAS_MAX_H ? y + h : ATLAS_MAX_H;

    for (c = x / ATLAS_COL_W; c < c_fin && c < ATLAS_COLS; c++) {
        u32 *u = uso_celda[c], r;

        for (r = y; r < fin; r++) {
            u[r] = serie_pasada;
        }
    }
}

/* Pasadas desde el ultimo uso de las filas [y, y + h) en las columnas [c0, c0 + cols) */
static u32 edad_franja(u32 c0, u32 cols, u32 y, u32 h)
{
    u32 edad = 0xFFFFFFFFu, c, r;
    u32 fin = y + h < ATLAS_MAX_H ? y + h : ATLAS_MAX_H;

    for (c = c0; c < c0 + cols && c < ATLAS_COLS; c++) {
        const u32 *u = uso_celda[c];

        for (r = y; r < fin; r++) {
            u32 e = serie_pasada - u[r];

            edad = e < edad ? e : edad;
        }
    }
    return edad;
}

static void tmem_invalidate_vram(void);

void ps2_tmem_rebuild_atlas(void) { extern void gs_invalidate_state(void); extern void reset_giant_screens(void); extern void ps2_interp_reset_estado(void); tmem_invalidate_vram(); atlas_rows = 0; ci_tbp = 0; bg320_hash = 0; logo256_hash = 0; gs_invalidate_state(); reset_giant_screens(); ps2_interp_reset_estado(); }

void tmem_begin_frame(void)
{
    if (gs_take_lost_uploads()) {
        ps2_tmem_rebuild_atlas();
    }
    if (atlas_rows == 0) {
        u32 base = gs_vram_texture_start();
        u32 renglones = (gs_vram_texture_end() - base) / (ATLAS_TBW * 8192) * 32; /* filas de paginas enteras */

        atlas_tbp = base / 256;
        atlas_rows = renglones > ATLAS_MAX_H ? ATLAS_MAX_H : renglones;
#ifndef SMK64_SIN_CLUT
        if (renglones >= atlas_rows + RENGLONES_POOL_CI) {
            ci_tbp = atlas_tbp + (atlas_rows / 32) * ATLAS_TBW * 32;
        } else if (atlas_rows >= 96 + RENGLONES_POOL_CI + 64) {
            atlas_rows -= (RENGLONES_POOL_CI + 64);
            ci_tbp = atlas_tbp + (atlas_rows / 32) * ATLAS_TBW * 32;
        }
#endif
        if (renglones >= atlas_rows + RENGLONES_POOL_CI + 40) {
            bg320_tbp = atlas_tbp + ((atlas_rows + RENGLONES_POOL_CI) / 32) * ATLAS_TBW * 32;
            bg320_hash = 0;
        }
        if (renglones >= atlas_rows + RENGLONES_POOL_CI + 64) {
            logo256_tbp = atlas_tbp + ((atlas_rows + RENGLONES_POOL_CI + 40) / 32) * ATLAS_TBW * 32;
            logo256_hash = 0;
        }
        if (renglones >= atlas_rows + RENGLONES_POOL_CI + 80) {
            bg320_tbp = atlas_tbp + ((atlas_rows + RENGLONES_POOL_CI) / 32) * ATLAS_TBW * 32;
            bg320_hash = 0;
        }
        if (renglones >= atlas_rows + RENGLONES_POOL_CI + 112) {
            logo256_tbp = atlas_tbp + ((atlas_rows + RENGLONES_POOL_CI + 80) / 32) * ATLAS_TBW * 32;
            logo256_hash = 0;
        }
        atlas_th = ilog2_ceil(atlas_rows);
        anillo_y = anillo_c = 0;
        registrar("texturas: atlas %ux%u en %x", (unsigned) ATLAS_W, (unsigned) atlas_rows, (unsigned) base);
    }
}

static void desalojar_zona_atlas(u32 x0, u32 x1, u32 y0, u32 y1)
{
    int i;

    for (i = 0; i < TAMANIO_CACHE; i++) {
        CacheEntry *e = &s_cache[i];

        if (e->valido && e->y < y1 && y0 < (u32) e->y + e->ranura_h && e->x < x1 && x0 < (u32) e->x + e->ranura_w) {
            e->valido = 0;
            /* Solo importa si este frame ya la uso */
            if (e->pasada_usado == serie_pasada) {
                desalojado_en_pasada = 1;
            }
        }
    }
    for (i = 0; i < CLASSES_ESTANTE; i++) {
        Estante *sh = &estante[i];

        if (sh->open && sh->y < y1 && y0 < (u32) sh->y + (1u << i) && sh->x < x1 && x0 < sh->x_fin) {
            sh->open = 0;
        }
        sh = &estante_pagina[i];
        if (sh->open && sh->y < y1 && y0 < (u32) sh->y + (1u << i) && sh->x < x1 && x0 < sh->x_fin) {
            sh->open = 0;
        }
    }
}

#define CONSERVAR_REUTILIZAR 3
#define EDAD_FRANJA_LIBRE 120 /* pasadas sin uso: de 1 a 4 s segun haya frame intermedio */

static CacheEntry *reutilizar_candidato(const u8 *orig_, u32 w, u32 h, int envolver_s, int envolver_t, int nativo)
{
    int i;

    if (orig_ == NULL) {
        return NULL;
    }
    /* Se guardan hasta CONSERVAR_REUTILIZAR versiones de cada buffer */
    {
        CacheEntry *oldest = NULL;
        int n = 0;

        for (i = 0; i < TAMANIO_CACHE; i++) {
            CacheEntry *e = &s_cache[i];

            if (e->valido && e->src == orig_ && e->ranura_w == w && e->h == h && e->envoltura_s == envolver_s &&
                e->envoltura_t == envolver_t && e->nativo == nativo) {
                n++;
                if (e->pasada_usado != serie_pasada && (oldest == NULL || (s32) (e->pasada_usado - oldest->pasada_usado) < 0)) {
                    oldest = e;
                }
            }
        }
        return (n >= CONSERVAR_REUTILIZAR) ? oldest : NULL;
    }
}

/* Reserva un hueco de w x h (h potencia de 2 si repite en T */
static int reservar_atlas(u32 w, u32 h, u32 alinear_x, int pagina_alineado, u16 *salida_x, u16 *salida_y, u16 *salida_h)
{
    u32 cls = 0, estante_h, x, cols;
    Estante *sh;

    while ((1u << cls) < h) {
        cls++;
    }
    if (pagina_alineado) {
        /* Origen en una pagina */
        if (cls < 5) {
            cls = 5;
        }
        alinear_x = 64;
    }
    estante_h = 1u << cls;
    if (cls >= CLASSES_ESTANTE || estante_h > atlas_rows || w > ATLAS_W) {
        return 0;
    }
    cols = (w + ATLAS_COL_W - 1) / ATLAS_COL_W;
    sh = pagina_alineado ? &estante_pagina[cls] : &estante[cls];
    if (sh->open) {
        x = (sh->x + alinear_x - 1) & ~(alinear_x - 1);
        if (x + w <= sh->x_fin) {
            goto colocar;
        }
        sh->open = 0;
    }
    {
        /* Franja nueva: la de uso mas viejo, recorriendo las posiciones en anillo. Las que tienen
           texturas en uso se saltan (desalojarlas obliga a decodificarlas y subirlas otra vez). */
        u32 franjas = atlas_rows / estante_h, pos_c = ATLAS_COLS - cols + 1, total = franjas * pos_c;
        u32 fila = (anillo_y / estante_h) % franjas, i, inicio, mejor = 0, mejor_edad = 0;
        int hay = 0;

        if (anillo_c >= pos_c) {
            anillo_c = 0;
            fila = (fila + 1) % franjas;
        }
        inicio = fila * pos_c + anillo_c;

        for (i = 0; i < total; i++) {
            u32 p = (inicio + i) % total, c0 = p % pos_c, cy = p / pos_c * estante_h, e;

            if ((c0 * ATLAS_COL_W) & (alinear_x - 1)) {
                continue; /* REPEAT: el origen va alineado al ancho */
            }
            e = edad_franja(c0, cols, cy, estante_h);
            if (e == 0 && gs_hires()) {
                continue; /* hires replays the frame per band: what it already used must stay */
            }
            if (!hay || e > mejor_edad) {
                hay = 1;
                mejor_edad = e;
                mejor = p;
                if (e >= EDAD_FRANJA_LIBRE) {
                    break;
                }
            }
        }
        if (!hay) {
            return 0;
        }
        x = (mejor % pos_c) * ATLAS_COL_W;
        sh->y = (u16) (mejor / pos_c * estante_h);
        sh->x_fin = (u16) (x + cols * ATLAS_COL_W);
        desalojar_zona_atlas(x, sh->x_fin, sh->y, sh->y + estante_h);
        anillo_y = sh->y;
        anillo_c = mejor % pos_c + cols;
        sh->open = 1;
    }
colocar:
    sh->x = (u16) (x + w);
    *salida_x = (u16) x;
    *salida_y = sh->y;
    *salida_h = (u16) estante_h;
    return 1;
}

/* Hash de la TMEM (clave de la cache) */
static u32 clave_nh[TAMANIO_TMEM / 4 + 4];

static void inicializar_clave_nh(void)
{
    u32 x = 0x2545F491u;
    u32 i;

    for (i = 0; i < sizeof(clave_nh) / sizeof(clave_nh[0]); i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        clave_nh[i] = x;
    }
}

static inline u32 rotl32(u32 x, u32 r)
{
    return (x << r) | (x >> (32 - r));
}

static u32 palabras_hash(const u32 *p, u32 n, u32 h)
{
    const u32 *k = clave_nh;
    u32 lo0 = h, hi0 = 0, lo1 = 0, hi1 = 0;
    u32 i;

    for (i = 0; i + 4 <= n; i += 4, p += 4, k += 4) {
        u32 a0 = p[0] + k[0], b0 = p[1] + k[1];
        u32 a1 = p[2] + k[2], b1 = p[3] + k[3];
        u32 l0, h0, l1, h1;

        __asm__("multu %4, %5\n\t"
                "multu1 %6, %7\n\t"
                "mflo %0\n\t"
                "mfhi %1\n\t"
                "mflo1 %2\n\t"
                "mfhi1 %3"
                : "=&r"(l0), "=&r"(h0), "=&r"(l1), "=&r"(h1)
                : "r"(a0), "r"(b0), "r"(a1), "r"(b1)
                : "hi", "lo");
        lo0 += l0;
        hi0 += h0;
        lo1 += l1;
        hi1 += h1;
    }
    for (; i + 2 <= n; i += 2, p += 2, k += 2) {
        u32 a0 = p[0] + k[0], b0 = p[1] + k[1];
        u32 l0, h0;

        __asm__("multu %2, %3\n\t"
                "mflo %0\n\t"
                "mfhi %1"
                : "=&r"(l0), "=&r"(h0)
                : "r"(a0), "r"(b0)
                : "hi", "lo");
        lo0 += l0;
        hi0 += h0;
    }
    if (i < n) {
        lo0 += p[0] * 0x9E3779B1u;
    }
    h = lo0 ^ rotl32(hi0, 7) ^ rotl32(lo1, 13) ^ rotl32(hi1, 21) ^ (n << 2);
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    return h ^ (h >> 16);
}

/* start y len en bytes, multiplos de 8 (siempre lo son */
static u32 hash_tmem(u32 empezar, u32 largo, u32 h);

/* Parte de la clave que depende de la paleta */
static u32 clave_paleta(const TileRdp *tile, u32 k1)
{
    u32 primer = (tile->siz == G_IM_SIZ_4b) ? tile->palette : 0;
    u32 bancos = (tile->siz == G_IM_SIZ_4b) ? 1 : BANCOS_PALETA;
    u32 b;

    for (b = primer; b < primer + bancos; b++) {
        if (!firmas_paleta_validas[b]) {
#ifdef SMK64_PROF
            estadisticas_tmem.bytes_hash_paleta += bancos * 16 * 8;
#endif
            return hash_tmem((PRIMERA_PALABRA_PALETA + primer * 16) * 8, bancos * 16 * 8, k1);
        }
    }
#ifdef SMK64_PROF
    estadisticas_tmem.firmas_paleta_usadas++;
#endif
#ifdef SMK64_TMEM_CHECK
    /* Comprobacion */
    apply_pending_loads();
    for (b = primer; b < primer + bancos; b++) {
        u32 packed[8], k;
        static u32 errores;

        for (k = 0; k < 8; k++) {
            packed[k] = (tmem16((PRIMERA_PALABRA_PALETA + b * 16 + k * 2) * 8) << 16) |
                        tmem16((PRIMERA_PALABRA_PALETA + b * 16 + k * 2 + 1) * 8);
        }
        if (palabras_hash(packed, 8, 0x50414C00u | b) != firmas_paleta[b] && errores++ < 20) {
            registrar("TMEM_CHECK: firma de paleta %u no coincide", (unsigned) b);
        }
    }
#endif
    return palabras_hash(&firmas_paleta[primer], bancos, k1 ^ 0x7A1E77E5u);
}

static u32 hash_tmem(u32 empezar, u32 largo, u32 h)
{
    const u32 *w = (const u32 *) s_tmem;

    aplicar_cargas_que_tocan(empezar / 8, (largo + 7) / 8);
#ifdef SMK64_TMEM_CHECK
    comparar_con_sombra(empezar, largo, "hash");
#endif
#if defined(SMK64_PROF) || defined(SMK64_MEDIDOR)
    estadisticas_tmem.hash_bytes += largo > TAMANIO_TMEM ? TAMANIO_TMEM : largo;
#endif
    empezar &= 0xFFF;
    if (largo > TAMANIO_TMEM) {
        largo = TAMANIO_TMEM;
    }
    if (empezar + largo <= TAMANIO_TMEM) {
        return palabras_hash(w + empezar / 4, largo / 4, h);
    }
    h = palabras_hash(w + empezar / 4, (TAMANIO_TMEM - empezar) / 4, h);
    return palabras_hash(w, (largo - (TAMANIO_TMEM - empezar)) / 4, h);
}

#if defined(SMK64_MEDIDOR) || defined(SMK64_DEV)
void tmem_uso_cache(u32 *entradas, u32 *bytes, u32 *capacidad)
{
    u32 n = 0, total = 0;
    int i;

    for (i = 0; i < TAMANIO_CACHE; i++) {
        if (s_cache[i].valido) {
            n++;
            total += (u32) s_cache[i].ranura_w * s_cache[i].ranura_h * 4;
        }
    }
    *entradas = n;
    *bytes = total;
    *capacidad = ATLAS_W * atlas_rows * 4;
}
#endif

/* Tamano de un eje: region del tile, con mascara y espejo. */
static void eje(u32 lo, u32 hi, u32 mascara, u32 cm, u32 *size, u32 *decodificar, int *espejo, int *clamp)
{
    u32 tamanio_tile = ((hi >> 2) - (lo >> 2)) + 1;

    if (tamanio_tile > 1024) {
        tamanio_tile = 1024;
    }
    *espejo = 0;
    *clamp = 0;
    if (mascara != 0 && !(cm & G_TX_CLAMP)) {
        /* Repeticion: el GS repite la potencia de 2 de la mascara. */
        *decodificar = 1u << mascara;
        if (cm & G_TX_MIRROR) {
            *decodificar <<= 1;
            *espejo = 1;
        }
    } else {
        *decodificar = tamanio_tile;
        *clamp = 1;
    }
    *size = tamanio_tile;
}

static void fill_output(CacheEntry *e, TextureInfo *salida)
{
    e->pasada_usado = serie_pasada;
    marcar_uso_atlas(e->x, e->ranura_w, e->y, e->ranura_h);
    salida->clamp = e->clamp;
    salida->width = e->w;
    salida->height = e->h;
    if (e->nativo) {
        /* Textura propia que empieza en la pagina de su hueco */
        u32 pagina = (e->y / 32u) * ATLAS_TBW + e->x / 64u;

        salida->tex0 = GS_SETREG_TEX0(atlas_tbp + pagina * 32, ATLAS_TBW, GS_PSM_CT32, e->tw, e->th, 1, 0, 0, 0, 0, 0, 0);
        salida->maceta_w = (float) (1u << e->tw);
        salida->maceta_h = (float) (1u << e->th);
        salida->maceta_w_inv = 1.0f / salida->maceta_w;
        salida->maceta_h_inv = 1.0f / salida->maceta_h;
        salida->origen_s = 0.0f;
        salida->origen_t = 0.0f;
    } else {
        salida->tex0 = GS_SETREG_TEX0(atlas_tbp, ATLAS_TBW, GS_PSM_CT32, ATLAS_TW, atlas_th, 1, 0, 0, 0, 0, 0, 0);
        salida->maceta_w = (float) ATLAS_W;
        salida->maceta_h = (float) (1u << atlas_th);
        salida->maceta_w_inv = 1.0f / salida->maceta_w;
        salida->maceta_h_inv = 1.0f / salida->maceta_h;
        salida->origen_s = (float) e->x;
        salida->origen_t = (float) e->y;
    }
    salida->envoltura_s = e->envoltura_s;
    salida->envoltura_t = e->envoltura_t;
}

static void decode_texture(const TileRdp *tile, int tlut_modo, int banderas, u32 decrementar_w, u32 decrementar_h, u32 arriba_w, int mir_s,
                           int mir_t)
{
    u32 blanco = (banderas & BLANCO_RGB_TMEM) ? 0x00FFFFFFu : 0;
    u32 medio_w = mir_s ? decrementar_w / 2 : decrementar_w;
    u32 medio_h = mir_t ? decrementar_h / 2 : decrementar_h;
    u32 lut_buf[256];
    const u32 *lut = NULL;
    int es_ia16 = 0;
    u32 x, y, n = 0;

    apply_pending_loads();
#ifdef SMK64_TMEM_CHECK
    comparar_con_sombra(0, TAMANIO_TMEM, "decode_buf");
#endif
    /* Tabla por formato */
    if (tile->siz == G_IM_SIZ_4b || tile->siz == G_IM_SIZ_8b) {
        if (tile->fmt == G_IM_FMT_CI || tlut_modo != 0) {
            u32 primer = (tile->siz == G_IM_SIZ_4b) ? 256 + tile->palette * 16 : 256;

            n = (tile->siz == G_IM_SIZ_4b) ? 16 : 256;
            for (x = 0; x < n; x++) {
                u32 e = tmem16((primer + x) * 8);

                lut_buf[x] = ((tlut_modo == 3) ? from_ia16(e) : from_rgba16(e)) | blanco;
            }
            lut = lut_buf;
        } else {
            const u32 *orig_;

            if (tile->siz == G_IM_SIZ_4b) {
                orig_ = (tile->fmt == G_IM_FMT_IA) ? lut_ia4 : lut_i4;
                n = 16;
            } else {
                orig_ = (tile->fmt == G_IM_FMT_IA) ? lut_ia8 : lut_i8;
                n = 256;
            }
            if (blanco) {
                for (x = 0; x < n; x++) {
                    lut_buf[x] = orig_[x] | blanco;
                }
                lut = lut_buf;
            } else {
                lut = orig_;
            }
        }
    } else if (tile->siz == G_IM_SIZ_16b) {
        es_ia16 = tile->fmt == G_IM_FMT_IA || tile->fmt == G_IM_FMT_I;
    }

    for (y = 0; y < decrementar_h; y++) {
        u32 *renglon = &decode_buf[y * arriba_w];

        if (mir_t && y >= medio_h) {
            /* Filas espejadas */
            memcpy(renglon, &decode_buf[(decrementar_h - 1 - y) * arriba_w], arriba_w * 4);
            continue;
        }
        decode_row(tile, y, medio_w, renglon, lut, es_ia16, blanco);
        for (x = medio_w; x < decrementar_w; x++) {
            renglon[x] = renglon[decrementar_w - 1 - x];
        }
        for (; x < arriba_w; x++) {
            renglon[x] = renglon[decrementar_w - 1];
        }
    }
}

static int prepare_tmem_impl(int indice_tile, int tlut_modo, int banderas, TextureInfo *salida);

#define MAX_REC_PREP  1024
#define HASH_PREP     2048

typedef struct {
    u32 contador;
    TileRdp tile;
    u8 tlut_modo, flags, ok;
    TextureInfo out;
} RecPrep;

static RecPrep rec_prep[MAX_REC_PREP];
static s16 hash_prep[HASH_PREP];
static int rec_n_prep;

static u32 prepare_key(u32 contador, const TileRdp *tile, int tlut_modo, int banderas)
{
    const u8 *b = (const u8 *) tile;
    u32 h = contador * 0x9E3779B1u ^ ((u32) tlut_modo << 8) ^ ((u32) banderas << 12);
    u32 i;

    for (i = 0; i < sizeof(TileRdp); i++) {
        h = (h ^ b[i]) * 0x01000193u;
    }
    return h;
}

static RecPrep *find_prep(u32 h, u32 contador, const TileRdp *tile, int tlut_modo, int banderas, int insertar)
{
    u32 i;

    for (i = 0; i < HASH_PREP; i++) {
        s16 *ranura = &hash_prep[(h + i) & (HASH_PREP - 1)];

        if (*ranura < 0) {
            if (!insertar || rec_n_prep >= MAX_REC_PREP) {
                return NULL;
            }
            *ranura = (s16) rec_n_prep;
            return &rec_prep[rec_n_prep++];
        }
        {
            RecPrep *r = &rec_prep[*ranura];

            if (r->contador == contador && r->tlut_modo == tlut_modo && r->flags == banderas &&
                memcmp(&r->tile, tile, sizeof(TileRdp)) == 0) {
                return r;
            }
        }
    }
    return NULL;
}

void pasada_empezar_tmem(int mode)
{
    serie_pasada++;
    modo_pasada = mode;
    pasada_fallido = 0;
    desalojado_en_pasada = 0;
    contador_carga = 0;
    if (mode == REGISTRO_PASADA_TMEM) {
        memset(hash_prep, 0xFF, sizeof(hash_prep));
        rec_n_prep = 0;
    }
}

u32 cargar_serie_tmem(void)
{
    return contador_carga ^ (serie_pasada << 20);
}

int tmem_pasada_fallido(void)
{
    return pasada_fallido || (modo_pasada == REGISTRO_PASADA_TMEM && desalojado_en_pasada);
}

int preparar_textura(int indice_tile, int tlut_modo, int banderas, TextureInfo *salida)
{
    const TileRdp *tile = &tiles_rdp[indice_tile];
    int r;
    EMPEZAR_PROF(PREPARAR_PROF);

    if (modo_pasada == REPETICION_PASADA_TMEM) {
        RecPrep *rec = find_prep(prepare_key(contador_carga, tile, tlut_modo, banderas), contador_carga, tile, tlut_modo, banderas, 0);

        if (rec == NULL) {
            /* Este punto no se preparo en el frame real (p */
            pasada_fallido = 1;
            FIN_PROF(PREPARAR_PROF);
            return 0;
        }
        *salida = rec->out;
        FIN_PROF(PREPARAR_PROF);
        return rec->ok;
    }
    r = prepare_tmem_impl(indice_tile, tlut_modo, banderas, salida);
    if (modo_pasada == REGISTRO_PASADA_TMEM) {
        RecPrep *rec = find_prep(prepare_key(contador_carga, tile, tlut_modo, banderas), contador_carga, tile, tlut_modo, banderas, 1);

        if (rec == NULL) {
            pasada_fallido = 1;
        } else {
            rec->contador = contador_carga;
            rec->tile = *tile;
            rec->tlut_modo = (u8) tlut_modo;
            rec->flags = (u8) banderas;
            rec->ok = (u8) r;
            rec->out = *salida;
        }
    }
    FIN_PROF(PREPARAR_PROF);
    return r;
}

/* Parte de la clave que depende del contenido de la TMEM */
static u32 content_key(const TileRdp *tile, int tlut_modo, u32 h, u32 decrementar_w, u32 decrementar_h, int mir_s, int mir_t,
                       int *de_pendiente, int con_paleta)
{
    u32 bytes_linea = tile->line * 8;
    u32 k1;

    *de_pendiente = 0;
    if (tile->siz == G_IM_SIZ_32b) {
        k1 = hash_tmem(tile->tmem * 8, bytes_linea * ((mir_t ? decrementar_h / 2 : decrementar_h) + 1), h);
        k1 = hash_tmem(0x800 + tile->tmem * 8, bytes_linea * decrementar_h, k1);
    } else {
        /* Exactamente lo que lee decode_row */
        u32 renglones = mir_t ? decrementar_h / 2 : decrementar_h;
        u32 texels = mir_s ? decrementar_w / 2 : decrementar_w;
        u32 bytes_renglon = (tile->siz == G_IM_SIZ_4b) ? (texels + 1) / 2 : texels << (tile->siz - 1);
        u32 largo = renglones ? (renglones - 1) * bytes_linea + ((bytes_renglon + 7) & ~7u) : 0;
        RegistroCarga *r = (largo != 0) ? carga_que_contiene(tile->tmem, largo / 8) : NULL;

        if (r != NULL) {
            u32 v[4];

            if (!r->firma_calculada) {
                /* Primer uso */
                r->sig = firma_carga(r->src, r->words, r->contador_inicial, r->dxt);
                r->firma_calculada = 1;
            }
            v[0] = r->sig;
            v[1] = tile->tmem - r->start;
            v[2] = largo;
            v[3] = 0x4C4F4144u;
            k1 = palabras_hash(v, 4, h ^ 0x1B873593u);
            *de_pendiente = r->pendiente;
#ifdef SMK64_PROF
            estadisticas_tmem.firmas_carga_usadas++;
#endif
#ifdef SMK64_TMEM_CHECK
            {
                /* Comprobacion: lo que hay en la TMEM es lo que dejo la carga. */
                static u32 errores;
                u32 w, acc = r->contador_inicial;

                apply_pending_loads();
                *de_pendiente = 0;
                for (w = 0; w < r->words; w++, acc += r->dxt) {
                    u64 v = (acc & 0x800) ? swap_u64_halves(r->src[w]) : r->src[w];

                    if (tmem_64[r->start + w] != v) {
                        if (errores++ < 20) {
                            registrar("TMEM_CHECK: carga en %u+%u no coincide en la palabra %u", (unsigned) r->start,
                                    (unsigned) r->words, (unsigned) w);
                        }
                        break;
                    }
                }
                if (firma_carga(r->src, r->words, r->contador_inicial, r->dxt) != r->sig && errores++ < 20) {
                    registrar("TMEM_CHECK: firma de la carga en %u desactualizada", (unsigned) r->start);
                }
            }
#endif
        } else {
            k1 = hash_tmem(tile->tmem * 8, largo, h);
        }
    }
    if (con_paleta && (tile->fmt == G_IM_FMT_CI || tlut_modo != 0)) {
        k1 = clave_paleta(tile, k1);
    }
    return k1;
}

typedef struct {
    u32 key, clave2;
    u32 pasada_usado, ultimo_uso;
    u8 valido;
} CiSlot;

static CiSlot ci_idx[RANURAS_IDX_CI], ci_clut[RANURAS_CLUT_CI];

/* Hires: a dropped frame's uploads never reached VRAM, so nothing cached there can be trusted */
static CiSlot ci4_idx[CI4_IDX_SLOTS];
static CiSlot ci4_clut[CI4_CLUT_SLOTS];

static void tmem_invalidate_vram(void)
{
    int i;

    for (i = 0; i < TAMANIO_CACHE; i++) {
        s_cache[i].valido = 0;
    }
    for (i = 0; i < CLASSES_ESTANTE; i++) {
        estante[i].open = 0;
        estante_pagina[i].open = 0;
    }
    for (i = 0; i < RANURAS_IDX_CI; i++) {
        ci_idx[i].valido = 0;
    }
    for (i = 0; i < RANURAS_CLUT_CI; i++) {
        ci_clut[i].valido = 0;
    }
    for (i = 0; i < CI4_IDX_SLOTS; i++) {
        ci4_idx[i].valido = 0;
    }
    for (i = 0; i < CI4_CLUT_SLOTS; i++) {
        ci4_clut[i].valido = 0;
    }
}
static u32 reloj_ci;
static u8 ci_buf[64 * 64] __attribute__((aligned(16)));
static u32 ci_clut_buf[256] __attribute__((aligned(16)));
u32 subidas_ci, golpes_ci;

static int ranura_ci(CiSlot *t, int n, u32 clave, u32 clave2, int *es_nuevo)
{
    int i, mejor = -1;

    for (i = 0; i < n; i++) {
        if (t[i].valido && t[i].key == clave && t[i].clave2 == clave2) {
            *es_nuevo = 0;
            return i;
        }
    }
    for (i = 0; i < n; i++) {
        if (!t[i].valido) {
            mejor = i;
            break;
        }
        if (t[i].pasada_usado != serie_pasada && (mejor < 0 || (s32) (t[i].ultimo_uso - t[mejor].ultimo_uso) < 0)) {
            mejor = i;
        }
    }
    if (mejor >= 0) {
        t[mejor].valido = 0;
        *es_nuevo = 1;
    }
    return mejor;
}

static int prepare_ci(const TileRdp *tile, int tlut_modo, int banderas, u32 decrementar_w, u32 decrementar_h, int limitar_s, int limitar_t,
                      TextureInfo *salida)
{
    u32 blanco = (banderas & BLANCO_RGB_TMEM) ? 0x00FFFFFFu : 0;
    u32 tw = ilog2_ceil(decrementar_w), th = ilog2_ceil(decrementar_h);
    u32 clave_idx, clave_idx_2, clave_pal, clave_pal_2;
    int envolver_s = !limitar_s, envolver_t = !limitar_t;
    int de_pendiente, nuevo_i, nuevo_c, ii, ci;

    if ((envolver_s && (1u << tw) != decrementar_w) || (envolver_t && (1u << th) != decrementar_h)) {
        return 0; /* REPEAT nativo: potencias de 2 */
    }
    clave_idx_2 = decrementar_w | (decrementar_h << 8) | ((u32) tile->line << 16);
    clave_idx = content_key(tile, 0, clave_idx_2 ^ 0x43490000u, decrementar_w, decrementar_h, 0, 0, &de_pendiente, 0);
    clave_pal_2 = (u32) tlut_modo | ((u32) tile->fmt << 4) | ((u32) tile->siz << 7) | ((u32) tile->palette << 9) | (blanco ? 0x2000u : 0);
    clave_pal = (tile->fmt == G_IM_FMT_CI) ? clave_paleta(tile, 0x434C5554u ^ clave_pal_2) : (0x49413400u ^ clave_pal_2);

    int is_4b = (tile->siz == G_IM_SIZ_4b);
    CiSlot *idx_pool = is_4b ? ci4_idx : ci_idx;
    CiSlot *clut_pool = is_4b ? ci4_clut : ci_clut;
    int idx_cap = is_4b ? CI4_IDX_SLOTS : RANURAS_IDX_CI;
    int clut_cap = is_4b ? CI4_CLUT_SLOTS : RANURAS_CLUT_CI;
    ii = ranura_ci(idx_pool, idx_cap, clave_idx, clave_idx_2, &nuevo_i);
    if (ii >= 0 && nuevo_i && de_pendiente) {
        apply_pending_loads();
        clave_idx = content_key(tile, 0, clave_idx_2 ^ 0x43490000u, decrementar_w, decrementar_h, 0, 0, &de_pendiente, 0);
        ii = ranura_ci(idx_pool, idx_cap, clave_idx, clave_idx_2, &nuevo_i);
    }
    if (ii < 0) {
        return 0;
    }
    ci = ranura_ci(clut_pool, clut_cap, clave_pal, clave_pal_2, &nuevo_c);
    if (ci < 0) {
        return 0;
    }
    if (!gs_upload_fits((nuevo_i ? (is_4b ? ((decrementar_w * decrementar_h) >> 1) : (decrementar_w * decrementar_h)) + 256 : 0) + (nuevo_c ? (is_4b ? 64 : 1024) + 256 : 0))) {
        if (nuevo_i) { idx_pool[ii].valido = 0; }
        if (nuevo_c) { clut_pool[ci].valido = 0; }
        return 0;
    }
    if (nuevo_i) {
        u32 y;

        apply_pending_loads();
        if (tile->siz == G_IM_SIZ_8b) {
            for (y = 0; y < decrementar_h; y++) {
                u32 palabra = (tile->tmem * 8 + y * tile->line * 8) >> 3;
                u64 *dst = (u64 *) &ci_buf[y * decrementar_w];
                u32 s;
                for (s = 0; s < decrementar_w; s += 8, palabra++) {
                    u64 v = tmem_64[palabra & (PALABRAS_TMEM - 1)];
                    dst[s / 8] = (y & 1) ? swap_u64_halves(v) : v;
                }
            }
            gs_upload_image(ci_tbp + ii * 16, 1, GS_PSM_T8, 0, 0, ci_buf, decrementar_w, decrementar_h, decrementar_w * decrementar_h);
        } else {
            for (y = 0; y < decrementar_h; y++) {
                u32 base = tile->tmem * 8 + y * tile->line * 8;
                u32 sw = (y & 1) ? 4 : 0;
                u8 *dst = &ci_buf[y * (decrementar_w >> 1)];
                u32 s;
                for (s = 0; s < (decrementar_w >> 1); s++) {
                    u8 n = s_tmem[((base + s) ^ sw) & 0xFFF];
                    dst[s] = (u8)((n >> 4) | (n << 4));
                }
            }
            gs_upload_image(ci_tbp + CI4_IDX_BASE + ii * 4, 1, GS_PSM_T4, 0, 0, ci_buf, decrementar_w, decrementar_h, (decrementar_w * decrementar_h) >> 1);
        }
        idx_pool[ii].key = clave_idx;
        idx_pool[ii].clave2 = clave_idx_2;
        idx_pool[ii].valido = 1;
        subidas_ci++;
        estadisticas_tmem.decodificaciones++; /* otra textura ocupa un hueco (interprete_f3dex.c: preparar_textura_2) */
    }
    if (nuevo_c) {
        u32 x;

        aplicar_cargas_que_tocan(256, 256);
        memset(ci_clut_buf, 0, sizeof(ci_clut_buf));
        for (x = 0; x < (tile->siz == G_IM_SIZ_4b ? 16u : 256u); x++) {
            u32 pos = (x & ~0x18u) | ((x & 0x08u) << 1) | ((x & 0x10u) >> 1);
            if (tile->fmt == G_IM_FMT_CI) {
                u32 idx = (tile->siz == G_IM_SIZ_4b) ? (tile->palette * 16u + x) : x;
                u32 e = tmem16((256 + idx) * 8);
                ci_clut_buf[pos] = ((tlut_modo == 3) ? from_ia16(e) : from_rgba16(e)) | blanco;
            } else if (tile->fmt == G_IM_FMT_I) {
                u32 v = (tile->siz == G_IM_SIZ_8b) ? x : ((x << 4) | x);
                ci_clut_buf[pos] = (v | (v << 8) | (v << 16) | (alpha_gs[v] << 24)) | blanco;
            } else if (tile->siz == G_IM_SIZ_8b) {
                u32 v = ((x >> 4) << 4) | (x >> 4);
                u32 a = ((x & 0xFu) << 4) | (x & 0xFu);
                ci_clut_buf[pos] = (v | (v << 8) | (v << 16) | (alpha_gs[a] << 24)) | blanco;
            } else {
                u32 v = ((x >> 1) * 255u) / 7u;
                u32 a = (x & 1u) ? 0x80u : 0x00u;
                ci_clut_buf[pos] = (v | (v << 8) | (v << 16) | (a << 24)) | blanco;
            }
        }
        if (is_4b) { gs_upload_image(ci_tbp + CI4_CLUT_BASE + ci, 1, GS_PSM_CT32, 0, 0, ci_clut_buf, 8, 2, 64); }
        else { gs_upload_image(ci_tbp + CI_CLUT_BASE + ci * 4, 1, GS_PSM_CT32, 0, 0, ci_clut_buf, 16, 16, 1024); }
        clut_pool[ci].key = clave_pal;
        clut_pool[ci].clave2 = clave_pal_2;
        clut_pool[ci].valido = 1;
        subidas_ci++;
        estadisticas_tmem.decodificaciones++;
    }
    if (!nuevo_i && !nuevo_c) {
        golpes_ci++;
    }
    reloj_ci++;
    idx_pool[ii].pasada_usado = clut_pool[ci].pasada_usado = serie_pasada;
    idx_pool[ii].ultimo_uso = clut_pool[ci].ultimo_uso = reloj_ci;

    salida->tex0 = is_4b ? GS_SETREG_TEX0(ci_tbp + CI4_IDX_BASE + ii * 4, 1, GS_PSM_T4, tw, th, 1, 0, ci_tbp + CI4_CLUT_BASE + ci, GS_PSM_CT32, 0, 0, 1) : GS_SETREG_TEX0(ci_tbp + ii * 16, 1, GS_PSM_T8, tw, th, 1, 0, ci_tbp + CI_CLUT_BASE + ci * 4, GS_PSM_CT32, 0, 0, 1);
    salida->clamp = GS_SETREG_CLAMP(envolver_s ? 0 : 2, envolver_t ? 0 : 2, 0, envolver_s ? 0 : decrementar_w - 1, 0, envolver_t ? 0 : decrementar_h - 1);
    salida->width = decrementar_w;
    salida->height = decrementar_h;
    salida->maceta_w = (float) (1u << tw);
    salida->maceta_h = (float) (1u << th);
    salida->maceta_w_inv = 1.0f / salida->maceta_w;
    salida->maceta_h_inv = 1.0f / salida->maceta_h;
    salida->origen_s = 0.0f;
    salida->origen_t = 0.0f;
    salida->envoltura_s = (u8) envolver_s;
    salida->envoltura_t = (u8) envolver_t;
    return 1;
}

static int prepare_bg_320x240(TextureInfo *salida) {
    const u16 *src;
    u32 h, i;
    if (bg320_tbp == 0 || s_timg.addr == NULL || s_timg.fmt != G_IM_FMT_RGBA || s_timg.siz != G_IM_SIZ_16b || s_timg.width != 320) return 0;
    src = (const u16 *) s_timg.addr;
    h = palabras_hash((const u32 *) src, (320 * 240) / 2, 0x320240u);
    if (h == 0) h = 1;
    if (h != bg320_hash) {
        u16 *dst16 = (u16 *) bg320_buf;
        for (i = 0; i < 320 * 240; i++) {
            u16 p = __builtin_bswap16(src[i]);
            dst16[i] = (u16)(((p & 0xF800u) >> 11) | ((p & 0x07C0u) >> 1) | ((p & 0x003Eu) << 9) | ((p & 1u) ? 0x8000u : 0u));
        }
        gs_upload_image(bg320_tbp, 5, GS_PSM_CT16S, 0, 0, bg320_buf, 320, 240, 320 * 240 * 2);
        bg320_hash = h;
    }
    salida->tex0 = GS_SETREG_TEX0(bg320_tbp, 5, GS_PSM_CT16S, 9, 8, 1, 0, 0, 0, 0, 0, 0);
    salida->clamp = GS_SETREG_CLAMP(2, 2, 0, 319, 0, 239);
    salida->width = 320; salida->height = 240;
    salida->maceta_w = 512.0f; salida->maceta_h = 256.0f;
    salida->maceta_w_inv = 1.0f / 512.0f; salida->maceta_h_inv = 1.0f / 256.0f;
    salida->origen_s = 0.0f; salida->origen_t = 0.0f;
    salida->envoltura_s = 0; salida->envoltura_t = 0;
    return 1;
}

static int prepare_logo_256x128(TextureInfo *salida) {
    const u32 *src;
    u32 h, i;
    if (logo256_tbp == 0 || s_timg.addr == NULL || s_timg.fmt != G_IM_FMT_RGBA || s_timg.siz != G_IM_SIZ_32b || s_timg.width != 256) return 0;
    src = (const u32 *) s_timg.addr;
    h = palabras_hash(src, 256 * 128, 0x256128u);
    if (h == 0) h = 1;
    if (h != logo256_hash) {
        for (i = 0; i < 256 * 128; i++) {
            u32 p = src[i];
            u32 a = alpha_gs[p & 0xFFu];
            bg320_buf[i] = ((p >> 24) & 0xFFu) | (((p >> 16) & 0xFFu) << 8) | (((p >> 8) & 0xFFu) << 16) | (a << 24);
        }
        gs_upload_image(logo256_tbp, 4, GS_PSM_CT32, 0, 0, bg320_buf, 256, 128, 256 * 128 * 4);
        logo256_hash = h;
    }
    salida->tex0 = GS_SETREG_TEX0(logo256_tbp, 4, GS_PSM_CT32, 8, 7, 1, 0, 0, 0, 0, 0, 0);
    salida->clamp = GS_SETREG_CLAMP(2, 2, 0, 255, 0, 127);
    salida->width = 256; salida->height = 128;
    salida->maceta_w = 256.0f; salida->maceta_h = 128.0f;
    salida->maceta_w_inv = 1.0f / 256.0f; salida->maceta_h_inv = 1.0f / 128.0f;
    salida->origen_s = 0.0f; salida->origen_t = 0.0f;
    salida->envoltura_s = 0; salida->envoltura_t = 0;
    return 1;
}

static int find_in_cache(u32 k0, u32 k1, CacheEntry **encontrado)
{
    u32 ranura = (k0 * 31 + k1) & (TAMANIO_CACHE - 1);
    u32 x;

    for (x = 0; x < 8; x++) {
        CacheEntry *e = &s_cache[(ranura + x) & (TAMANIO_CACHE - 1)];

        if (e->valido && e->key[0] == k0 && e->key[1] == k1) {
            estadisticas_tmem.golpes++;
            *encontrado = e;
            return 1;
        }
    }
    return 0;
}
