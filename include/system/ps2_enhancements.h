#ifndef PS2_ENHANCEMENTS_H
#define PS2_ENHANCEMENTS_H

/*
 * Central PS2 Enhancement & Video Configuration Registry (SpaghettiKart-style).
 * All runtime feature flags live here so gameplay, actor, UI, and audio modules
 * never scatter inline `extern int ps2_misc_*` declarations across .inc.c files.
 */

/* Video & Widescreen Layout */
extern int mk64_widescreen;
extern int smk64_menu_ws_centered;
extern int ps2_perf_bg_transp;

/* Gameplay & QoL Enhancements (configured via PS2 OSD [MISC] tab & MC0 save) */
extern int ps2_misc_auto_hold_item;
extern int ps2_misc_auto_accel;
extern int ps2_misc_rear_view;
extern int ps2_misc_rumble;
extern int ps2_misc_speed_mph;
extern int ps2_misc_fast_roulette;
extern int ps2_misc_no_rubberband;
extern int ps2_misc_disable_lod;
extern int ps2_misc_shell_behaviour;
extern int ps2_misc_mirror_mode;
extern int ps2_misc_200cc;
extern int ps2_misc_all_cup;
extern int ps2_misc_mk8_horn;

/* Enhancement helpers */
void ps2_enhancements_reset_misc(void);
void ps2_enhancements_reset_debug(void);
int ps2_get_start_screen_mode(void);

#endif /* PS2_ENHANCEMENTS_H */
