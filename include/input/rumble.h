#ifndef INPUT_RUMBLE_H
#define INPUT_RUMBLE_H

#include <ultra64.h>
#include <game/estructuras_comunes.h>

/* Compute DualShock small (0/1) and large (0..255) motor intensities from active player effects. */
void ps2_update_rumble(u8 small_motor[MAXCONTROLLERS], u8 large_motor[MAXCONTROLLERS]);

/* Trigger a one-shot kart collision rumble impulse. */
void ps2_trigger_collision_rumble(Jugador *player);

#endif

void ps2_trigger_test_rumble(void);
