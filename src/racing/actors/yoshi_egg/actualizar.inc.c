#include <racing/actors.h>

void update_actor_yoshi_egg(struct YoshiValleyEgg* egg) {
    egg->rot_camino += 0x5B;
    egg->pos[0] = egg->centro_camino[0] + (senos(egg->rot_camino) * egg->radio_camino);
    egg->pos[2] = egg->centro_camino[2] + (coss(egg->rot_camino) * egg->radio_camino);
    if ((egg->flags & 0x400) != 0) {
        egg->centro_camino[1] -= 0.12;
        if (egg->centro_camino[1] < -3.0f) {
            egg->centro_camino[1] = -3.0f;
        }
        egg->pos[1] += egg->centro_camino[1];
        if (egg->pos[1] < 0.0f) {
            egg->pos[1] = 0.0f;
            egg->centro_camino[1] = 0.0f;
            egg->flags &= ~(1 << 10);
        }
        egg->rot_egg -= GRADOS(7);
    }
    egg->rot_egg -= GRADOS(3);
}
