#include "system/ps2_enhancements.h"
#include <kernel.h>
#include <libpad.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <string.h>
#include <ultra64.h>
#include <PR/os.h>
#include "system/ps2_system.h"
#include "input/controllers.h"
#include "input/multitap.h"
#include "input/rumble.h"
#include "graphics/f3dex_interpreter.h"
#include "graphics/ps2_video_menu.h"
#include "debug/test_scripts.h"
#ifdef SMK64_MEDIDOR
#include "debug/perf_meter.h"
#endif

extern s32 estado_juego;
enum { PORT_CLOSED, PORT_WAIT_STABLE, PORT_WAIT_MODE, PORT_WAIT_ACTUATORS, PORT_READY };

static char s_pad_dma_buf[PS2_PAD_PORTS][PS2_MULTITAP_SLOTS][256] __attribute__((aligned(64)));
static u8 s_connector_state[PS2_PAD_PORTS][PS2_MULTITAP_SLOTS];
static u8 s_mode_retries[PS2_PAD_PORTS][PS2_MULTITAP_SLOTS];
static u8 s_has_actuators[PS2_PAD_PORTS][PS2_MULTITAP_SLOTS];
static u8 s_sent_actuators[PS2_PAD_PORTS][PS2_MULTITAP_SLOTS][2];
static PS2InputDevice s_devices[MAXCONTROLLERS];
static u8 s_item_gate_cd[MAXCONTROLLERS], s_horn_gate_cd[MAXCONTROLLERS];
static OSContPad s_pads[MAXCONTROLLERS];
static int s_pads_initialized, s_padman_ok;
u8 __osContLastCmd, __osMaxControllers = MAXCONTROLLERS;

#define STICK_CENTER   128
#define STICK_DEADZONE 24
#define N64_STICK_MAX  80

static s8 convert_axis(u8 raw_axis) {
    int v = (int)raw_axis - STICK_CENTER, sign = (v < 0) ? -1 : 1;
    v *= sign;
    if (v < STICK_DEADZONE) return 0;
    v = (v - STICK_DEADZONE) * N64_STICK_MAX / (127 - STICK_DEADZONE);
    return (s8)((v > N64_STICK_MAX ? N64_STICK_MAX : v) * sign);
}

static u16 s_action_bindings[MAXCONTROLLERS][ACTION_COUNT];
static int s_bindings_inited = 0;

void input_reset_default_bindings(int player) {
    if (player < 0 || player >= MAXCONTROLLERS) return;
    memset(s_action_bindings[player], 0, sizeof(s_action_bindings[player]));
    s_action_bindings[player][ACTION_ACCELERATE] = PAD_CROSS;
    s_action_bindings[player][ACTION_BRAKE]      = PAD_SQUARE;
    s_action_bindings[player][ACTION_DRIFT]      = PAD_R1;
    s_action_bindings[player][ACTION_USE_ITEM]   = PAD_L1 | PAD_L2 | PAD_R2 | PAD_CIRCLE;
    s_action_bindings[player][ACTION_HORN]       = PAD_L1 | PAD_L2 | PAD_R2 | PAD_CIRCLE;
    s_action_bindings[player][ACTION_REARVIEW]   = PAD_TRIANGLE;
    s_action_bindings[player][ACTION_MUSIC_VOLUME]  = 0;
    s_action_bindings[player][ACTION_PAUSE]         = PAD_START;
    s_action_bindings[player][ACTION_CAMERA_ZOOM_IN]  = 0;
    s_action_bindings[player][ACTION_CAMERA_ZOOM_OUT] = 0;
    s_action_bindings[player][ACTION_CAMERA_VIEW]     = 0;
    s_action_bindings[player][ACTION_CAMERA_RESET]  = 0;
    s_action_bindings[player][ACTION_CAMERA_DETAIL] = 0;
    s_action_bindings[player][ACTION_MENU_CONFIRM]  = PAD_CROSS | PAD_START;
    s_action_bindings[player][ACTION_MENU_CANCEL]   = PAD_CIRCLE;
}

static void ensure_bindings_init(void) {
    int p;
    if (s_bindings_inited) return;
    for (p = 0; p < MAXCONTROLLERS; p++) input_reset_default_bindings(p);
    s_bindings_inited = 1;
}

u16 input_get_binding(int player, GameInputAction action) {
    ensure_bindings_init();
    if (player < 0 || player >= MAXCONTROLLERS || action < 0 || action >= ACTION_COUNT) return 0;
    if (action == ACTION_REARVIEW) return ps2_misc_rear_view ? s_action_bindings[player][ACTION_REARVIEW] : 0;
    if ((action == ACTION_USE_ITEM || action == ACTION_HORN) && !ps2_misc_rear_view) {
        return s_action_bindings[player][action] | s_action_bindings[player][ACTION_REARVIEW];
    }
    return s_action_bindings[player][action];
}

void input_set_binding(int player, GameInputAction action, u16 pad_mask) {
    ensure_bindings_init();
    if (player < 0 || player >= MAXCONTROLLERS || action < 0 || action >= ACTION_COUNT) return;
    s_action_bindings[player][action] = pad_mask;
}

static u16 action_button_mask(int player, GameInputAction action) {
    return input_get_binding(player, action);
}

const PS2InputDevice *ps2_get_input_device(int player) {
    return (player >= 0 && player < MAXCONTROLLERS) ? &s_devices[player] : NULL;
}

InputContext input_get_context(void) {
    extern s32 estado_juego, estado_carrera;
    extern s16 juego_en_pausa;
    if (juego_en_pausa != 0 || estado_juego != 4 || estado_carrera >= 4) return INPUT_CONTEXT_MENU;
    return INPUT_CONTEXT_GAMEPLAY;
}

static inline int input_action_allowed_in_context(GameInputAction action, InputContext ctx) {
    if (action == ACTION_PAUSE) return 1;
    if (action >= ACTION_MENU_CONFIRM) return (ctx == INPUT_CONTEXT_MENU);
    return (ctx == INPUT_CONTEXT_GAMEPLAY);
}

static int action_raw_active(const PS2InputDevice *d, u16 raw, s8 rx, s8 ry, GameInputAction action) {
    if (action == ACTION_CAMERA_ZOOM_IN) return (ry < -40);
    if (action == ACTION_CAMERA_ZOOM_OUT) return (ry > 40);
    if (action == ACTION_CAMERA_TOGGLE) return (ry < -40) || (ry > 40);
    if (action == ACTION_HUD_TOGGLE) return (rx > 40);
    if (action == ACTION_HUD_PREV) return (rx < -40);
    if (action == ACTION_MUSIC_VOLUME) return 0;
    return (raw & action_button_mask((int)(d - s_devices), action)) != 0;
}

int input_action_held(int player, GameInputAction action) {
    const PS2InputDevice *d;
    if (player < 0 || player >= MAXCONTROLLERS || !s_devices[player].connected) return 0;
    if (!input_action_allowed_in_context(action, input_get_context())) return 0;
    d = &s_devices[player];
    return action_raw_active(d, d->raw_buttons, d->rstick_x, d->rstick_y, action);
}

int input_action_pressed(int player, GameInputAction action) {
    const PS2InputDevice *d;
    if (player < 0 || player >= MAXCONTROLLERS || !s_devices[player].connected) return 0;
    if (!input_action_allowed_in_context(action, input_get_context())) return 0;
    d = &s_devices[player];
    return action_raw_active(d, d->raw_buttons, d->rstick_x, d->rstick_y, action) &&
           !action_raw_active(d, d->prev_raw_buttons, d->prev_rstick_x, d->prev_rstick_y, action);
}

int input_consume_item_action(int player) {
    if (player < 0 || player >= MAXCONTROLLERS || s_item_gate_cd[player] > 0) return 0;
    if (input_action_pressed(player, ACTION_USE_ITEM)) { s_item_gate_cd[player] = 3; s_horn_gate_cd[player] = 15; return 1; }
    return 0;
}
int input_consume_horn_action(int player) {
    if (player < 0 || player >= MAXCONTROLLERS || s_horn_gate_cd[player] > 0 || s_item_gate_cd[player] > 0) return 0;
    if (input_action_pressed(player, ACTION_HORN)) { s_horn_gate_cd[player] = 15; return 1; }
    return 0;
}
int input_any_pressed(int player) {
    if (player < 0 || player >= MAXCONTROLLERS || !s_devices[player].connected) return 0;
    return (s_devices[player].raw_buttons & ~s_devices[player].prev_raw_buttons) != 0;
}

int input_action_released(int player, GameInputAction action) {
    u16 m;
    if (player < 0 || player >= MAXCONTROLLERS || !s_devices[player].connected) return 0;
    m = action_button_mask(player, action);
    return ((~s_devices[player].raw_buttons & s_devices[player].prev_raw_buttons) & m) != 0;
}

static void build_legacy_n64_pad(const PS2InputDevice *dev, OSContPad *out) {
    u16 b = dev->raw_buttons, n = 0;
    s8 sx = dev->stick_x, sy = dev->stick_y;
    if (b & PAD_CROSS) n |= A_BUTTON;
    if (b & PAD_SQUARE) n |= B_BUTTON;
    if (estado_juego == 4) {
        /* Gameplay actions use semantic GameInputAction queries; keep OSContPad free of Z_TRIG/R_TRIG duplicates */
    } else {
        if (b & (PAD_CIRCLE | PAD_L2 | PAD_R2)) n |= B_BUTTON;
        if (b & PAD_L1) n |= L_TRIG;
        if (b & PAD_R1) n |= R_TRIG;
    }
    if (b & PAD_START) n |= START_BUTTON;
    if (b & PAD_UP)    n |= U_JPAD;
    if (b & PAD_DOWN)  n |= D_JPAD;
    if (b & PAD_LEFT)  n |= L_JPAD;
    if (b & PAD_RIGHT) n |= R_JPAD;
    if (sx == 0 && sy == 0) {
        if (b & PAD_LEFT)  sx = -N64_STICK_MAX;
        if (b & PAD_RIGHT) sx = N64_STICK_MAX;
        if (b & PAD_UP)    sy = N64_STICK_MAX;
        if (b & PAD_DOWN)  sy = -N64_STICK_MAX;
    }
    out->button = n; out->stick_x = sx; out->stick_y = sy; out->errno = 0;
}

static void open_connectors(void) {
    int port, slot;
    for (port = 0; port < PS2_PAD_PORTS; port++) {
        int slots = ps2_multitap_connected(port) ? PS2_MULTITAP_SLOTS : 1;
        for (slot = 0; slot < PS2_MULTITAP_SLOTS; slot++) {
            int is_open = s_connector_state[port][slot] != PORT_CLOSED;
            if (slot < slots && !is_open) {
                if (padPortOpen(port, slot, s_pad_dma_buf[port][slot])) s_connector_state[port][slot] = PORT_WAIT_STABLE;
            } else if (slot >= slots && is_open) {
                padPortClose(port, slot); s_connector_state[port][slot] = PORT_CLOSED;
            }
        }
    }
}

void ps2_init_controllers(void) {
    if (s_pads_initialized) return;
    s_padman_ok = ps2_load_pad_modules();
    if (s_padman_ok && padInit(0) != 1) s_padman_ok = 0;
    if (s_padman_ok) { ps2_init_multitap(); open_connectors(); }
    memset(s_devices, 0, sizeof(s_devices));
    memset(s_pads, 0, sizeof(s_pads));
    s_pads_initialized = 1;
    inicializar_guiones_prueba();
}

static void prepare_actuators(int port, int slot) {
    static const char align[6] = { 0, 1, 0xff, 0xff, 0xff, 0xff };
    s_has_actuators[port][slot] = 1;
    s_sent_actuators[port][slot][0] = s_sent_actuators[port][slot][1] = 0;
    if (!ps2_is_pademu_active()) {
        if (padInfoAct(port, slot, -1, 0) == 0 && s_mode_retries[port][slot] < 30) {
            s_mode_retries[port][slot]++;
            s_connector_state[port][slot] = PORT_WAIT_MODE;
            return;
        }
        if (padSetActAlign(port, slot, align) == 1) {
            s_connector_state[port][slot] = PORT_WAIT_ACTUATORS;
            s_mode_retries[port][slot] = 0;
            return;
        }
    }
    s_mode_retries[port][slot] = 0;
    s_connector_state[port][slot] = PORT_READY;
}

static int poll_connector(int port, int slot, PS2InputDevice *dev, OSContPad *out) {
    struct padButtonStatus buttons;
    u8 *st = &s_connector_state[port][slot];
    int status, id, is_analog;
    out->button = 0; out->stick_x = 0; out->stick_y = 0; out->errno = CONT_NO_RESPONSE_ERROR;
    if (*st == PORT_CLOSED) { dev->connected = 0; return 0; }
    status = padGetState(port, slot);
    if (status == PAD_STATE_DISCONN) { *st = PORT_WAIT_STABLE; s_has_actuators[port][slot] = 0; dev->connected = 0; return 0; }
    if (status != PAD_STATE_STABLE && status != PAD_STATE_FINDCTP1) return 0;
    if (*st == PORT_WAIT_STABLE) {
        if (padGetReqState(port, slot) == PAD_RSTAT_BUSY) return 0;
        if (!ps2_is_pademu_active()) {
            int cur_id = padInfoMode(port, slot, PAD_MODECURID, 0);
            int modes = padInfoMode(port, slot, PAD_MODETABLE, -1);
            if (cur_id == 0 && modes == 0 && s_mode_retries[port][slot] < 30) {
                s_mode_retries[port][slot]++;
                return 0;
            }
            if (cur_id != PAD_TYPE_DUALSHOCK && modes > 0 && padSetMainMode(port, slot, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK) == 1) {
                *st = PORT_WAIT_MODE; s_mode_retries[port][slot] = 0; return 0;
            }
        }
        s_mode_retries[port][slot] = 0;
        prepare_actuators(port, slot); return 0;
    } else if (*st == PORT_WAIT_MODE) {
        if ((padGetReqState(port, slot) != PAD_RSTAT_BUSY && status == PAD_STATE_STABLE) || ++s_mode_retries[port][slot] > 45) {
            s_mode_retries[port][slot] = 0;
            prepare_actuators(port, slot);
        }
        return 0;
    } else if (*st == PORT_WAIT_ACTUATORS) {
        if (padGetReqState(port, slot) != PAD_RSTAT_BUSY || ++s_mode_retries[port][slot] > 30) {
            s_has_actuators[port][slot] = 1;
            s_mode_retries[port][slot] = 0;
            *st = PORT_READY;
        }
        return 0;
    }
    if (padRead(port, slot, &buttons) == 0) return 0;
    id = padInfoMode(port, slot, PAD_MODECURID, 0);
    is_analog = (id == PAD_TYPE_DUALSHOCK || id == PAD_TYPE_ANALOG || ps2_is_pademu_active());
    dev->connected = 1; dev->is_analog = (u8)is_analog; dev->has_rumble = s_has_actuators[port][slot]; dev->pademu_active = (u8)ps2_is_pademu_active();
    dev->prev_raw_buttons = dev->raw_buttons;
    dev->raw_buttons = (u16)(0xFFFFu ^ buttons.btns);
    dev->prev_rstick_x = dev->rstick_x;
    dev->prev_rstick_y = dev->rstick_y;
    dev->stick_x = is_analog ? convert_axis(buttons.ljoy_h) : 0; dev->stick_y = is_analog ? (s8)-convert_axis(buttons.ljoy_v) : 0;
    dev->rstick_x = is_analog ? convert_axis(buttons.rjoy_h) : 0; dev->rstick_y = is_analog ? (s8)-convert_axis(buttons.rjoy_v) : 0;
    build_legacy_n64_pad(dev, out);
    return 1;
}

static void update_actuators(int port, int slot, u8 small_motor, u8 large_motor) {
    char action[6] = { 0, 0, 0, 0, 0, 0 };
    u8 *sent = s_sent_actuators[port][slot];
    if (!s_has_actuators[port][slot] || s_connector_state[port][slot] != PORT_READY || (sent[0] == small_motor && sent[1] == large_motor)) return;
    action[0] = (char)small_motor; action[1] = (char)large_motor;
    if (padSetActDirect(port, slot, action) == 1) { sent[0] = small_motor; sent[1] = large_motor; }
}

void ps2_read_controllers(void) {
    int player;
    u8 vib_small[MAXCONTROLLERS], vib_large[MAXCONTROLLERS];
    if (s_padman_ok && ps2_poll_multitap()) open_connectors();
    ps2_update_rumble(vib_small, vib_large);
    for (player = 0; player < MAXCONTROLLERS; player++) {
        if (s_item_gate_cd[player] > 0) s_item_gate_cd[player]--;
        if (s_horn_gate_cd[player] > 0) s_horn_gate_cd[player]--;
        int port, slot;
        if (!ps2_player_connector(player, &port, &slot) || !poll_connector(port, slot, &s_devices[player], &s_pads[player])) {
            s_devices[player].connected = 0; s_devices[player].prev_raw_buttons = s_devices[player].raw_buttons; s_devices[player].raw_buttons = 0;
            memset(&s_pads[player], 0, sizeof(OSContPad)); s_pads[player].errno = CONT_NO_RESPONSE_ERROR; continue;
        }
        if (s_padman_ok) update_actuators(port, slot, vib_small[player], vib_large[player]);
#ifdef SMK64_MEDIDOR
        if (player == 0) medidor_entrada_mando(s_devices[0].raw_buttons);
#endif
    }
    ps2_video_menu_input(s_devices[0].raw_buttons);
    if (ps2_video_menu_is_open()) memset(&s_pads, 0, sizeof(s_pads));
    if (guion_prueba_activo()) avanzar_guion_prueba(s_pads);
}

s32 osContInit(OSMesgQueue *mq, u8 *bitpattern, OSContStatus *status_out) {
    int port; u8 bits = 0; (void)mq; ps2_init_controllers();
    for (port = 0; port < MAXCONTROLLERS; port++) {
        int p, r; memset(&status_out[port], 0, sizeof(OSContStatus));
        if ((s_padman_ok && ps2_player_connector(port, &p, &r) && s_connector_state[p][r] != PORT_CLOSED) || guion_prueba_activo()) {
            bits |= (u8)(1 << port); status_out[port].type = CONT_TYPE_NORMAL;
        } else status_out[port].errnum = CONT_NO_RESPONSE_ERROR;
    }
    *bitpattern = bits; return 0;
}

s32 osContStartReadData(OSMesgQueue *mq) { ps2_read_controllers(); if (mq != NULL) osSendMesg(mq, (OSMesg)0, OS_MESG_NOBLOCK); return 0; }
void osContGetReadData(OSContPad *data) { memcpy(data, s_pads, sizeof(s_pads)); }
