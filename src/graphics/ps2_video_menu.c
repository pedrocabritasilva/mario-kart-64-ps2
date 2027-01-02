#include "input/controllers.h"
#include <libpwroff.h>
#include "graphics/f3dex_interpreter.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopcontrol.h>
#include <libmc.h>
#include <libpad.h>
#include <gsKit.h>

#include "graphics/gs_renderer.h"
#include "graphics/ps2_video_menu.h"
#include "debug/screen_text.h"
#include "debug/perf_meter.h"
extern int ps2_gfx_interp_activado(void); extern void alternar_interp_gfx_ps2(void);

#ifndef SMK64_BUILD_ID
#define SMK64_BUILD_ID "DEV"
#endif
#ifndef SMK64_BUILD_DATE
#define SMK64_BUILD_DATE ""
#endif

static int reset_flash_frames = 0;
static int tri_holding = 0;
static int tri_triggered = 0;
static u32 tri_start_tick = 0;
int mk64_widescreen = 1, smk64_menu_ws_centered = 0, ps2_perf_bg_transp = 1;
int ps2_misc_auto_hold_item = 0, ps2_misc_auto_accel = 0, ps2_misc_rear_view = 1, ps2_misc_rumble = 1;
int ps2_misc_speed_mph = 0, ps2_misc_fast_roulette = 0, ps2_misc_no_rubberband = 0, ps2_misc_disable_lod = 1;
int ps2_misc_shell_behaviour = 1, ps2_misc_mirror_mode = 0, ps2_misc_200cc = 0, ps2_misc_all_cup = 0, ps2_misc_mk8_horn = 0;

extern s32 estado_juego, seleccion_menu;
extern s16 juego_en_pausa;
extern char smk64_boot_elf[];
extern void funcion_800C9F90(u8), funcion_8028DF00(void), funcion_8028FBD4(void);
extern bool is_cc_mode_completed(s32);
extern unsigned char poweroff_irx[];
extern unsigned int size_poweroff_irx;
extern int ps2_rom_is_loaded(void);
extern void leer_mandos_ps2(void);

enum { TAB_VIDEO = 0, TAB_MISC = 1, TAB_DEBUG = 2, TAB_COUNT = 3 };
enum { V_OUT = 0, V_PRE, V_REBUILD, V_SCANLINES, V_RATIO, V_60FPS, V_THEME, V_SAVE, V_COUNT };
enum { M_RUMBLE = 0, M_RUMBLE_STR, M_HOLD, M_ACCEL, M_ROULETTE, M_RUBBER, M_SHELL, M_LOD, M_HORN, M_START_SCR, M_MIRROR, M_COUNT };
enum { D_PERF = 0, D_TRANSP, D_FSKIP, D_HASH, D_SCREENSHOT, D_RESTART, D_EXIT, D_SHUTDOWN, D_COUNT };

static int pending_open = 0, tab = TAB_VIDEO, out_idx = 4, pre_idx = 0, scanline_idx = 0;
static int fskip_mode = 0, fskip_cnt = 0, fskip_auto_cd = 0, menu_theme = 1;
static int menu_open = 0, cursor = 0, hold_frames = 0, reset_frames = 0, repeat_timer = 0;
static int tex_initialized = 0, text_dirty = 1, confirm_timer = 0, prev_video_mode = -1, last_shown_sec = -1;
static int muted_by_menu = 0, screenshot_hide = 0;
static u32 prev_buttons = 0, raw_p1 = 0;
static TextTexture menu_tex;
static int s_boot_mode_overridden = 0, show_build_hash = 0, last_meter_mode = 3, start_screen_mode = 0, cfg_loaded = 0;
static int save_flash_frames = 0, rebuild_flash_frames = 0;
static int boot_stamp_frames = 900;
static const int scanline_alphas[5] = { 0, 0x20, 0x40, 0x60, 0x80 };

#define OPEN_HOLD_FRAMES 30
#define CONFIRM_FRAMES (8 * 60)
#define RESET_COMBO (PAD_L1 | PAD_L2 | PAD_R1 | PAD_R2 | PAD_START | PAD_SELECT)

int ps2_get_start_screen_mode(void) {
    if (start_screen_mode == 1) return 0;
    if (start_screen_mode == 2) return 1;
    return is_cc_mode_completed(3) ? 1 : 0;
}

int ps2_video_menu_is_open(void) { return menu_open; }
void ps2_video_menu_invalidate_texture(void) { tex_initialized = 0; text_dirty = 1; }

int ps2_is_rear_view_active(int id_camara) {
    return (ps2_misc_rear_view && id_camara == 0 && estado_juego == 4 && !juego_en_pausa &&
            (!menu_open || screenshot_hide) && (raw_p1 & PAD_TRIANGLE));
}

int ps2_frameskip_should_skip(u32 ultimo_periodo) {
    if (fskip_mode == 0) { fskip_cnt = 0; fskip_auto_cd = 0; return 0; }
    if (fskip_mode == 1) {
        if (fskip_auto_cd > 0) { fskip_auto_cd--; return 0; }
        if (ultimo_periodo > 2) { fskip_auto_cd = 1; return 1; }
        return 0;
    }
    fskip_cnt = (fskip_cnt + 1) % fskip_mode;
    return (fskip_cnt != 0);
}

static void save_video_cfg(void) {
    int fd, t, r;
    u32 buf[12];
    mcMkDir(0, 0, "MK64PS2");
    mcSync(0, NULL, &t);
    fd = mcOpen(0, 0, "MK64PS2/VIDEO.CFG", 0x0602);
    mcSync(0, NULL, &fd);
    if (fd < 0) return;
    buf[0] = 0x4D4B3634u;
    buf[1] = 3u;
    buf[2] = (u32) gs_get_video_mode();
    buf[3] = (u32) scanline_idx;
    buf[4] = (u32) (!mk64_widescreen ? 0 : (smk64_menu_ws_centered ? 1 : 2));
    buf[5] = (u32) ps2_meter_get_mode();
    buf[6] = (u32) ps2_perf_bg_transp;
    buf[7] = (u32) fskip_mode;
    buf[8] = (u32) ((ps2_misc_auto_hold_item << 0) | (ps2_misc_auto_accel << 1) |
                    (ps2_misc_rear_view << 2) | (ps2_misc_rumble << 3) |
                    (ps2_misc_speed_mph << 4) | (ps2_misc_no_rubberband << 5) |
                    (ps2_misc_fast_roulette << 6) | (ps2_misc_disable_lod << 7));
    buf[9] = (u32) menu_theme;
    buf[10] = (u32) start_screen_mode;
    buf[11] = (u32) ps2_misc_mirror_mode;
    mcWrite(fd, buf, sizeof(buf));
    mcSync(0, NULL, &r);
    mcClose(fd);
    mcSync(0, NULL, &r);
}

static int s_splash_finished = 0;
static void load_video_cfg_once(void) {
    int fd, r;
    u32 buf[12];
    if (!s_splash_finished || cfg_loaded) return;
    cfg_loaded = 1;
    fd = mcOpen(0, 0, "MK64PS2/VIDEO.CFG", 0x0001);
    mcSync(0, NULL, &fd);
    if (fd < 0) return;
    mcRead(fd, buf, sizeof(buf));
    mcSync(0, NULL, &r);
    mcClose(fd);
    mcSync(0, NULL, &r);
    if (r >= 32 && buf[0] == 0x4D4B3634u && (buf[1] >= 1u && buf[1] <= 3u)) {
        int m = (int) buf[2];
        if (!s_boot_mode_overridden && m >= 0 && m < GS_NUM_VIDEO_MODES && m != gs_get_video_mode()) gs_request_video_mode(m);
        scanline_idx = (int) (buf[3] % 5u);
        ps2_scanline_alpha = (m == GS_VIDEO_FAKE_480P_320 || m == GS_VIDEO_FAKE_480P_704 || m == GS_VIDEO_FAKE_720P_1280)
                                 ? scanline_alphas[scanline_idx] : 0;
        mk64_widescreen = (buf[4] != 0u);
        smk64_menu_ws_centered = (buf[4] == 1u);
        ps2_meter_set_mode((int) (buf[5] & 3u));
        ps2_perf_bg_transp = (buf[6] != 0u);
        fskip_mode = (int) (buf[7] % 5u);
        if (buf[1] >= 2u && r == 48) {
            u32 f = buf[8];
            ps2_misc_auto_hold_item = (f >> 0) & 1;
            ps2_misc_auto_accel = (f >> 1) & 1;
            ps2_misc_rear_view = (f >> 2) & 1;
            ps2_misc_rumble = (f >> 3) & 1;
            ps2_misc_speed_mph = (f >> 4) & 1;
            ps2_misc_no_rubberband = (f >> 5) & 1;
            ps2_misc_fast_roulette = (f >> 6) & 1;
            ps2_misc_disable_lod = (f >> 7) & 1;
            if (buf[1] >= 3u) {
                menu_theme = (int) (buf[9] % 2u);
                start_screen_mode = (int) (buf[10] % 3u);
                ps2_misc_mirror_mode = (buf[11] != 0u);
            }
        }
    }
}

static void close_video_menu(void) {
    menu_open = 0;
    text_dirty = 1;
    if (muted_by_menu) {
        if (juego_en_pausa == 0) funcion_800C9F90(0);
        muted_by_menu = 0;
    }
}

void ps2_audio_menu_open(void) { pending_open = 1; }
void ps2_video_menu_open(void) { pending_open = 1; }

static void do_open_menu(void) {
    int mode = gs_get_video_mode();
    pending_open = 0;
    {
        int o, q;
        static const int oc[5] = { 3, 1, 3, 2, 3 };
     static const int om[5][5] = {
            { GS_VIDEO_240P, GS_VIDEO_FAKE_480P_320, GS_VIDEO_FAKE_480P_704 },
            { GS_VIDEO_480I },
            { GS_VIDEO_480P, GS_VIDEO_480P_640, GS_VIDEO_480P_848 },
            { GS_VIDEO_720P, GS_VIDEO_FAKE_720P_1280 },
            { GS_VIDEO_1080I, GS_VIDEO_FAKE_1080I_1280, GS_VIDEO_FAKE_1080I_960 }
        };
        for (o = 0; o < 5; o++) {
            for (q = 0; q < oc[o]; q++) {
                if (om[o][q] == mode) { out_idx = o; pre_idx = q; }
            }
        }
    }
    cursor = 0;
    if (juego_en_pausa != 0 || estado_juego == 5) {
        funcion_8028DF00();
        if (!muted_by_menu) { funcion_800C9F90(1); muted_by_menu = 1; }
    }
    menu_open = 1;
    reset_flash_frames = 0;
    tri_holding = 0;
    tri_triggered = 0;
    text_dirty = 1;
    repeat_timer = 0;
}
void ps2_enhancements_reset_misc(void)
{
    ps2_misc_rumble = 1;
    ps2_misc_auto_hold_item = 0;
    ps2_misc_auto_accel = 0;
    ps2_misc_fast_roulette = 0;
    ps2_misc_no_rubberband = 0;
    ps2_misc_shell_behaviour = 1;
    ps2_misc_disable_lod = 1;
    ps2_misc_mk8_horn = 0;
    start_screen_mode = 0;
    ps2_misc_mirror_mode = 0;
}

void ps2_enhancements_reset_debug(void)
{
    ps2_meter_set_mode(0);
    ps2_perf_bg_transp = 1;
    fskip_mode = 0;
    fskip_cnt = 0;
    fskip_auto_cd = 0;
    show_build_hash = 0;
}

void ps2_video_menu_input(u32 raw_buttons) {
    u32 newly_pressed = raw_buttons & ~prev_buttons;
    int combo_held = ((raw_buttons & (PAD_CROSS | PAD_SQUARE | PAD_TRIANGLE | PAD_CIRCLE)) ==
                      (PAD_CROSS | PAD_SQUARE | PAD_TRIANGLE | PAD_CIRCLE));
    raw_p1 = raw_buttons;
    load_video_cfg_once();

    if ((newly_pressed & PAD_R3) && !(raw_buttons & PAD_L3)) {
        int cur_m = ps2_meter_get_mode();
        if (cur_m > 0) { last_meter_mode = cur_m; ps2_meter_set_mode(0); }
        else { ps2_meter_set_mode(last_meter_mode ? last_meter_mode : 3); }
        text_dirty = 1;
    }
    if (boot_stamp_frames > 0 && --boot_stamp_frames == 0) text_dirty = 1;
    if (rebuild_flash_frames > 0 && --rebuild_flash_frames == 0) text_dirty = 1;
    if (save_flash_frames > 0 && --save_flash_frames == 0) text_dirty = 1;
    if (reset_flash_frames > 0 && --reset_flash_frames == 0) text_dirty = 1;

    if ((raw_buttons & RESET_COMBO) == RESET_COMBO) {
        if (++reset_frames >= OPEN_HOLD_FRAMES) {
            reset_frames = 0;
            close_video_menu();
            confirm_timer = 0;
            if (estado_juego == 4) {
                juego_en_pausa = 0;
                funcion_8028FBD4();
                seleccion_menu = 0;
            } else {
                extern u16 reinicio_suave_was;
                extern s32 siguiente_estado_juego;
                reinicio_suave_was = 1;
                siguiente_estado_juego = 0;
            }
        }
        prev_buttons = raw_buttons;
        return;
    } else {
        reset_frames = 0;
    }

    if (!menu_open) {
        if (pending_open || (newly_pressed & PAD_SELECT)) {
            do_open_menu();
            prev_buttons = raw_buttons;
            return;
        }
        if (combo_held) {
            if (++hold_frames >= OPEN_HOLD_FRAMES) {
                hold_frames = 0;
                confirm_timer = 0;
                gs_request_video_mode(GS_VIDEO_480I);
            }
        } else {
            hold_frames = 0;
        }
        prev_buttons = raw_buttons;
        return;
    }

    if (screenshot_hide) {
        if (newly_pressed != 0) { screenshot_hide = 0; text_dirty = 1; }
        prev_buttons = raw_buttons;
        return;
    }

    if (confirm_timer > 0) {
        int sec = (confirm_timer + 59) / 60;
        if (sec != last_shown_sec) { last_shown_sec = sec; text_dirty = 1; }
        if (newly_pressed & PAD_CROSS) {
            confirm_timer = 0;
            prev_video_mode = -1;
            text_dirty = 1;
        } else if (--confirm_timer <= 0 || (newly_pressed & (PAD_CIRCLE | PAD_TRIANGLE | PAD_START))) {
            confirm_timer = 0;
            if (prev_video_mode >= 0) {
                gs_request_video_mode(prev_video_mode);
                if (prev_video_mode == GS_VIDEO_FAKE_480P_320 || prev_video_mode == GS_VIDEO_FAKE_480P_704 ||
                    prev_video_mode == GS_VIDEO_FAKE_720P_1280) {
                    scanline_idx = 1;
                    ps2_scanline_alpha = 0x20;
                } else {
                    ps2_scanline_alpha = 0;
                }
                {
                    int o, q;
                    static const int oc[5] = { 3, 1, 3, 2, 3 };
                    static const int om[5][5] = {
                        { GS_VIDEO_240P, GS_VIDEO_FAKE_480P_320, GS_VIDEO_FAKE_480P_704 },
                        { GS_VIDEO_480I },
                        { GS_VIDEO_480P, GS_VIDEO_480P_640, GS_VIDEO_480P_848 },
                        { GS_VIDEO_720P, GS_VIDEO_FAKE_720P_1280 },
                        { GS_VIDEO_1080I, GS_VIDEO_FAKE_1080I_1280, GS_VIDEO_FAKE_1080I_960 }
                    };
                    for (o = 0; o < 5; o++) {
                        for (q = 0; q < oc[o]; q++) {
                            if (om[o][q] == prev_video_mode) { out_idx = o; pre_idx = q; }
                        }
                    }
                }
                prev_video_mode = -1;
            }
            text_dirty = 1;
        }
        prev_buttons = raw_buttons;
        return;
    }

    if (newly_pressed & (PAD_L1 | PAD_L2)) {
        tab = (tab + TAB_COUNT - 1) % TAB_COUNT;
        cursor = 0;
        reset_flash_frames = 0;
        tri_holding = 0;
        tri_triggered = 0;
        text_dirty = 1;
    }
    if (newly_pressed & (PAD_R1 | PAD_R2)) {
        tab = (tab + 1) % TAB_COUNT;
        cursor = 0;
        reset_flash_frames = 0;
        tri_holding = 0;
        tri_triggered = 0;
        text_dirty = 1;
    }
    {
        int max_items = (tab == TAB_VIDEO) ? V_COUNT : ((tab == TAB_MISC) ? M_COUNT : D_COUNT);
        if (raw_buttons & (PAD_UP | PAD_DOWN)) {
            if (newly_pressed & (PAD_UP | PAD_DOWN)) repeat_timer = 18;
            else if (--repeat_timer <= 0) { repeat_timer = 6; newly_pressed |= (raw_buttons & (PAD_UP | PAD_DOWN)); }
        } else {
            repeat_timer = 0;
        }
        if (newly_pressed & PAD_UP) { cursor = (cursor + max_items - 1) % max_items; text_dirty = 1; }
        if (newly_pressed & PAD_DOWN) { cursor = (cursor + 1) % max_items; text_dirty = 1; }
    }
    if (tab == TAB_VIDEO) {
        if (cursor == V_OUT) {
            if (newly_pressed & PAD_LEFT) { out_idx = (out_idx + 4) % 5; pre_idx = 0; text_dirty = 1; }
            if (newly_pressed & PAD_RIGHT) { out_idx = (out_idx + 1) % 5; pre_idx = 0; text_dirty = 1; }
        } else if (cursor == V_PRE) {
            static const int oc[5] = { 3, 1, 3, 2, 3 };
            int n = oc[out_idx];
            if (n > 1 && (newly_pressed & PAD_LEFT)) { pre_idx = (pre_idx + n - 1) % n; text_dirty = 1; }
            if (n > 1 && (newly_pressed & PAD_RIGHT)) { pre_idx = (pre_idx + 1) % n; text_dirty = 1; }
        } else if (cursor == V_SCANLINES &&
                   (gs_get_video_mode() == GS_VIDEO_FAKE_480P_320 || gs_get_video_mode() == GS_VIDEO_FAKE_480P_704 ||
                    gs_get_video_mode() == GS_VIDEO_FAKE_720P_1280)) {
            if (newly_pressed & PAD_LEFT) { scanline_idx = (scanline_idx + 4) % 5; ps2_scanline_alpha = scanline_alphas[scanline_idx]; text_dirty = 1; }
            if (newly_pressed & PAD_RIGHT) { scanline_idx = (scanline_idx + 1) % 5; ps2_scanline_alpha = scanline_alphas[scanline_idx]; text_dirty = 1; }
        } else if (cursor == V_RATIO) {
            int r = !mk64_widescreen ? 0 : (smk64_menu_ws_centered ? 1 : 2);
            if (newly_pressed & PAD_LEFT) { r = (r + 2) % 3; mk64_widescreen = (r != 0); smk64_menu_ws_centered = (r == 1); text_dirty = 1; }
            if (newly_pressed & PAD_RIGHT) { r = (r + 1) % 3; mk64_widescreen = (r != 0); smk64_menu_ws_centered = (r == 1); text_dirty = 1; }
        } else if (cursor == V_60FPS && (newly_pressed & (PAD_LEFT | PAD_RIGHT))) {
            alternar_interp_gfx_ps2();
            text_dirty = 1;
        } else if (cursor == V_THEME && (newly_pressed & (PAD_LEFT | PAD_RIGHT))) {
            menu_theme = (menu_theme + 1) % 2;
            text_dirty = 1;

        }

        if (newly_pressed & PAD_CROSS) {
            if (cursor == V_OUT || cursor == V_PRE) {
                static const int om[5][5] = {
                    { GS_VIDEO_240P, GS_VIDEO_FAKE_480P_320, GS_VIDEO_FAKE_480P_704 },
                    { GS_VIDEO_480I },
                    { GS_VIDEO_480P, GS_VIDEO_480P_640, GS_VIDEO_480P_848 },
                    { GS_VIDEO_720P, GS_VIDEO_FAKE_720P_1280 },
                    { GS_VIDEO_1080I, GS_VIDEO_FAKE_1080I_1280, GS_VIDEO_FAKE_1080I_960 }
                };
                int mc = om[out_idx][pre_idx], cur = gs_get_video_mode();
                if (mc != cur) {
                    prev_video_mode = cur;
                    confirm_timer = CONFIRM_FRAMES;
                    last_shown_sec = 8;
                    gs_request_video_mode(mc);
                    if (mc == GS_VIDEO_FAKE_480P_320 || mc == GS_VIDEO_FAKE_480P_704 || mc == GS_VIDEO_FAKE_720P_1280) {
                        scanline_idx = 1;
                        ps2_scanline_alpha = 0x20;
                    } else {
                        ps2_scanline_alpha = 0;
                    }
                    text_dirty = 1;
                }
            } else if (cursor == V_REBUILD) {
                extern void gs_tex_rebuild_atlas(void);
                gs_tex_rebuild_atlas();
                rebuild_flash_frames = 90;
                text_dirty = 1;
            } else if (cursor == V_RATIO) {
                int r = !mk64_widescreen ? 0 : (smk64_menu_ws_centered ? 1 : 2);
                r = (r + 1) % 3;
                mk64_widescreen = (r != 0);
                smk64_menu_ws_centered = (r == 1);
                text_dirty = 1;
            } else if (cursor == V_60FPS) {
                alternar_interp_gfx_ps2();
                text_dirty = 1;
            } else if (cursor == V_THEME) {
                menu_theme = (menu_theme + 1) % 2;
                text_dirty = 1;
            } else if (cursor == V_SAVE) {
                save_video_cfg();
                save_flash_frames = 90;
                text_dirty = 1;
            }
        }
    } else if (tab == TAB_MISC) {
        if (cursor == M_RUMBLE && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) {
            ps2_misc_rumble = !ps2_misc_rumble;
            if (ps2_misc_rumble) {
                extern void ps2_trigger_test_rumble(void);
                ps2_trigger_test_rumble();
            }
            text_dirty = 1;
        }
        else if (cursor == M_RUMBLE_STR && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) {
            extern int ps2_misc_rumble_strength; ps2_misc_rumble_strength = !ps2_misc_rumble_strength;
            if (ps2_misc_rumble) { extern void ps2_trigger_test_rumble(void); ps2_trigger_test_rumble(); }
            text_dirty = 1;
        } else if (cursor == M_HOLD && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) { ps2_misc_auto_hold_item = !ps2_misc_auto_hold_item; text_dirty = 1; }
        else if (cursor == M_ACCEL && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) { ps2_misc_auto_accel = !ps2_misc_auto_accel; text_dirty = 1; }
        else if (cursor == M_ROULETTE && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) { ps2_misc_fast_roulette = !ps2_misc_fast_roulette; text_dirty = 1; }
        else if (cursor == M_RUBBER && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) { ps2_misc_no_rubberband = !ps2_misc_no_rubberband; text_dirty = 1; }
        else if (cursor == M_SHELL && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) { ps2_misc_shell_behaviour = !ps2_misc_shell_behaviour; text_dirty = 1; }
        else if (cursor == M_LOD && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) { ps2_misc_disable_lod = !ps2_misc_disable_lod; text_dirty = 1; }
        else if (cursor == M_HORN && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) { ps2_misc_mk8_horn = !ps2_misc_mk8_horn; text_dirty = 1; }
        else if (cursor == M_START_SCR) {
            if (newly_pressed & PAD_LEFT) { start_screen_mode = (start_screen_mode + 2) % 3; text_dirty = 1; }
            if (newly_pressed & (PAD_RIGHT | PAD_CROSS)) { start_screen_mode = (start_screen_mode + 1) % 3; text_dirty = 1; }
        } else if (cursor == M_MIRROR && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) {
            ps2_misc_mirror_mode = !ps2_misc_mirror_mode;
            text_dirty = 1;
        }
    } else {
        if (cursor == D_PERF) {
            if (newly_pressed & PAD_LEFT) { ps2_meter_set_mode((ps2_meter_get_mode() + 3) % 4); text_dirty = 1; }
            if (newly_pressed & (PAD_RIGHT | PAD_CROSS)) { ps2_meter_set_mode((ps2_meter_get_mode() + 1) % 4); text_dirty = 1; }
        } else if (cursor == D_TRANSP && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) {
            ps2_perf_bg_transp = !ps2_perf_bg_transp;
            text_dirty = 1;
        } else if (cursor == D_FSKIP) {
            if (newly_pressed & PAD_LEFT) { fskip_mode = (fskip_mode + 4) % 5; fskip_cnt = 0; text_dirty = 1; }
            if (newly_pressed & (PAD_RIGHT | PAD_CROSS)) { fskip_mode = (fskip_mode + 1) % 5; fskip_cnt = 0; text_dirty = 1; }
        } else if (cursor == D_HASH && (newly_pressed & (PAD_LEFT | PAD_RIGHT | PAD_CROSS))) {
            show_build_hash = !show_build_hash;
            text_dirty = 1;
        } else if (cursor == D_SCREENSHOT && (newly_pressed & PAD_CROSS)) {
            screenshot_hide = 1;
            prev_buttons = raw_buttons;
            return;
        } else if (cursor == D_RESTART && (newly_pressed & PAD_CROSS)) {
            SifExitRpc();
            LoadExecPS2(smk64_boot_elf, 0, NULL);
        } else if (cursor == D_EXIT && (newly_pressed & PAD_CROSS)) {
            SifInitRpc(0);
            while (!SifIopReset("", 0)) {}
            while (!SifIopSync()) {}
            SifExitRpc();
            LoadExecPS2("rom0:OSDSYS", 0, NULL);
        } else if (cursor == D_SHUTDOWN && (newly_pressed & PAD_CROSS)) {
            SifExecModuleBuffer(poweroff_irx, size_poweroff_irx, 0, NULL, NULL);
            poweroffInit();
            poweroffShutdown();
        }
    }

    if (newly_pressed & (PAD_SELECT | PAD_CIRCLE | PAD_START)) {
        close_video_menu();
        prev_buttons = raw_buttons;
        return;
    }
    {
        extern u32 temporizador_global;
        if (raw_buttons & PAD_TRIANGLE) {
            if (tab == TAB_VIDEO) {
                if (newly_pressed & PAD_TRIANGLE) {
                    close_video_menu();
                    prev_buttons = raw_buttons;
                    return;
                }
            } else {
                if (!tri_holding) {
                    tri_holding = 1;
                    tri_triggered = 0;
                    tri_start_tick = temporizador_global;
                } else if (!tri_triggered && (temporizador_global - tri_start_tick) >= 20u) {
                    tri_triggered = 1;
                    if (tab == TAB_MISC) ps2_enhancements_reset_misc();
                    else if (tab == TAB_DEBUG) ps2_enhancements_reset_debug();
                    reset_flash_frames = 90;
                    text_dirty = 1;
                }
            }
        } else {
            if (tri_holding && !tri_triggered && tab != TAB_VIDEO) {
                tri_holding = 0;
                close_video_menu();
                prev_buttons = raw_buttons;
                return;
            }
            tri_holding = 0;
            tri_triggered = 0;
        }
    }
    prev_buttons = raw_buttons;
}
static void refresh_menu_text(void) {
    static const char *onm[] = { "240P", "480I", "480P", "720P", "1080I" };
    static const char *pnm[][5] = {
        { "STANDARD (320X224)", "LD-320 (320X226LD)", "LD-704 (704X226LD)" },
        { "STANDARD (704X452)" },
        { "STANDARD (704X452)", "SQUARE (640X452)", "WIDE (848X452)" },
        { "STANDARD (1280X720)", "HALF-LD (1280X360LD)" },
        { "STANDARD (1920X1080)", "SCALED (1280X540)", "HALF (960X540)" }
    };
    static const int om[5][5] = {
        { GS_VIDEO_240P, GS_VIDEO_FAKE_480P_320, GS_VIDEO_FAKE_480P_704 },
        { GS_VIDEO_480I },
        { GS_VIDEO_480P, GS_VIDEO_480P_640, GS_VIDEO_480P_848 },
        { GS_VIDEO_720P, GS_VIDEO_FAKE_720P_1280 },
        { GS_VIDEO_1080I, GS_VIDEO_FAKE_1080I_1280, GS_VIDEO_FAKE_1080I_960 }
    };
    int mc = om[out_idx][pre_idx];
    static const char *sl[5] = { "OFF", "25%", "50%", "75%", "100%" };
    static const char *pn[4] = { "OFF", "FPS ONLY", "COMPACT", "FULL DEBUG" };
    static const char *fn[5] = { "OFF", "AUTO", "1", "2", "3" };
    static const char *tn[2] = { "STANDARD MENU", "CHECKERED FLAG 1" };
    int active = gs_get_video_mode(), interp = ps2_gfx_interp_activado(), mm = ps2_meter_get_mode();
    int is_2x = (active == GS_VIDEO_FAKE_480P_320 || active == GS_VIDEO_FAKE_480P_704 || active == GS_VIDEO_FAKE_720P_1280);
    char line[TEXT_COLUMNS + 1];

    if (!tex_initialized) {
        memset(&menu_tex, 0, sizeof(menu_tex));
        menu_tex.vram = gs_vram_video_menu();
        tex_initialized = 1;
    }
    text_clear(&menu_tex);
    if (!menu_open) {
        snprintf(line, sizeof(line), " MK64PS2 %s %s", SMK64_BUILD_ID, SMK64_BUILD_DATE);
        text_write_line(&menu_tex, 0, line, TEXT_YELLOW);
        text_dirty = 0;
        return;
    }
    if (confirm_timer > 0) {
        int sec = (confirm_timer + 59) / 60;
        text_write_line(&menu_tex, 0, "  MARIO KART 64 - VIDEO OPTIONS", TEXT_YELLOW);
        text_write_line(&menu_tex, 3, "  KEEP THESE VIDEO SETTINGS?", TEXT_YELLOW);
        snprintf(line, sizeof(line), "  REVERTING IN %d SECONDS...", sec);
        text_write_line(&menu_tex, 5, line, TEXT_RED);
        text_write_line(&menu_tex, 8, "  [X] KEEP      [O] REVERT NOW", TEXT_GREEN);
        text_dirty = 0;
        return;
    }

    text_write_line(&menu_tex, 0,
                    (tab == TAB_VIDEO) ? "< L1/L2 [VIDEO]  misc   debug  R1/R2 >"
                                       : ((tab == TAB_MISC) ? "< L1/L2  video  [MISC]  debug  R1/R2 >"
                                                            : "< L1/L2  video   misc  [DEBUG] R1/R2 >"),
                    TEXT_WHITE);
    {
        int col0 = (tab == TAB_VIDEO) ? 8 : ((tab == TAB_MISC) ? 16 : 23);
        int len = (tab == TAB_VIDEO) ? 7 : ((tab == TAB_MISC) ? 6 : 7);
        int ci, px, py;
        for (ci = 0; ci < len; ci++) {
            int x0 = (col0 + ci) * 6 + 1;
            int y0 = 1;
            int r, c;
            for (r = 0; r < 7; r++) {
                for (c = 0; c < 5; c++) {
                    if (menu_tex.pixels[(y0 + r) * TEXT_TEX_WIDTH + (x0 + c)] != 0u) {
                        menu_tex.pixels[(y0 + r) * TEXT_TEX_WIDTH + (x0 + c)] = TEXT_ORANGE;
                    }
                }
            }
        }
        py = 9;
        for (px = col0 * 6 + 1; px < (col0 + len) * 6; px++) {
            menu_tex.pixels[py * TEXT_TEX_WIDTH + px] = TEXT_ORANGE;
        }
    }

    if (tab == TAB_VIDEO) {
        snprintf(line, sizeof(line), " %s OUTPUT:    < %s >", (cursor == V_OUT) ? ">" : " ", onm[out_idx]);
        text_write_line(&menu_tex, 2, line, (cursor == V_OUT) ? TEXT_YELLOW : ((mc == active) ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s PRESET:    %s", (cursor == V_PRE) ? ">" : " ", pnm[out_idx][pre_idx]);
        text_write_line(&menu_tex, 3, line, (cursor == V_PRE) ? TEXT_YELLOW : ((mc == active) ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s REBUILD TEXTURE ATLAS%s", (cursor == V_REBUILD) ? ">" : " ", (rebuild_flash_frames > 0) ? " (DONE!)" : "");
        text_write_line(&menu_tex, 4, line, (rebuild_flash_frames > 0) ? TEXT_GREEN : ((cursor == V_REBUILD) ? TEXT_YELLOW : TEXT_WHITE));
        snprintf(line, sizeof(line), is_2x ? " %s SCANLINES: < %s >" : " %s SCANLINES:   %s", (cursor == V_SCANLINES) ? ">" : " ", is_2x ? sl[scanline_idx] : "N/A (ON LD MODES)");
        text_write_line(&menu_tex, 5, line, !is_2x ? TEXT_WHITE : ((cursor == V_SCANLINES) ? TEXT_YELLOW : (scanline_idx ? TEXT_GREEN : TEXT_WHITE)));
        {
            static const char *rn[3] = { "4:3", "16:9 CENTERED", "16:9 FULL" };
            int r = !mk64_widescreen ? 0 : (smk64_menu_ws_centered ? 1 : 2);
            snprintf(line, sizeof(line), " %s RATIO: < %s >", (cursor == V_RATIO) ? ">" : " ", rn[r]);
            text_write_line(&menu_tex, 6, line, (cursor == V_RATIO) ? TEXT_YELLOW : (r ? TEXT_GREEN : TEXT_WHITE));
        }
        snprintf(line, sizeof(line), " %s 60 FPS:      %s", (cursor == V_60FPS) ? ">" : " ", interp ? "ON" : "OFF");
        text_write_line(&menu_tex, 7, line, (cursor == V_60FPS) ? TEXT_YELLOW : (interp ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s MENU THEME: < %s >", (cursor == V_THEME) ? ">" : " ", tn[menu_theme % 2]);
        text_write_line(&menu_tex, 8, line, (cursor == V_THEME) ? TEXT_YELLOW : (menu_theme ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s SAVE CURRENT VIDEO SETTINGS (MC0)%s", (cursor == V_SAVE) ? ">" : " ", (save_flash_frames > 0) ? " (SAVED!)" : "");
        text_write_line(&menu_tex, 9, line, (save_flash_frames > 0) ? TEXT_GREEN : ((cursor == V_SAVE) ? TEXT_YELLOW : TEXT_WHITE));
    } else if (tab == TAB_MISC) {
        { extern int ps2_misc_rumble_strength;
          snprintf(line, sizeof(line), " %s RUMBLE:          < %s >", (cursor == M_RUMBLE) ? ">" : " ", ps2_misc_rumble ? "ON" : "OFF");
          text_write_line(&menu_tex, 2, line, (cursor == M_RUMBLE) ? TEXT_YELLOW : (ps2_misc_rumble ? TEXT_GREEN : TEXT_WHITE));
          snprintf(line, sizeof(line), " %s RUMBLE STRENGTH: < %s >", (cursor == M_RUMBLE_STR) ? ">" : " ", ps2_misc_rumble_strength ? "BOOST" : "DEFAULT");
          text_write_line(&menu_tex, 3, line, (cursor == M_RUMBLE_STR) ? TEXT_YELLOW : (ps2_misc_rumble_strength ? TEXT_GREEN : TEXT_WHITE)); }
        snprintf(line, sizeof(line), " %s AUTO-HOLD ITEM:  < %s >", (cursor == M_HOLD) ? ">" : " ", ps2_misc_auto_hold_item ? "ON" : "OFF");
        text_write_line(&menu_tex, 5, line, (cursor == M_HOLD) ? TEXT_YELLOW : (ps2_misc_auto_hold_item ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s AUTO-ACCELERATE: < %s >", (cursor == M_ACCEL) ? ">" : " ", ps2_misc_auto_accel ? "ON" : "OFF");
        text_write_line(&menu_tex, 5, line, (cursor == M_ACCEL) ? TEXT_YELLOW : (ps2_misc_auto_accel ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s STOPPABLE ROULETTE:< %s >", (cursor == M_ROULETTE) ? ">" : " ", ps2_misc_fast_roulette ? "ON" : "OFF");
        text_write_line(&menu_tex, 6, line, (cursor == M_ROULETTE) ? TEXT_YELLOW : (ps2_misc_fast_roulette ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s NO CPU RUBBERBAND:< %s >", (cursor == M_RUBBER) ? ">" : " ", ps2_misc_no_rubberband ? "ON" : "OFF");
        text_write_line(&menu_tex, 7, line, (cursor == M_RUBBER) ? TEXT_YELLOW : (ps2_misc_no_rubberband ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s SHELL BEHAVIOUR: < %s >", (cursor == M_SHELL) ? ">" : " ", ps2_misc_shell_behaviour ? "MODERN" : "N64");
        text_write_line(&menu_tex, 8, line, (cursor == M_SHELL) ? TEXT_YELLOW : (ps2_misc_shell_behaviour ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s VARIABLE LOD:    < %s >", (cursor == M_LOD) ? ">" : " ", !ps2_misc_disable_lod ? "ON (N64)" : "OFF");
        text_write_line(&menu_tex, 9, line, (cursor == M_LOD) ? TEXT_YELLOW : (ps2_misc_disable_lod ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s MK8 HORN:        < %s >", (cursor == M_HORN) ? ">" : " ", ps2_misc_mk8_horn ? "ON" : "OFF");
        text_write_line(&menu_tex, 10, line, (cursor == M_HORN) ? TEXT_YELLOW : (ps2_misc_mk8_horn ? TEXT_GREEN : TEXT_WHITE));
        {
            static const char *sn[3] = { "PROGRESS DEFINED", "BLUE SKY", "SUNSET" };
            snprintf(line, sizeof(line), " %s START SCREEN:    < %s >", (cursor == M_START_SCR) ? ">" : " ", sn[start_screen_mode % 3]);
            text_write_line(&menu_tex, 11, line, (cursor == M_START_SCR) ? TEXT_YELLOW : (start_screen_mode ? TEXT_GREEN : TEXT_WHITE));
        }
        snprintf(line, sizeof(line), " %s MIRROR MODE:     < %s >", (cursor == M_MIRROR) ? ">" : " ", ps2_misc_mirror_mode ? "UNLOCKED W/O PROGRESS" : "PROGRESS DEFINED");
        text_write_line(&menu_tex, 12, line, (cursor == M_MIRROR) ? TEXT_YELLOW : (ps2_misc_mirror_mode ? TEXT_GREEN : TEXT_WHITE));
    } else {
        snprintf(line, sizeof(line), " %s PERF HUD:          < %s >", (cursor == D_PERF) ? ">" : " ", pn[mm & 3]);
        text_write_line(&menu_tex, 2, line, (cursor == D_PERF) ? TEXT_YELLOW : (mm ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s PERF HUD BG TRANSP:< %s >", (cursor == D_TRANSP) ? ">" : " ", ps2_perf_bg_transp ? "ON" : "OFF");
        text_write_line(&menu_tex, 3, line, (cursor == D_TRANSP) ? TEXT_YELLOW : (ps2_perf_bg_transp ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s FRAMESKIP:         < %s >", (cursor == D_FSKIP) ? ">" : " ", fn[fskip_mode % 5]);
        text_write_line(&menu_tex, 4, line, (cursor == D_FSKIP) ? TEXT_YELLOW : (fskip_mode ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s SHOW BUILD HASH:   < %s >", (cursor == D_HASH) ? ">" : " ", show_build_hash ? "ON" : "OFF");
        text_write_line(&menu_tex, 5, line, (cursor == D_HASH) ? TEXT_YELLOW : (show_build_hash ? TEXT_GREEN : TEXT_WHITE));
        snprintf(line, sizeof(line), " %s SCREENSHOT MODE", (cursor == D_SCREENSHOT) ? ">" : " ");
        text_write_line(&menu_tex, 6, line, (cursor == D_SCREENSHOT) ? TEXT_YELLOW : TEXT_GREEN);
        snprintf(line, sizeof(line), " %s RESTART .ELF/.ISO", (cursor == D_RESTART) ? ">" : " ");
        text_write_line(&menu_tex, 7, line, (cursor == D_RESTART) ? TEXT_YELLOW : TEXT_WHITE);
        snprintf(line, sizeof(line), " %s EXIT TO LOADER / OSD", (cursor == D_EXIT) ? ">" : " ");
        text_write_line(&menu_tex, 8, line, (cursor == D_EXIT) ? TEXT_YELLOW : TEXT_WHITE);
        snprintf(line, sizeof(line), " %s SHUTDOWN PS2", (cursor == D_SHUTDOWN) ? ">" : " ");
        text_write_line(&menu_tex, 9, line, (cursor == D_SHUTDOWN) ? TEXT_RED : TEXT_WHITE);
    }
    memset(&menu_tex.pixels[13 * TEXT_LINE_HEIGHT * TEXT_TEX_WIDTH], 0, TEXT_LINE_HEIGHT * TEXT_TEX_WIDTH * sizeof(u32));
    if (reset_flash_frames > 0) {
        text_write_line(&menu_tex, 13, (tab == TAB_MISC) ? "    Misc Defaults Restored!" : "    Debug Defaults Restored!", TEXT_GREEN);
    } else if (tab == TAB_MISC) {
        text_write_line(&menu_tex, 13, " [X] OK   [O] EXIT   [^] Misc Defaults", TEXT_WHITE);
    } else if (tab == TAB_DEBUG) {
        text_write_line(&menu_tex, 13, " [X] OK   [O] EXIT  [^] Debug Defaults", TEXT_WHITE);
    } else {
        text_write_line(&menu_tex, 13, "   [X] OK     [O] EXIT", TEXT_WHITE);
    }
    text_dirty = 0;
}
static void draw_mk64_frame(float x, float y, float w, float h) {
    GsState st;
    GsVertex a, b;
    float bd = gs_scale_y * 2.0f;
    if (bd < 2.0f) bd = 2.0f;
    memset(&st, 0, sizeof(st));
    st.zbuf = gs_zbuf_value(1);
    st.scissor = GS_SETREG_SCISSOR(0, GS_WIDTH - 1, 0, GS_HEIGHT - 1);
    st.test = GS_SETREG_TEST(0, 0, 0, 0, 0, 0, 1, 1);
    st.alpha = GS_SETREG_ALPHA(0, 1, 0, 1, 0);
    st.prim = 1 << 6;
    gs_apply_state(&st);
    memset(&a, 0, sizeof(a));
    a.fog = 0xFF;
    a.z = 0xFFFF;
    b = a;
    a.x = x - bd * 2; a.y = y - bd * 2; b.x = x + w + bd * 2; b.y = y + h + bd * 2;
    a.r = b.r = 0xF8; a.g = b.g = 0xC8; a.b = b.b = 0x20; a.a = b.a = 0x80;
    gs_sprite(&a, &b);
    a.x = x - bd; a.y = y - bd; b.x = x + w + bd; b.y = y + h + bd;
    a.r = b.r = 0x10; a.g = b.g = 0x18; a.b = b.b = 0x38; a.a = b.a = 0x80;
    gs_sprite(&a, &b);
    a.x = x; a.y = y; b.x = x + w; b.y = y + h;
    a.r = b.r = 0x08; a.g = b.g = 0x10; a.b = b.b = 0x28; a.a = b.a = 0x74;
    gs_sprite(&a, &b);
}

static void ps2_draw_overlay_checkered_flag(float bx, float by, float bw, float bh) {
    static u32 phase = 0;
    const int cols = 8, rows = 5;
    float cw = (bw * 0.88f) / (float) cols;
    float ch = (bh * 0.78f) / (float) rows;
    float ox = bx + (bw - cw * cols) * 0.5f;
    float oy = by + (bh - ch * rows) * 0.5f;
    GsState st;
    int r, c;
    phase += 3;
    memset(&st, 0, sizeof(st));
    st.zbuf = gs_zbuf_value(1);
    st.scissor = GS_SETREG_SCISSOR(0, GS_WIDTH - 1, 0, GS_HEIGHT - 1);
    st.test = GS_SETREG_TEST(0, 0, 0, 0, 0, 0, 1, 1);
    st.alpha = GS_SETREG_ALPHA(0, 1, 0, 1, 0);
    st.prim = 3 | (1 << 3) | (1 << 6);
    st.textured = 0;
    gs_apply_state(&st);
    for (r = 0; r < rows; r++) {
        for (c = 0; c < cols; c++) {
            float x0 = ox + c * cw, x1 = x0 + cw;
            float y0 = oy + r * ch, y1 = y0 + ch;
            float w00 = sinf((float) (c * 24 + r * 14 + phase) * 0.04f) * (ch * 0.22f);
            float w10 = sinf((float) ((c + 1) * 24 + r * 14 + phase) * 0.04f) * (ch * 0.22f);
            float w01 = sinf((float) (c * 24 + (r + 1) * 14 + phase) * 0.04f) * (ch * 0.22f);
            float w11 = sinf((float) ((c + 1) * 24 + (r + 1) * 14 + phase) * 0.04f) * (ch * 0.22f);
            int white = ((r + c) & 1) == 0;
            u8 base = white ? 215 : 28;
            GsVertex v00, v10, v01, v11;
            memset(&v00, 0, sizeof(v00));
            v00.fog = 0xFF; v00.q = 1.0f; v00.z = 0xFFFF; v00.a = 0x24;
            v10 = v01 = v11 = v00;
            v00.x = x0 + w00 * 0.4f; v00.y = y0 + w00;
            v10.x = x1 + w10 * 0.4f; v10.y = y0 + w10;
            v01.x = x0 + w01 * 0.4f; v01.y = y1 + w01;
            v11.x = x1 + w11 * 0.4f; v11.y = y1 + w11;
            {
                int s00 = (int) base + (int) (w00 * 3.0f);
                int s10 = (int) base + (int) (w10 * 3.0f);
                int s01 = (int) base + (int) (w01 * 3.0f);
                int s11 = (int) base + (int) (w11 * 3.0f);
                v00.r = v00.g = v00.b = (u8) (s00 < 10 ? 10 : (s00 > 245 ? 245 : s00));
                v10.r = v10.g = v10.b = (u8) (s10 < 10 ? 10 : (s10 > 245 ? 245 : s10));
                v01.r = v01.g = v01.b = (u8) (s01 < 10 ? 10 : (s01 > 245 ? 245 : s01));
                v11.r = v11.g = v11.b = (u8) (s11 < 10 ? 10 : (s11 > 245 ? 245 : s11));
            }
            gs_triangle(&v00, &v10, &v01);
            gs_triangle(&v10, &v11, &v01);
        }
    }
    st.prim = 1 << 6;
    gs_apply_state(&st);
    {
        GsVertex sa, sb;
        memset(&sa, 0, sizeof(sa));
        sa.fog = 0xFF; sa.z = 0xFFFF; sa.x = bx; sa.y = by; sa.r = 0x06; sa.g = 0x0C; sa.b = 0x1E; sa.a = 0x44;
        sb = sa; sb.x = bx + bw; sb.y = by + bh;
        gs_sprite(&sa, &sb);
    }
}

void ps2_video_menu_draw(void) {
    int lines = 15;
    float sx, sy, bw, bh, x, y;
    GsState st;
    GsVertex a, b;

    if ((!menu_open || screenshot_hide) && !(boot_stamp_frames > 0 || show_build_hash)) return;
    if (text_dirty || !tex_initialized) refresh_menu_text();
    if (menu_tex.upload_pending) {
        gs_upload_texture(menu_tex.vram / 256, TEXT_TEX_WIDTH / 64, menu_tex.pixels, TEXT_TEX_WIDTH, TEXT_TEX_HEIGHT);
        menu_tex.upload_pending = 0;
    }
    if (!menu_open || screenshot_hide) {
        sy = gs_scale_y; if (sy < 1.0f) sy = 1.0f;
        sx = sy * (gs_scale_x / gs_scale_y);
        if (mk64_widescreen) sx /= ((16.0f / 9.0f) / (4.0f / 3.0f));
        memset(&st, 0, sizeof(st));
        st.zbuf = gs_zbuf_value(1);
        st.scissor = GS_SETREG_SCISSOR(0, GS_WIDTH - 1, 0, GS_HEIGHT - 1);
        st.test = GS_SETREG_TEST(1, 5, 0x40, 0, 0, 0, 1, 1);
        st.tex0 = GS_SETREG_TEX0(menu_tex.vram / 256, TEXT_TEX_WIDTH / 64, GS_PSM_CT32, 8, TEXT_GS_HEIGHT_LOG2, 1, 1, 0, 0, 0, 0, 0);
        st.tex1 = GS_SETREG_TEX1(0, 0, 0, 0, 0, 0, 0);
        st.clamp = GS_SETREG_CLAMP(1, 1, 0, 0, 0, 0);
        st.prim = 1 << 4;
        st.textured = 1;
        gs_apply_state(&st);
        memset(&a, 0, sizeof(a));
        a.fog = 0xFF; a.z = 0xFFFF; a.x = 16.0f; a.y = (float) GS_HEIGHT - (float) TEXT_LINE_HEIGHT * sy - 16.0f; a.q = 1.0f; a.a = 0x80;
        b = a; b.x = a.x + (float) TEXT_TEX_WIDTH * sx; b.y = a.y + (float) TEXT_LINE_HEIGHT * sy;
        b.s = 1.0f; b.t = (float) TEXT_LINE_HEIGHT / (float) (1 << TEXT_GS_HEIGHT_LOG2);
        gs_sprite(&a, &b);
        return;
    }

    sx = (GS_WIDTH <= 320) ? 1.0f : ((GS_WIDTH <= 960) ? 2.0f : ((GS_WIDTH <= 1280) ? 3.0f : 4.0f));
    sy = (GS_HEIGHT <= 240) ? 1.0f : ((GS_HEIGHT <= 540) ? 2.0f : 3.0f);
    bw = 264.0f * sx;
    bh = (float) (lines * TEXT_LINE_HEIGHT) * sy + 8.0f * sy;
    x = ((float) GS_WIDTH - bw) * 0.5f;
    y = ((float) GS_HEIGHT - bh) * 0.5f;

    draw_mk64_frame(x, y, bw, bh);
    if (menu_theme == 1) {
        ps2_draw_overlay_checkered_flag(x, y, bw, bh);
    }

    memset(&st, 0, sizeof(st));
    st.zbuf = gs_zbuf_value(1);
    st.scissor = GS_SETREG_SCISSOR(0, GS_WIDTH - 1, 0, GS_HEIGHT - 1);
    st.test = GS_SETREG_TEST(1, 5, 0x40, 0, 0, 0, 1, 1);
    st.tex0 = GS_SETREG_TEX0(menu_tex.vram / 256, TEXT_TEX_WIDTH / 64, GS_PSM_CT32, 8, TEXT_GS_HEIGHT_LOG2, 1, 1, 0, 0, 0, 0, 0);
    st.tex1 = GS_SETREG_TEX1(0, 0, 0, 0, 0, 0, 0);
    st.clamp = GS_SETREG_CLAMP(1, 1, 0, 0, 0, 0);
    st.prim = 1 << 4;
    st.textured = 1;
    gs_apply_state(&st);

    memset(&a, 0, sizeof(a));
    a.fog = 0xFF; a.z = 0xFFFF; a.x = x + 4.0f * sx; a.y = y + 4.0f * sy; a.q = 1.0f; a.a = 0x80;
    b = a; b.x = a.x + (float) TEXT_TEX_WIDTH * sx; b.y = a.y + (float) (lines * TEXT_LINE_HEIGHT) * sy;
    b.s = 1.0f; b.t = (float) (lines * TEXT_LINE_HEIGHT) / (float) (1 << TEXT_GS_HEIGHT_LOG2);
    gs_sprite(&a, &b);
    gs_invalidate_state();
}
/*
 * Standalone Boot Splash & Pre-Game Resolution Selector (Module 1).
 *
 * Runs inside hilo5_bucle_juego right after inicializar_renderizado() +
 * leer_mandos(), where the VBlank flip thread is active and gs_begin_frame() /
 * gs_end_frame(0) work natively. Locked to 480i (640x448 256-color PSM_T8)
 * for 5 seconds (300 frames); holding Cross/Square/Circle/Triangle sets the
 * resolution for the game to load afterwards without changing splash mode.
 */
void ps2_boot_splash_run(void)
{
    extern void *ps2_rom_take_splash(u32 *out_size);
    volatile u32 *skip_flag = (volatile u32 *) 0x00080000;
    const u32 tex_vram = 0x2A0000u, clut_vram = 0x2E6000u;
    u32 raw_size = 0;
    u8 *raw = (u8 *) ps2_rom_take_splash(&raw_size);
    u32 w, h, y0;
    int frame, chosen_mode = -1, last_drawn_mode = -2, banner_hold = 0;
    int saved_boot_mode = gs_get_video_mode();
    const char *label = NULL;

    if (*skip_flag == 0x534B4950u) {
        *skip_flag = 0;
        if (raw != NULL) free(raw);
        s_splash_finished = 1;
        return;
    }

    if (raw == NULL || raw_size < 1040u || memcmp(raw, "MK64SPL8", 8) != 0) {
        if (raw != NULL) free(raw);
        s_splash_finished = 1;
        return;
    }
    w = *(const u32 *) (raw + 8);
    h = *(const u32 *) (raw + 12);
    if (w != 640u || h != 448u || raw_size < 1040u + w * h) {
        free(raw);
        s_splash_finished = 1;
        return;
    }

    /* Always switch GS into 480i for the boot splash, regardless of GS_VIDEO_MODE or VIDEO.CFG. */
    if (saved_boot_mode != GS_VIDEO_480I) {
        gs_request_video_mode(GS_VIDEO_480I);
        gs_apply_pending_video_mode();
    }

    /* Upload CLUT + 4x112-row strips via native gs_begin_frame / gs_end_frame(0). */
    gs_begin_frame();
    gs_upload_image(clut_vram / 256u, 1u, GS_PSM_CT32, 0u, 0u, raw + 16, 16u, 16u, 1024u);
    gs_end_frame(0);

    for (y0 = 0; y0 < h; y0 += 112u) {
        u32 rows = (h - y0 > 112u) ? 112u : (h - y0);
        gs_begin_frame();
        gs_upload_image(tex_vram / 256u, w / 64u, GS_PSM_T8, 0u, y0,
                        raw + 1040u + y0 * w, w, rows, w * rows);
        gs_end_frame(0);
    }
    free(raw);

    /* Display in 480i for 300 VBlank frames (~5.0 s at 60 Hz). */
    for (frame = 0; frame < 300 || banner_hold > 0; frame++) {
        extern void alimentar_perro_guardian(void);
        const PS2InputDevice *dev;
        alimentar_perro_guardian();
        u32 btns;
        GsState st;
        GsVertex tl, br;

        ps2_read_controllers();
        dev = ps2_get_input_device(0);
        btns = (dev != NULL) ? (u32) dev->raw_buttons : 0u;

        if (btns & (PAD_CROSS | PAD_SQUARE | PAD_CIRCLE | PAD_TRIANGLE)) {
            int next_mode = -1;
            const char *next_label = NULL;
            if (btns & PAD_CROSS)         { next_mode = GS_VIDEO_480I;  next_label = "NEXT MODE: 480I"; }
            else if (btns & PAD_SQUARE)   { next_mode = GS_VIDEO_480P;  next_label = "NEXT MODE: 480P"; }
            else if (btns & PAD_CIRCLE)   { next_mode = GS_VIDEO_720P;  next_label = "NEXT MODE: 720P"; }
            else if (btns & PAD_TRIANGLE) { next_mode = GS_VIDEO_1080I; next_label = "NEXT MODE: 1080I"; }

            if (next_mode >= 0 && next_mode != chosen_mode) {
                chosen_mode = next_mode;
                label = next_label;
                s_boot_mode_overridden = 1;
                gs_request_video_mode(chosen_mode);
            }
            if (banner_hold < 30) banner_hold = 30;
        } else if (banner_hold > 0) {
            banner_hold--;
        }

        gs_begin_frame();
        memset(&st, 0, sizeof(st));
        st.test = GS_SETREG_TEST(0, 0, 0, 0, 0, 0, 1, 1);
        st.alpha = GS_SETREG_ALPHA(0, 1, 0, 1, 0);
        st.zbuf = gs_zbuf_value(0);
        st.tex0 = GS_SETREG_TEX0(tex_vram / 256u, w / 64u, GS_PSM_T8,
                                 10u, 9u, 0u, 1u, clut_vram / 256u, GS_PSM_CT32, 0u, 0u, 1u);
        st.tex1 = GS_SETREG_TEX1(1, 0, 1, 1, 0, 0, 0);
        st.clamp = GS_SETREG_CLAMP(2, 2, 0, w - 1u, 0, h - 1u);
        st.scissor = GS_SETREG_SCISSOR(0, GS_WIDTH - 1, 0, GS_HEIGHT - 1);
        st.prim = 1 << 4;
        st.textured = 1;
        gs_apply_state(&st);

        memset(&tl, 0, sizeof(tl));
        memset(&br, 0, sizeof(br));
        tl.x = 0.0f; tl.y = 0.0f; tl.s = 0.0f; tl.t = 0.0f; tl.q = 1.0f;
        tl.r = tl.g = tl.b = tl.a = 0x80; tl.fog = 0xFF;
        br.x = (float) GS_WIDTH; br.y = (float) GS_HEIGHT;
        br.s = (float) w / 1024.0f; br.t = (float) h / 512.0f; br.q = 1.0f;
        br.r = br.g = br.b = br.a = 0x80; br.fog = 0xFF;
        gs_sprite(&tl, &br);

        if (chosen_mode >= 0 && label != NULL) {
            float bw = (float) TEXT_TEX_WIDTH, bh = 24.0f;
            float bx = ((float) GS_WIDTH - bw) * 0.5f, by = ((float) GS_HEIGHT - bh) * 0.5f;
            if (chosen_mode != last_drawn_mode) {
                int pad = (TEXT_COLUMNS - (int) strlen(label)) / 2;
                char centered[64];
                if (pad < 0) pad = 0;
                memset(centered, ' ', pad);
                strncpy(centered + pad, label, sizeof(centered) - pad - 1);
                centered[sizeof(centered) - 1] = '\0';
                menu_tex.vram = gs_vram_video_menu();
                text_clear(&menu_tex);
                text_write_line(&menu_tex, 1, centered, TEXT_YELLOW);
                last_drawn_mode = chosen_mode;
            }
            if (menu_tex.upload_pending) {
                gs_upload_texture(menu_tex.vram / 256, TEXT_TEX_WIDTH / 64, menu_tex.pixels, TEXT_TEX_WIDTH, TEXT_TEX_HEIGHT);
                menu_tex.upload_pending = 0;
            }
            gs_fill_rect((int) bx, (int) by, (int) (bx + bw), (int) (by + bh), 0, 0, 0);
            texto_dibujar(&menu_tex, bx, by, 2);
        }
        gs_end_frame(0);
    }

    s_splash_finished = 1;
    if (chosen_mode < 0 && saved_boot_mode != GS_VIDEO_480I) {
        gs_request_video_mode(saved_boot_mode);
        gs_apply_pending_video_mode();
    }
    tex_initialized = 0;
    text_dirty = 1;
}

