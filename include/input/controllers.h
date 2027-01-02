#ifndef INPUT_CONTROLLERS_H
#define INPUT_CONTROLLERS_H

#include <ultra64.h>
#include <PR/os.h>

typedef enum {
    INPUT_CONTEXT_GAMEPLAY = 0,
    INPUT_CONTEXT_MENU     = 1
} InputContext;

InputContext input_get_context(void);

typedef enum {
    ACTION_ACCELERATE = 0,
    ACTION_BRAKE,
    ACTION_DRIFT,
    ACTION_USE_ITEM,
    ACTION_HORN,
    ACTION_REARVIEW,
    ACTION_CAMERA_TOGGLE,
    ACTION_CAMERA_ZOOM_IN,
    ACTION_CAMERA_ZOOM_OUT,
    ACTION_CAMERA_VIEW,
    ACTION_CAMERA_RESET,
    ACTION_CAMERA_DETAIL,
    ACTION_HUD_TOGGLE,
    ACTION_HUD_PREV,
    ACTION_MUSIC_VOLUME,
    ACTION_PAUSE,
    ACTION_MENU_CONFIRM,
    ACTION_MENU_CANCEL,
    ACTION_COUNT
} GameInputAction;

typedef struct {
    u8 connected;
    u8 is_analog;
    u8 has_rumble;
    u8 pademu_active; /* 1 when OPL/external pademu USB/Bluetooth driver is active */
    u16 raw_buttons;
    u16 prev_raw_buttons;
    s8 stick_x;
    s8 stick_y;
    s8 rstick_x;
    s8 rstick_y;
    s8 prev_rstick_x;
    s8 prev_rstick_y;
} PS2InputDevice;

void ps2_init_controllers(void);
void ps2_read_controllers(void);
const PS2InputDevice *ps2_get_input_device(int player);

/* Semantic action queries (device-agnostic across DS1, DS2, and pademu USB/BT) */
int input_action_held(int player, GameInputAction action);
int input_action_pressed(int player, GameInputAction action);
int input_consume_item_action(int player);
int input_consume_horn_action(int player);
int input_action_released(int player, GameInputAction action);
int input_any_pressed(int player);
u16 input_get_binding(int player, GameInputAction action);
void input_set_binding(int player, GameInputAction action, u16 pad_mask);
void input_reset_default_bindings(int player);

#endif
