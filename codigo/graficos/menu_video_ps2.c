#include <stdio.h>
#include <string.h>
#include <libpad.h>
#include <gsKit.h>
#include "graficos/sintetizador_gs.h"
#include "graficos/interprete_f3dex.h"
#include "graficos/menu_video_ps2.h"
#include "depuracion/texto_pantalla.h"
#include "depuracion/medidor_rendimiento.h"
#include "depuracion/medidor_rendimiento.h"

int smk64_widescreen = 1;
int smk64_menu_ws_centered = 0;
enum { ITEM_240P = 0, ITEM_480I, ITEM_480P, ITEM_720P, ITEM_1080I, ITEM_WIDESCREEN, ITEM_MENU_WS, ITEM_60FPS, ITEM_FPS_HUD, ITEM_DEBUG_METER, ITEM_COUNT };
static int menu_open = 0, cursor = ITEM_1080I, hold_frames = 0, hold_locked = 0, reset_frames = 0, repeat_timer = 0, tex_initialized = 0, text_dirty = 1;
static int confirm_timer = 0, prev_video_mode = -1, last_shown_sec = -1, muted_by_menu = 0;
extern s32 estado_juego, seleccion_menu;
extern s16 juego_en_pausa;
extern void funcion_800C9F90(u8);
extern void funcion_8028DF00(void);
extern void funcion_8028FBD4(void);
static u32 prev_buttons = 0;
static TexturaTexto menu_tex;
#define OPEN_HOLD_FRAMES 30
#define CONFIRM_FRAMES (8 * 60)
#define RESET_COMBO (PAD_L1 | PAD_L2 | PAD_R1 | PAD_R2 | PAD_START | PAD_SELECT)

int ps2_video_menu_is_open(void) { return menu_open; }
void ps2_video_menu_invalidate_texture(void) { tex_initialized = 0; text_dirty = 1; }

static void close_video_menu(void) {
    menu_open = 0;
    if (muted_by_menu) { if (juego_en_pausa == 0) funcion_800C9F90(0); muted_by_menu = 0; }
}
void ps2_video_menu_open(void) {
    int mode = gs_get_video_mode();
    if (mode >= 0 && mode < GS_NUM_VIDEO_MODES) cursor = mode;
    if (estado_juego == 4) { funcion_8028DF00(); if (!muted_by_menu) { funcion_800C9F90(1); muted_by_menu = 1; } }
    menu_open = 1; text_dirty = 1; repeat_timer = 0;
}
void ps2_video_menu_input(u32 raw_buttons) {
    u32 newly_pressed = raw_buttons & ~prev_buttons;
    int combo_held = ((raw_buttons & (PAD_CROSS | PAD_TRIANGLE)) == (PAD_CROSS | PAD_TRIANGLE)) || ((raw_buttons & PAD_SELECT) != 0);
    if ((raw_buttons & RESET_COMBO) == RESET_COMBO) {
        if (++reset_frames >= OPEN_HOLD_FRAMES) {
            reset_frames = 0; close_video_menu(); confirm_timer = 0;
            if (estado_juego == 4) { juego_en_pausa = 0; funcion_8028FBD4(); seleccion_menu = 0; }
            else { extern u16 reinicio_suave_was; extern s32 siguiente_estado_juego; reinicio_suave_was = 1; siguiente_estado_juego = 0; }
        }
        prev_buttons = raw_buttons; return;
    } else reset_frames = 0;
    if (!menu_open) {
        if (combo_held) {
            if (!hold_locked && ++hold_frames >= OPEN_HOLD_FRAMES) { hold_locked = 1; hold_frames = 0; ps2_video_menu_open(); }
        } else { hold_frames = 0; hold_locked = 0; }
        prev_buttons = raw_buttons; return;
    }
    if (hold_locked) { if (!combo_held) hold_locked = 0; prev_buttons = raw_buttons; return; }
    if (confirm_timer > 0) {
        int sec = (confirm_timer + 59) / 60;
        if (sec != last_shown_sec) { last_shown_sec = sec; text_dirty = 1; }
        if (newly_pressed & PAD_CROSS) { confirm_timer = 0; prev_video_mode = -1; text_dirty = 1; }
        else if (--confirm_timer <= 0 || (newly_pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_START))) {
            confirm_timer = 0;
            if (prev_video_mode >= 0) { gs_request_video_mode(prev_video_mode); prev_video_mode = -1; }
            text_dirty = 1;
        }
        prev_buttons = raw_buttons; return;
    }
    if (raw_buttons & (PAD_UP | PAD_DOWN)) {
        if (newly_pressed & (PAD_UP | PAD_DOWN)) repeat_timer = 18;
        else if (--repeat_timer <= 0) { repeat_timer = 6; newly_pressed |= (raw_buttons & (PAD_UP | PAD_DOWN)); }
    } else repeat_timer = 0;
    if (newly_pressed & PAD_UP) { cursor = (cursor + ITEM_COUNT - 1) % ITEM_COUNT; text_dirty = 1; }
    if (newly_pressed & PAD_DOWN) { cursor = (cursor + 1) % ITEM_COUNT; text_dirty = 1; }
    if (newly_pressed & PAD_CROSS) {
        if (cursor >= ITEM_240P && cursor <= ITEM_1080I) {
            int cur = gs_get_video_mode();
            if (cursor != cur) { prev_video_mode = cur; confirm_timer = CONFIRM_FRAMES; last_shown_sec = 8; gs_request_video_mode(cursor); text_dirty = 1; }
        } else if (cursor == ITEM_WIDESCREEN) { smk64_widescreen = !smk64_widescreen; text_dirty = 1; }
        else if (cursor == ITEM_MENU_WS) { smk64_menu_ws_centered = !smk64_menu_ws_centered; text_dirty = 1; }
        else if (cursor == ITEM_60FPS) { alternar_interp_gfx_ps2(); text_dirty = 1; }
        else if (cursor == ITEM_FPS_HUD) { ps2_meter_set_mode(ps2_meter_get_mode() == 1 ? 0 : 1); text_dirty = 1; }
        else if (cursor == ITEM_DEBUG_METER) { ps2_meter_set_mode(ps2_meter_get_mode() == 2 ? 0 : 2); text_dirty = 1; }
        else if (cursor == ITEM_FPS_HUD) { ps2_meter_set_mode(ps2_meter_get_mode() == 1 ? 0 : 1); text_dirty = 1; }
        else if (cursor == ITEM_DEBUG_METER) { ps2_meter_set_mode(ps2_meter_get_mode() == 2 ? 0 : 2); text_dirty = 1; }
    }
    if (newly_pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_START)) close_video_menu();
    prev_buttons = raw_buttons;
}
static void refresh_menu_text(void) {
    static const char *names[GS_NUM_VIDEO_MODES] = { "240P (320X224)", "480I (704X452)", "480P (704X452)", "720P (1280X720)", "1080I (1920X1080)" };
    int active = gs_get_video_mode(), interp = ps2_gfx_interp_activado(), i; char line[TEXTO_COLUMNAS + 1];
    if (!tex_initialized) { memset(&menu_tex, 0, sizeof(menu_tex)); menu_tex.vram = gs_vram_video_menu(); tex_initialized = 1; }
    texto_limpiar(&menu_tex);
    texto_escribir_linea(&menu_tex, 0, "  MARIO KART 64 - VIDEO OPTIONS", TEXTO_AMARILLO);
    texto_escribir_linea(&menu_tex, 1, "  -----------------------------", TEXTO_BLANCO);
    if (confirm_timer > 0) {
        int sec = (confirm_timer + 59) / 60;
        texto_escribir_linea(&menu_tex, 3, "  KEEP THESE VIDEO SETTINGS?", TEXTO_AMARILLO);
        snprintf(line, sizeof(line), "  REVERTING IN %d SECONDS...", sec);
        texto_escribir_linea(&menu_tex, 5, line, TEXTO_ROJO);
        texto_escribir_linea(&menu_tex, 8, "  [X] KEEP      [O] REVERT NOW", TEXTO_VERDE);
        text_dirty = 0; return;
    }
    for (i = 0; i < GS_NUM_VIDEO_MODES; i++) {
        u32 col = (cursor == i) ? TEXTO_AMARILLO : ((active == i) ? TEXTO_VERDE : TEXTO_BLANCO);
        snprintf(line, sizeof(line), " %s %s%s", (cursor == i) ? ">" : " ", names[i], (active == i) ? " [ACTIVE]" : "");
        texto_escribir_linea(&menu_tex, 2 + i, line, col);
    }
    snprintf(line, sizeof(line), " %s WIDESCREEN: %s", (cursor == ITEM_WIDESCREEN) ? ">" : " ", smk64_widescreen ? "ON (16:9)" : "OFF (4:3)");
    texto_escribir_linea(&menu_tex, 7, line, (cursor == ITEM_WIDESCREEN) ? TEXTO_AMARILLO : (smk64_widescreen ? TEXTO_VERDE : TEXTO_BLANCO));
    snprintf(line, sizeof(line), " %s MENU WS:    %s", (cursor == ITEM_MENU_WS) ? ">" : " ", smk64_menu_ws_centered ? "CENTERED" : "FULL");
    texto_escribir_linea(&menu_tex, 8, line, (cursor == ITEM_MENU_WS) ? TEXTO_AMARILLO : TEXTO_BLANCO);
    snprintf(line, sizeof(line), " %s 60 FPS:     %s", (cursor == ITEM_60FPS) ? ">" : " ", interp ? "ON" : "OFF");
    texto_escribir_linea(&menu_tex, 9, line, (cursor == ITEM_60FPS) ? TEXTO_AMARILLO : (interp ? TEXTO_VERDE : TEXTO_BLANCO));
    snprintf(line, sizeof(line), " %%s FPS HUD:    %%s", (cursor == ITEM_FPS_HUD) ? ">" : " ", (ps2_meter_get_mode() == 1) ? "ON" : "OFF");
    texto_escribir_linea(&menu_tex, 10, line, (cursor == ITEM_FPS_HUD) ? TEXTO_AMARILLO : ((ps2_meter_get_mode() == 1) ? TEXTO_VERDE : TEXTO_BLANCO));
    snprintf(line, sizeof(line), " %%s DEBUG METER:%%s", (cursor == ITEM_DEBUG_METER) ? ">" : " ", (ps2_meter_get_mode() == 2) ? "ON" : "OFF");
    texto_escribir_linea(&menu_tex, 11, line, (cursor == ITEM_DEBUG_METER) ? TEXTO_AMARILLO : ((ps2_meter_get_mode() == 2) ? TEXTO_VERDE : TEXTO_BLANCO));
    texto_escribir_linea(&menu_tex, 13, "  [X] APPLY    [O] CLOSE", TEXTO_BLANCO);
    text_dirty = 0;
}
static void draw_mk64_frame(float x, float y, float w, float h) {
    GsState st; GsVertex a, b; float bd = gs_scale_y * 2.0f; if (bd < 2.0f) bd = 2.0f;
    memset(&st, 0, sizeof(st)); st.zbuf = gs_zbuf_value(0); st.scissor = GS_SETREG_SCISSOR(0, GS_WIDTH - 1, 0, GS_HEIGHT - 1);
    st.test = GS_SETREG_TEST(0, 0, 0, 0, 0, 0, 1, 1); st.alpha = GS_SETREG_ALPHA(0, 1, 0, 1, 0); st.prim = 1 << 6; gs_apply_state(&st);
    memset(&a, 0, sizeof(a)); a.fog = 0xFF; b = a;
    a.x = x - bd*2; a.y = y - bd*2; b.x = x + w + bd*2; b.y = y + h + bd*2; a.r=b.r=0xF8; a.g=b.g=0xC8; a.b=b.b=0x20; a.a=b.a=0x80; gs_sprite(&a, &b);
    a.x = x - bd; a.y = y - bd; b.x = x + w + bd; b.y = y + h + bd; a.r=b.r=0x10; a.g=b.g=0x18; a.b=b.b=0x38; a.a=b.a=0x80; gs_sprite(&a, &b);
    a.x = x; a.y = y; b.x = x + w; b.y = y + h; a.r=b.r=0x08; a.g=b.g=0x10; a.b=b.b=0x28; a.a=b.a=0x72; gs_sprite(&a, &b);
}
void ps2_video_menu_draw(void) {
    int lines = 14; float sx, sy, bw, bh, x, y; GsState st; GsVertex a, b;
    if (!menu_open) return;
    if (text_dirty || !tex_initialized) refresh_menu_text();
    if (menu_tex.pendiente_subir) { gs_upload_texture(menu_tex.vram / 256, TEXTO_ANCHO_TEXTURA / 64, menu_tex.pixeles, TEXTO_ANCHO_TEXTURA, TEXTO_ALTO_TEXTURA); menu_tex.pendiente_subir = 0; }
    sy = gs_scale_y * 1.15f; if (sy < 1.0f) sy = 1.0f; sx = sy * (gs_scale_x / gs_scale_y);
    if (smk64_widescreen) sx /= ((16.0f / 9.0f) / (4.0f / 3.0f));
    bw = 224.0f * sx; bh = (float)(lines * TEXTO_ALTO_LINEA) * sy + 8.0f * sy;
    x = ((float)GS_WIDTH - bw) * 0.5f; y = ((float)GS_HEIGHT - bh) * 0.5f;
    draw_mk64_frame(x, y, bw, bh);
    memset(&st, 0, sizeof(st)); st.zbuf = gs_zbuf_value(0); st.scissor = GS_SETREG_SCISSOR(0, GS_WIDTH - 1, 0, GS_HEIGHT - 1);
    st.test = GS_SETREG_TEST(1, 5, 0x40, 0, 0, 0, 1, 1); st.tex0 = GS_SETREG_TEX0(menu_tex.vram / 256, TEXTO_ANCHO_TEXTURA / 64, GS_PSM_CT32, 8, TEXTO_ALTO_GS_LOG2, 1, 1, 0, 0, 0, 0, 0);
    st.tex1 = GS_SETREG_TEX1(1, 0, 0, 0, 0, 0, 0); st.clamp = GS_SETREG_CLAMP(1, 1, 0, 0, 0, 0); st.prim = 1 << 4; st.textured = 1; gs_apply_state(&st);
    memset(&a, 0, sizeof(a)); a.fog = 0xFF; a.x = x + 4.0f*sx; a.y = y + 4.0f*sy; a.q = 1.0f; a.a = 0x80;
    b = a; b.x = a.x + (float)TEXTO_ANCHO_TEXTURA * sx; b.y = a.y + (float)(lines * TEXTO_ALTO_LINEA) * sy;
    b.s = 1.0f; b.t = (float)(lines * TEXTO_ALTO_LINEA) / (float)(1 << TEXTO_ALTO_GS_LOG2); gs_sprite(&a, &b);
}
