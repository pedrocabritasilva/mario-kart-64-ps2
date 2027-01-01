#include "graphics/ps2_ui.h"
// Cargar texturas menu

#ifdef AVOID_UB
#define TIPO_MTX Mtx
#else
typedef struct {
    u16 i[4][4];
    u16 f[4][4];
} mtx_u;

typedef union {
    mtx_u u;
    Mtx_t m;
    long long int force_structure_alignment;
} Mtx2;

typedef union {
    s16 s[2];
    s32 w;
} ElUnionPorQue;

#define TIPO_MTX Mtx2
#endif

void funcion_80095AE0(TIPO_MTX* parametro0, f32 parametro1, f32 parametro2, f32 parametro3, f32 parametro4) {
#ifdef AVOID_UB
    Mat4 orig_;
    orig_[0][0] = parametro3;
    orig_[0][1] = 0.0f;
    orig_[0][2] = 0.0f;
    orig_[0][3] = 0.0f;
    orig_[1][0] = 0.0f;
    orig_[1][1] = parametro4;
    orig_[1][2] = 0.0f;
    orig_[1][3] = 0.0f;
    orig_[2][0] = 0.0f;
    orig_[2][1] = 0.0f;
    orig_[2][2] = 1.0f;
    orig_[2][3] = 0.0f;
    orig_[3][0] = parametro1;
    orig_[3][1] = parametro2;
    orig_[3][2] = 0.0f;
    orig_[3][3] = 1.0f;
    guMtxF2L(orig_, parametro0);
#else
    ElUnionPorQue sp14;
    ElUnionPorQue sp10;
    ElUnionPorQue sp_c;
    ElUnionPorQue sp8;
    s32 i;

    for(i = 0; i < 16; i++) { parametro0->m[0][i] = 0; }

    sp14.w = parametro3 * 65536.0f;
    sp10.w = parametro4 * 65536.0f;
    sp_c.w = parametro1 * 65536.0f;
    sp8.w = parametro2 * 65536.0f;
    parametro0->u.i[0][0] = sp14.s[0];
    parametro0->u.i[1][1] = sp10.s[0];
    parametro0->u.i[2][2] = 1;
    parametro0->u.i[3][0] = sp_c.s[0];
    parametro0->u.i[3][1] = sp8.s[0];
    parametro0->u.i[3][3] = 1;
    parametro0->u.f[0][0] = sp14.s[1];
    parametro0->u.f[1][1] = sp10.s[1];
    parametro0->u.f[3][0] = sp_c.s[1];
    parametro0->u.f[3][1] = sp8.s[1];
#endif
}

#undef TIPO_MTX

/* Native PS2 GS 4-bit bitmap font glyph renderer (SpaghettiKart: render_font_glyph, Gouraud top->bottom gradient) */
Gfx* render_font_glyph(Gfx* dl, u8* glyph_tex, f32 x, f32 y, u32 width, u32 height, f32 scale_x, f32 scale_y) {
    extern s8 g_color_texto;
    static const u8 kBottomColors[4][3] = {
        { 0x10, 0x38, 0xFF }, /* 0: White -> Deep Blue (AZUL_TEXTO) */
        { 0x10, 0xE8, 0x20 }, /* 1: White -> Vivid Green (VERDE_TEXTO) */
        { 0xFF, 0x18, 0x18 }, /* 2: White -> Vivid Red (TEXTO_ROJO) */
        { 0xFF, 0xC8, 0x00 }, /* 3: White -> Rich Gold (AMARILLO_TEXTO) */
    };
    u8 bot_r, bot_g, bot_b;
    s32 dst_w = (s32) ((f32) width * scale_x + 0.5f);
    s32 dst_h = (s32) ((f32) height * scale_y + 0.5f);
    s32 dst_x = (s32) (x + 0.5f);
    s32 dst_y = (s32) (y + 0.5f) - dst_h;
    int idx;

    if (!glyph_tex || dst_w <= 0 || dst_h <= 0) return dl;
    if ((s32) g_color_texto < 4) {
        s32 color_idx = (g_color_texto >= 0) ? (s32) g_color_texto : 3;
        bot_r = kBottomColors[color_idx][0];
        bot_g = kBottomColors[color_idx][1];
        bot_b = kBottomColors[color_idx][2];
    } else {
        /* Single central smooth rainbow text interpolator (SpaghettiKart-style):
         * Smooth 16-step triangle wave across kBottomColors pairs (CICLO_1 = Blue<->Green, CICLO_2 = Red<->Gold)
         * so bitmap banners blend continuously rather than flickering between two discrete colors. */
        s32 base_pair = (g_color_texto == 5) ? 2 : 0;
        s32 phase = ((s32) temporizador_global >> 1) & 15;
        s32 blend = (phase <= 8) ? phase : (16 - phase);
        const u8 *c0 = kBottomColors[base_pair];
        const u8 *c1 = kBottomColors[base_pair + 1];
        bot_r = (u8) (c0[0] + (((s32) c1[0] - (s32) c0[0]) * blend) / 8);
        bot_g = (u8) (c0[1] + (((s32) c1[1] - (s32) c0[1]) * blend) / 8);
        bot_b = (u8) (c0[2] + (((s32) c1[2] - (s32) c0[2]) * blend) / 8);
    }

    idx = ps2_ui_sprite_gradient(glyph_tex, NULL, PS2_UI_FMT_I4, width, height,
                                 0, 0, (s32) width, (s32) height,
                                 dst_x, dst_y, dst_w, dst_h,
                                 0xFF, 0xFF, 0xFF, 0xFF,
                                 bot_r, bot_g, bot_b,
                                 1, PS2_UI_SPACE_CANVAS_4_3);
    if (idx >= 0) {
        dl->words.w0 = (0xE0u << 24);
        dl->words.w1 = (u32) idx;
        dl++;
    }
    return dl;
}

Gfx* funcion_80095BD0(Gfx* display_list_cabeza_2, u8* parametro1, f32 parametro2, f32 parametro3, u32 parametro4, u32 parametro5, f32 parametro6, f32 parametro7) {
    return render_font_glyph(display_list_cabeza_2, parametro1, parametro2, parametro3, parametro4, parametro5, parametro6, parametro7);
}

#ifdef TARGET_PS2
#include "graphics/gs_renderer.h"

static inline Gfx* emit_ps2_sprite_modulated(Gfx* dl, s8 fmt, const void* tex_addr, u32 tex_w, u32 tex_h,
                                             s32 uls, s32 ult, s32 lrs, s32 lrt,
                                             s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h,
                                             u8 r, u8 g, u8 b, u8 a, int modulate) {
    s32 src_h = lrt - ult;
    int is_fullscreen_bg = (dst_x <= 0 && dst_w >= 320 && dst_h >= 200);
    if (fmt == 0 && tex_w == 64 && tex_h == 64) fmt = (s8) PS2_UI_FMT_RGBA16_OPAQUE;
    Ps2UiSpace space = (is_fullscreen_bg && !smk64_menu_ws_centered) ? PS2_UI_SPACE_FULLBLEED : PS2_UI_SPACE_CANVAS_4_3;
    if (src_h > 64) {
        s32 step = 60, y0;
        for (y0 = ult; y0 < lrt; y0 += step) {
            s32 y1 = (y0 + step < lrt) ? (y0 + step) : lrt;
            s32 dy0 = dst_y + (s32) (((s64) (y0 - ult) * dst_h) / src_h);
            s32 dy1 = dst_y + (s32) (((s64) (y1 - ult) * dst_h) / src_h);
            int idx = ps2_ui_sprite(tex_addr, NULL, (Ps2UiFormat) (u8) fmt, tex_w, tex_h, uls, y0, lrs, y1, dst_x, dy0, dst_w, dy1 - dy0, r, g, b, a, modulate, space);
            if (idx >= 0) { dl->words.w0 = (0xE0u << 24); dl->words.w1 = (u32) idx; dl++; }
        }
        return dl;
    }
    {
        int idx = ps2_ui_sprite(tex_addr, NULL, (Ps2UiFormat) (u8) fmt, tex_w, tex_h, uls, ult, lrs, lrt, dst_x, dst_y, dst_w, dst_h, r, g, b, a, modulate, space);
        if (idx >= 0) { dl->words.w0 = (0xE0u << 24); dl->words.w1 = (u32) idx; dl++; }
    }
    return dl;
}

static inline Gfx* emit_ps2_sprite(Gfx* dl, s8 fmt, const void* tex_addr, u32 tex_w, u32 tex_h,
                                   s32 uls, s32 ult, s32 lrs, s32 lrt,
                                   s32 dst_x, s32 dst_y, s32 dst_w, s32 dst_h) {
    return emit_ps2_sprite_modulated(dl, fmt, tex_addr, tex_w, tex_h, uls, ult, lrs, lrt,
                                     dst_x, dst_y, dst_w, dst_h, 0xFF, 0xFF, 0xFF, 0xFF, 0);
}
#endif

Gfx* funcion_80095E10(Gfx* dl, s8 fmt, SIN_USO s32 dsdx, SIN_USO s32 dtdy,
                      s32 uls, s32 ult, s32 lrs, s32 lrt,
                      s32 x, s32 y, u8* tex_addr, u32 tex_w, u32 tex_h) {
    if (lrs <= uls || lrt <= ult || tex_w == 0 || tex_h == 0) return dl;
    return emit_ps2_sprite(dl, fmt, tex_addr, tex_w, tex_h, uls, ult, lrs, lrt,
                           x, y, lrs - uls, lrt - ult);
}

Gfx* funcion_800963F0(Gfx* dl, s8 fmt, SIN_USO s32 dsdx, SIN_USO s32 dtdy,
                      f32 scale_x, f32 scale_y, s32 uls, s32 ult, s32 lrs, s32 lrt,
                      s32 x, s32 y, u8* tex_addr, u32 tex_w, u32 tex_h) {
    if (lrs <= uls || lrt <= ult || tex_w == 0 || tex_h == 0) return dl;
    return emit_ps2_sprite(dl, fmt, tex_addr, tex_w, tex_h, uls, ult, lrs, lrt,
                           x, y, (s32) ((lrs - uls) * scale_x), (s32) ((lrt - ult) * scale_y));
}

extern u8 dato_0B002A00[];
#define TEXTURA_NOISE dato_0B002A00

Gfx* funcion_80096CD8(Gfx* display_list_cabeza_2, s32 x_pos, s32 y_pos, u32 ancho, u32 altura) {
    u32 x;
    u32 y;
    SIN_USO s32 relleno;
    u32 rect_xoffset;
    u32 rect_yoffset;
    s32 ancho_tile = 1;
    s32 altura_tile;
    s32 mascaras = 0;
    s32 maskt = 0;
    s32 rnd;

    while ((u32) ancho_tile < ancho) {
        ancho_tile *= 2;
    }

    altura_tile = 1024 / ancho_tile;
    while ((u32) (altura_tile / 2) > altura) {
        altura_tile /= 2;
    }

    rnd = ancho_tile;
    while (rnd > 1) {
        rnd /= 2;
        mascaras += 1;
    }
    rnd = altura_tile;
    while (rnd > 1) {
        rnd /= 2;
        maskt += 1;
    }

    if (x_pos < 0) {
        ancho -= x_pos;
        x_pos = 0;
    } else if ((x_pos + ancho) > ANCHO_PANTALLA) {
        ancho = ANCHO_PANTALLA - x_pos;
    }
    if (y_pos < 0) {
        altura -= y_pos;
        y_pos = 0;
    } else if ((y_pos + altura) > ALTURA_PANTALLA) {
        altura = ALTURA_PANTALLA - y_pos;
    }

    if (ancho == 0) {
        return display_list_cabeza_2;
    }
    if (altura == 0) {
        return display_list_cabeza_2;
    }

    rnd = int_aleatorio(100);
    display_list_cabeza_2 = dibujar_caja(display_list_cabeza_2, x_pos, y_pos, x_pos + ancho, y_pos + altura, 0, 0, 0, rnd);
    rnd += 150;

    gDPPipeSync(display_list_cabeza_2++);
    gDPSetRenderMode(display_list_cabeza_2++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetPrimColor(display_list_cabeza_2++, 0, 0, rnd, rnd, rnd, rnd);
    gDPSetCombineMode(display_list_cabeza_2++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);

    for (y = y_pos; y < (y_pos + altura); y += altura_tile) {
        if ((y + altura_tile) > (y_pos + altura)) {
            rect_yoffset = y_pos + altura - y;
            if (rect_yoffset == 0) {
                break;
            }
        } else {
            rect_yoffset = altura_tile;
        }
        for (x = x_pos; x < x_pos + ancho; x += ancho_tile) {
            if (x + ancho_tile > x_pos + ancho) {
                rect_xoffset = x_pos + ancho - x;
                if (rect_xoffset == 0) {
                    break;
                }
            } else
                rect_xoffset = ancho_tile;

            gDPLoadTextureTile(display_list_cabeza_2++, (TEXTURA_NOISE + int_aleatorio(128) * 2), G_IM_FMT_IA, G_IM_SIZ_16b, ancho,
                               altura, x, y, x + rect_xoffset, y + rect_yoffset, 0, G_TX_WRAP, G_TX_WRAP, mascaras, maskt,
                               G_TX_NOLOD, G_TX_NOLOD);
            gSPTextureRectangle(display_list_cabeza_2++, x << 2, y << 2, (x + rect_xoffset) << 2, (y + rect_yoffset) << 2,
                                G_TX_RENDERTILE, (x * 32) & 0xFFFF, (y * 32) & 0xFFFF, 1024, 1024);
        }
    }

    return display_list_cabeza_2;
}

Gfx* funcion_80097274(Gfx* display_list_cabeza_2, s8 parametro1, s32 parametro2, s32 parametro3, s32 parametro4, s32 parametro5, s32 parametro6, s32 parametro7, s32 parametro8,
                   s32 parametro9, SIN_USO u16* parametro_a, u32 parametro_b, u32 parametro_c, SIN_USO s32 parametro_d) {
    u32 variable_a1_2 = parametro4;
    u32 variable_s3 = parametro5;
    s32 sp7_c;
    u32 variable_s2;
    u32 variable_s4;
    s32 variable_t0 = 1;
    s32 temporal_lo;
    s32 sp68 = 0;
    s32 sp64 = 0;
    s32 variable_v0_2;
    gDPPipeSync(display_list_cabeza_2++);
    gDPSetCycleType(display_list_cabeza_2++, G_CYC_2CYCLE);
    gDPSetTextureLOD(display_list_cabeza_2++, G_TL_TILE);
    gDPSetPrimColor(display_list_cabeza_2++, 0, 0, 0, 0, 0, temporizador_global % 256);
    gDPSetCombineLERP(display_list_cabeza_2++, TEXEL1, TEXEL0, PRIMITIVE_ALPHA, TEXEL0, TEXEL1, TEXEL0, PRIMITIVE, TEXEL0, 0,
                      0, 0, COMBINED, 0, 0, 0, COMBINED);
    while ((u32) variable_t0 < parametro_b) {
        variable_t0 *= 2;
    }
    temporal_lo = 0x400 / variable_t0;
    while ((u32) (temporal_lo / 2) > parametro_c) {
        temporal_lo /= 2;
    }
    variable_v0_2 = variable_t0;
    while (variable_v0_2 > 1) {
        variable_v0_2 /= 2;
        sp68 += 1;
    }
    variable_v0_2 = temporal_lo;
    while (variable_v0_2 > 1) {
        variable_v0_2 /= 2;
        sp64 += 1;
    }
    if (parametro8 < 0) {
        parametro4 -= parametro8;
        parametro8 = 0;
    } else if (((parametro6 - parametro4) + parametro8) > 320) {
        parametro6 = (parametro4 - parametro8) + 320;
    }
    if (parametro9 < 0) {
        parametro5 -= parametro9;
        parametro9 = 0;
    } else if (((parametro7 - parametro5) + parametro9) > 240) {
        parametro7 = (parametro5 - parametro9) + 240;
    }
    if (parametro6 < parametro4) {
        return display_list_cabeza_2;
    }
    if (parametro7 < parametro5) {
        return display_list_cabeza_2;
    }
    sp7_c = parametro8;
    for (variable_s3 = parametro5; variable_s3 < (u32) parametro7; variable_s3 += temporal_lo) {
        if ((u32) parametro7 < temporal_lo + variable_s3) {
            variable_s4 = parametro7 - variable_s3;
            if (!variable_s4) {
                break;
            }
        } else {
            variable_s4 = temporal_lo;
        }
        for (variable_a1_2 = parametro4; variable_a1_2 < (u32) parametro6; variable_a1_2 += variable_t0) {
            if ((u32) parametro6 < variable_t0 + variable_a1_2) {
                variable_s2 = parametro6 - variable_a1_2;
                if (!variable_s2) {
                    break;
                }
            } else {
                variable_s2 = variable_t0;
            }
            gDPLoadMultiTile(display_list_cabeza_2++, parametro_a, 0, G_TX_RENDERTILE, parametro1, G_IM_SIZ_16b, parametro_b, parametro_c, variable_a1_2,
                             variable_s3, variable_a1_2 + variable_s2, variable_s3 + variable_s4, 0, G_TX_WRAP, G_TX_WRAP, sp68, sp64,
                             G_TX_NOLOD, G_TX_NOLOD);
            gDPLoadMultiTile(display_list_cabeza_2++, TEXTURA_NOISE + int_aleatorio(128) * 2, 256, G_TX_RENDERTILE + 1, parametro1,
                             G_IM_SIZ_16b, parametro_b, parametro_c, variable_a1_2, variable_s3, variable_a1_2 + variable_s2, variable_s3 + variable_s4, 0,
                             G_TX_WRAP, G_TX_WRAP, sp68, sp64, G_TX_NOLOD, G_TX_NOLOD);
            gSPTextureRectangle(display_list_cabeza_2++, parametro8 * 4, parametro9 * 4, (parametro8 + variable_s2) * 4, (parametro9 + variable_s4) * 4, 0,
                                (variable_a1_2 * 32) & 0xFFFF, (variable_s3 * 32) & 0xFFFF, parametro2, parametro3);
            parametro8 += variable_t0;
        }
        parametro8 = sp7_c;
        parametro9 += temporal_lo;
    }
    gDPPipeSync(display_list_cabeza_2++);
    gDPSetCycleType(display_list_cabeza_2++, G_CYC_1CYCLE);
    return display_list_cabeza_2;
}

Gfx* funcion_80097A14(Gfx* display_list_cabeza_2, s8 parametro1, s32 parametro2, s32 parametro3, s32 parametro4, s32 parametro5, s32 parametro6, s32 parametro7, u8* parametro8,
                   u32 parametro9, u32 parametro_a) {
    /* Route full-screen menu backgrounds through emit_ps2_sprite instead of 32x32
     * N64 TMEM tiles (funcion_80095E10) so select-screen backgrounds never thrash
     * the GS VRAM atlas or flicker. */
    if (parametro4 <= parametro2 || parametro5 <= parametro3) {
        return display_list_cabeza_2;
    }
    return emit_ps2_sprite(display_list_cabeza_2, parametro1, parametro8, parametro9, parametro_a,
                           parametro2, parametro3, parametro4, parametro5,
                           parametro6, parametro7, parametro4 - parametro2, parametro5 - parametro3);
}

Gfx* funcion_80097AE4(Gfx* dl, s8 fmt, s32 x, s32 y, u8* tex_addr, s32 ancho) {
    s32 draw_w = 64 - ancho * 2;
    if (ancho >= 32 || draw_w <= 0) return dl;
    return emit_ps2_sprite(dl, fmt, tex_addr, 64, 64, 0, 0, 64, 64, x + ancho, y, draw_w, 64);
}

Gfx* funcion_80097E58(Gfx* dl, s8 fmt, SIN_USO u32 p2, u32 ult, SIN_USO u32 p4, u32 lrt,
                      s32 x, s32 y, u8* tex_addr, u32 tex_w, u32 tex_h, s32 ancho) {
    s32 half = (s32) (tex_w / 2);
    s32 draw_w = (s32) tex_w - (half * ancho / 16);
    if (ancho >= 32 || draw_w <= 0 || lrt <= ult) return dl;
    return emit_ps2_sprite(dl, fmt, tex_addr, tex_w, tex_h, 0, (s32) ult, (s32) tex_w, (s32) lrt,
                           x + ((s32) tex_w - draw_w) / 2, y, draw_w, (s32) (lrt - ult));
}

Gfx* funcion_80098558(Gfx* dl, u32 uls, u32 ult, u32 lrs, u32 lrt,
                      u32 x, u32 y, SIN_USO s32 unused_h, s32 tex_w) {
    if (lrs <= uls || lrt <= ult || tex_w <= 0) return dl;
    return emit_ps2_sprite(dl, 0, buffer_textura_menu, (u32) tex_w, lrt,
                           (s32) uls, (s32) ult, (s32) lrs, (s32) lrt,
                           (s32) x, (s32) y, (s32) (lrs - uls), (s32) (lrt - ult));
}

/* Native PS2 GS sub-rect sprite renderer (SpaghettiKart: render_menu_texture_cropped, zero F3DEX/TMEM) */
Gfx* render_menu_texture_cropped(Gfx* dl, u32 uls, u32 ult, u32 lrs, u32 lrt,
                                 s32 dst_x, s32 dst_y, u8* texture, u32 tex_w, s32 tex_h) {
    s32 src_w = (s32) (lrs - uls);
    s32 src_h = (s32) (lrt - ult);
    if (!texture || src_w <= 0 || src_h <= 0 || tex_h <= 0) return dl;
    /* Menu sub-rect textures (e.g. Map Select course previews) use opaque RGBA16 (G_RM_OPA_SURF -> fmt 4) */
    return emit_ps2_sprite(dl, (s8) PS2_UI_FMT_RGBA16_OPAQUE, texture, tex_w, (u32) tex_h,
                           (s32) uls, (s32) ult, (s32) lrs, (s32) lrt,
                           dst_x, dst_y, src_w, src_h);
}

Gfx* funcion_800987D0(Gfx* display_list_cabeza_2, u32 uls, u32 ult, u32 lrs, u32 lrt,
                      s32 pos_x, s32 pos_y, u8* textura, u32 ancho, s32 alto) {
    return render_menu_texture_cropped(display_list_cabeza_2, uls, ult, lrs, lrt,
                                       pos_x, pos_y, textura, ancho, alto);
}

Gfx* draw_filled_box(Gfx* dl, s32 ulx, s32 uly, s32 lrx, s32 lry, s32 red, s32 green, s32 blue, s32 alpha) {
    u8 r8, g8, b8, a8;
    if (lrx < ulx) {
        intercambiar_valores(&ulx, &lrx);
    }
    if (lry < uly) {
        intercambiar_valores(&uly, &lry);
    }
    if ((ulx >= 0x140) || (uly >= 0xF0)) {
        return dl;
    }
    if (ulx < 0) ulx = 0;
    if (uly < 0) uly = 0;
    if ((lrx < 0) || (lry < 0)) {
        return dl;
    }
    if (lrx >= 0x140) lrx = 0x13F;
    if (lry >= 0xF0) lry = 0xEF;

    /* Match N64 GPACK_RGBA5551(r, g, b, a): 8-bit channels shift right by 3 into 5-bit components */
    r8 = (u8) (((u32) ((red >> 3) & 0x1F) * 255u) / 31u);
    g8 = (u8) (((u32) ((green >> 3) & 0x1F) * 255u) / 31u);
    b8 = (u8) (((u32) ((blue >> 3) & 0x1F) * 255u) / 31u);
    a8 = alpha ? 0xFF : 0x00;

    if (a8 > 0) {
        if (ulx <= 0 && lrx >= 319) { lrx = 320; if (lry >= 239) lry = 240; }
        Ps2UiSpace space = (ulx <= 0 && lrx >= 320) ? PS2_UI_SPACE_FULLBLEED : PS2_UI_SPACE_CANVAS_4_3;
        int idx = ps2_ui_rect(ulx, uly, (lrx - ulx) + 1, (lry - uly) + 1, r8, g8, b8, a8, space);
        if (idx >= 0) {
            dl->words.w0 = (0xE0u << 24);
            dl->words.w1 = (u32) idx;
            dl++;
        }
    }
    return dl;
}

Gfx* dibujar_relleno_caja(Gfx* dl, s32 ulx, s32 uly, s32 lrx, s32 lry, s32 rojo, s32 verde, s32 azul, s32 alpha) {
    return draw_filled_box(dl, ulx, uly, lrx, lry, rojo, verde, azul, alpha);
}

/* Native PS2 GS alpha-blended RGBA8888 box (SpaghettiKart: draw_translucent_box, zero F3DEX/TMEM) */
Gfx* draw_translucent_box(Gfx* dl, s32 ulx, s32 uly, s32 lrx, s32 lry, u32 red, u32 green, u32 blue, u32 alpha) {
    red &= 0xFF;
    green &= 0xFF;
    blue &= 0xFF;
    alpha &= 0xFF;
    if (lrx < ulx) {
        intercambiar_valores(&ulx, &lrx);
    }
    if (lry < uly) {
        intercambiar_valores(&uly, &lry);
    }
    if ((ulx >= 0x140) || (uly >= 0xF0)) {
        return dl;
    }
    if (ulx < 0) ulx = 0;
    if (uly < 0) uly = 0;
    if ((lrx < 0) || (lry < 0)) {
        return dl;
    }
    if (lrx >= 0x141) lrx = 0x140;
    if (lry >= 0xF1) lry = 0xF0;

    if (lrx > ulx && lry > uly && alpha > 0) {
        if (ulx <= 0 && lrx >= 319) { lrx = 320; if (lry >= 239) lry = 240; }
        Ps2UiSpace space = (ulx <= 0 && lrx >= 320) ? PS2_UI_SPACE_FULLBLEED : PS2_UI_SPACE_CANVAS_4_3;
        int idx = ps2_ui_rect(ulx, uly, lrx - ulx, lry - uly, (u8) red, (u8) green, (u8) blue, (u8) alpha, space);
        if (idx >= 0) {
            dl->words.w0 = (0xE0u << 24);
            dl->words.w1 = (u32) idx;
            dl++;
        }
    }
    return dl;
}

Gfx* dibujar_caja(Gfx* dl, s32 ulx, s32 uly, s32 lrx, s32 lry, u32 rojo, u32 verde, u32 azul, u32 alpha) {
    return draw_translucent_box(dl, ulx, uly, lrx, lry, rojo, verde, azul, alpha);
}

/* Native PS2 GS solid black box helper (Spaghet: draw_black_box) */
Gfx* draw_black_box(Gfx* dl, s32 ulx, s32 uly, s32 lrx, s32 lry) {
    return draw_filled_box(dl, ulx, uly, lrx, lry, 0, 0, 0, 1);
}

Gfx* funcion_80098FC8(Gfx* dl, s32 ulx, s32 uly, s32 lrx, s32 lry) {
    return draw_black_box(dl, ulx, uly, lrx, lry);
}

void load_menu_raw_segment(u64* datos, size_t nbytes, void* vaddr) {
    OSIoMesg mb;
    OSMesg mens;

    osInvalDCache(vaddr, nbytes);
    osPiStartDma(&mb, OS_MESG_PRI_NORMAL, OS_READ, (uintptr_t) &_textures_0aSegmentRomStart[SEGMENT_OFFSET(datos)],
                 vaddr, nbytes, &cola_msj_dma);
    osRecvMesg(&cola_msj_dma, &mens, OS_MESG_BLOCK);
}

/* Load pre-baked RAW0 menu texture directly from ROM into RAM (MIO0/TKMK00 purged at build time) */
/* Single-pass ROM read for pre-baked RAW0 menu textures (eliminates double microSD seek/read) */
void cargar_textura_menu_directa(u64* datos, size_t size_hint, void* dst) {
    extern int ps2_rom_read_to(uintptr_t dev_addr, void *dst, u32 size);
    uintptr_t rom_addr = (uintptr_t) &_textures_0aSegmentRomStart[SEGMENT_OFFSET(datos)];
    u8 *out = (u8 *) dst;
    u32 read_len = (u32) size_hint + 16u;

    ps2_rom_read_to(rom_addr, out, read_len);
    if (out[0] == 'R' && out[1] == 'A' && out[2] == 'W' && out[3] == '0') {
        u32 raw_len = ((u32) out[4] << 24) | ((u32) out[5] << 16) | ((u32) out[6] << 8) | out[7];
        if (raw_len > (u32) size_hint) {
            ps2_rom_read_to(rom_addr + 16u, out, raw_len);
        } else {
            __builtin_memmove(out, out + 16u, raw_len);
        }
    }
}

void borrar_texturas_menu(void) {
    menu_textura_buffer_indice = 0;
    entradas_textura_menu = 0;
}

void* segmentado_a_duplicado_virtual(const void* direccion) {
    size_t segmento = (uintptr_t) direccion >> 24;
    size_t desplazamiento = (uintptr_t) direccion & 0x00FFFFFF;

    return (void*) FISICO_A_VIRTUAL(tabla_segmento[segmento] + desplazamiento);
}

void* segmentado_a_duplicado_virtual_2(const void* direccion) {
    size_t segmento = (uintptr_t) direccion >> 24;
    size_t desplazamiento = (uintptr_t) direccion & 0x00FFFFFF;

    return (void*) FISICO_A_VIRTUAL(tabla_segmento[segmento] + desplazamiento);
}

#if defined(TARGET_PS2) && defined(SMK64_DEV)
s32 menu_texturas_salteado;
#endif
#ifdef AVOID_UB
static u32 menu_textura_buffer_tamanio;

static void fijar_buffer_textura_menu(u16* buffer, u32 size) {
    buffer_textura_menu = buffer;
    menu_textura_buffer_tamanio = size;
#ifdef TARGET_PS2
    { extern void gs_tex_register_static(const void*, u32, int); gs_tex_register_static((void*) buffer, size, 0); }
#endif
}

static s32 cabe_textura_menu(TexturaMenu* direccion_tex) {
    u32 end = (menu_textura_buffer_indice + direccion_tex->width * direccion_tex->height) * sizeof(u16);

    if ((entradas_textura_menu < TEXTURA_MAX_MAPA) && ((menu_textura_buffer_tamanio == 0) || (end <= menu_textura_buffer_tamanio))) {
        return true;
    }
#if defined(TARGET_PS2) && defined(SMK64_DEV)
    menu_texturas_salteado++;
    {
        void registrar(const char* fmt, ...);
        registrar("MENU: textura %p %ux%u no cabe: entradas %d/%d, buffer %u/%u bytes (desde %p)", direccion_tex->textura_datos,
                direccion_tex->width, direccion_tex->height, (int) entradas_textura_menu, TEXTURA_MAX_MAPA, (unsigned) end,
                (unsigned) menu_textura_buffer_tamanio, __builtin_return_address(0));
    }
#endif
    return false;
}
#endif

void cargar_img_menu(TexturaMenu* direccion) {
    u16 size;
    s32 i;
    s32 img_cargado;
    TexturaMenu* direccion_tex;
    TexturaMapa* mapa_tex = &mapa_textura_menu[0];

    direccion_tex = segmentado_a_duplicado_virtual(direccion);
    while (direccion_tex->textura_datos != NULL) {
        img_cargado = false;
        for (i = 0; i < entradas_textura_menu; i++) {
            if (direccion_tex->textura_datos == (mapa_tex + i)->textura_datos) {
                img_cargado = true;
                break;
            }
        }
#if defined(TARGET_PS2) && defined(SMK64_DEV_TRACE)
        {
            void registrar(const char* fmt, ...);
            registrar("load_menu_img %p -> %p (desde %p): tipo %d datos %p %ux%u tam %u", direccion, direccion_tex, __builtin_return_address(0), direccion_tex->type,
                    direccion_tex->textura_datos, direccion_tex->width, direccion_tex->height, direccion_tex->size);
        }
#endif

        if (img_cargado == false) {
#ifdef AVOID_UB
            if (!cabe_textura_menu(direccion_tex)) {
                direccion_tex++;
                continue;
            }
#endif
            if (direccion_tex->type == 3) {
                if (direccion_tex->size != 0) {
                    size = direccion_tex->size;
                } else {
                    size = 0x1000;
                }
                if (size % 8) {
                    size = ((size / 8) * 8) + 8;
                }
                cargar_textura_menu_directa(direccion_tex->textura_datos, size, &buffer_textura_menu[menu_textura_buffer_indice]);
            } else {
                load_menu_raw_segment(direccion_tex->textura_datos, (direccion_tex->height * direccion_tex->width) * 2,
                                      &buffer_textura_menu[menu_textura_buffer_indice]);
            }
            mapa_tex[entradas_textura_menu].textura_datos = direccion_tex->textura_datos;
            mapa_tex[entradas_textura_menu].offset = menu_textura_buffer_indice;
            menu_textura_buffer_indice += direccion_tex->height * direccion_tex->width;
            menu_textura_buffer_indice = ((menu_textura_buffer_indice / 8) * 8) + 8;
            entradas_textura_menu += 1;
        }
        direccion_tex++;
    }
}

void funcion_80099394(TexturaMenu* direccion) {
    s32 i;
    s32 img_cargado;
    TexturaMenu* direccion_tex;
    TexturaMapa* mapa_tex = &mapa_textura_menu[0];

    direccion_tex = segmentado_a_duplicado_virtual(direccion);
    while (direccion_tex->textura_datos != NULL) {
        img_cargado = false;
        for (i = 0; i < entradas_textura_menu; i++) {
            if (direccion_tex->textura_datos == (mapa_tex + i)->textura_datos) {
                img_cargado = true;
                break;
            }
        }

        if (img_cargado == false) {
#ifdef AVOID_UB
            if (!cabe_textura_menu(direccion_tex)) {
                direccion_tex++;
                continue;
            }
#endif
            if (direccion_tex->type == 5) {
                load_menu_raw_segment(direccion_tex->textura_datos, (u32) (((s32) (direccion_tex->height * direccion_tex->width)) / 2),
                                      &buffer_textura_menu[menu_textura_buffer_indice]);
            }
            mapa_tex[entradas_textura_menu].textura_datos = direccion_tex->textura_datos;
            mapa_tex[entradas_textura_menu].offset = menu_textura_buffer_indice;
            menu_textura_buffer_indice += direccion_tex->height * direccion_tex->width;
            menu_textura_buffer_indice = ((menu_textura_buffer_indice / 8) * 8) + 8;
            entradas_textura_menu += 1;
        }
        direccion_tex++;
    }
}
