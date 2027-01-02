#include "system/ps2_enhancements.h"
#include <ultra64.h>
#include <string.h>
#include <game/macros.h>
#include <game/mk64.h>
#include <game/definiciones.h>
#include "system/main.h"
#include "racing/race_setup.h"
#include "input/rumble.h"
int ps2_misc_rumble_strength = 0;
static int s_boot_vroom_frames = 0;
static u8 s_boost_ticks[MAXCONTROLLERS], s_boost_sm[MAXCONTROLLERS], s_boost_lg[MAXCONTROLLERS];

/* Un golpe de vibracion: al activarse alguno de los efectos, los motores se encienden unos frames. */
typedef struct {
    u32 efectos;
    u8 large;
    u8 small;
    u8 frames;
} RumbleImpulse;

/* De mas fuerte a mas flojo: un golpe nuevo solo sustituye a otro si es al menos igual de fuerte. */
static const RumbleImpulse s_impulses[] = {
    { EFECTO_APLASTAMIENTO, 255, 1, 30 },
    { EFECTO_VUELCO_TERRENO | GOLPE_POR_EFECTO_ESTRELLA | EFECTO_ERROR_EXPLOSION, 255, 0, 28 },
    { EFECTO_GOLPE_RAYO, 200, 1, 24 },
    { EFECTO_TROMPO_BANANA | EFECTO_TROMPO_CONDUCIENDO | TEMPRANO_INICIO_TROMPO_EFECTO, 150, 0, 18 },
    { EFECTO_HONGO | IMPULSO_RAMPA_ASFALTO_EFECTO | IMPULSO_RAMPA_MADERA_EFECTO, 0, 1, 15 },
    { MINI_EFECTO_TURBO, 0, 1, 8 },
};

/* Aterrizaje tras un salto */
#define ATERRIZAJE_GRANDE 90
#define ATERRIZAJE_FRAMES 5

/* Choque con otro kart */
#define CHOQUE_GRANDE 170
#define CHOQUE_FRAMES 10

/* Fuera de la pista (pasto, arena o tierra de fuera, nieve blanda): vibracion suave mientras dure.
   Base mas un poco por cada rueda fuera. Por debajo de ~60 el motor large apenas gira. */
#define TERRENO_GRANDE_BASE 50
#define TERRENO_GRANDE_RUEDA 10
#define TERRENO_RAPIDEZ_MIN 1.0f

static u32 s_prev_effects[MAXCONTROLLERS];
static u8 s_large_strength[MAXCONTROLLERS];
static u8 s_small_strength[MAXCONTROLLERS];
static u8 s_frames_remaining[MAXCONTROLLERS];
static u8 choque_pendiente[MAXCONTROLLERS];
static u8 s_test_rumble_frames = 0;

void ps2_trigger_test_rumble(void)
{
    s_test_rumble_frames = 15;
}

void ps2_trigger_collision_rumble(Jugador *player)
{
    s32 indice = player - jugadores;

    if (indice >= 0 && indice < MAXCONTROLLERS) {
        choque_pendiente[indice] = 1;
    }
}

static void empezar_golpe(int player, u8 large, u8 small, u8 frames)
{
    if (s_frames_remaining[player] != 0 && large < s_large_strength[player]) {
        return;
    }
    s_large_strength[player] = large;
    s_small_strength[player] = small;
    s_frames_remaining[player] = frames;
}

static int es_fuera_pista(u8 superficie)
{
    switch (superficie) {
        case PASTO:
        case FUERA_PISTA_ARENA:
        case FUERA_PISTA_NIEVE:
        case FUERA_PISTA_TIERRA:
            return 1;
        default:
            return 0;
    }
}

static u8 vibracion_terreno(Jugador *j)
{
    s32 ruedas_fuera = 0;
    s32 i;

    if ((j->efectos & EFECTO_EN_EL_AIRE) || j->speed < TERRENO_RAPIDEZ_MIN) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        ruedas_fuera += es_fuera_pista(j->ruedas[i].tipo_superficie);
    }
    if (ruedas_fuera == 0) {
        return 0;
    }
    return TERRENO_GRANDE_BASE + ruedas_fuera * TERRENO_GRANDE_RUEDA;
}

static int vibracion_activa(void)
{
    /* Tras la carrera (resultados, repeticion de la meta) no vibra */
    return estado_juego == CARRERA && estado_carrera < HECHO_CARRERA && !juego_en_pausa && !modo_demo;
}

void ps2_update_rumble(u8 small[MAXCONTROLLERS], u8 large[MAXCONTROLLERS])
{
    int player;

    memset(small, 0, MAXCONTROLLERS);
    memset(large, 0, MAXCONTROLLERS);
    if (!ps2_misc_rumble) {
        s_test_rumble_frames = 0;
        return;
    }
    if (s_test_rumble_frames > 0) {
        s_test_rumble_frames--;
        small[0] = 1;
        large[0] = ps2_misc_rumble_strength ? 255 : 200;
        return;
    }
    if (s_boot_vroom_frames > 0) {
        int e = 75 - s_boot_vroom_frames--;
        small[0] = (e < 12 || e > 52) ? 1 : 0;
        large[0] = (e < 45) ? (u8)(110 + e * 3) : (u8)(245 - (e - 45) * 6);
        return;
    }

    if (!vibracion_activa()) {
        memset(s_prev_effects, 0, sizeof(s_prev_effects));
        memset(s_frames_remaining, 0, sizeof(s_frames_remaining));
        memset(choque_pendiente, 0, sizeof(choque_pendiente));
        return;
    }

    /* Los humanos son siempre los primeros jugadores y el player N usa el mando N.
       Al cruzar la meta el juego pasa al humano a CPU_JUGADOR: desde ahi ya no conduce el. */
    for (player = 0; player < MAXCONTROLLERS; player++) {
        Jugador *j = &jugadores[player];
        u32 nuevos;
        s32 i;

        if (player >= seleccion_cantidad_jugador_1 ||
            (j->type & (EXISTE_JUGADOR | HUMANO_JUGADOR | CPU_JUGADOR)) != (EXISTE_JUGADOR | HUMANO_JUGADOR)) {
            s_prev_effects[player] = 0;
            s_frames_remaining[player] = 0;
            choque_pendiente[player] = 0;
            continue;
        }

        nuevos = j->efectos & ~s_prev_effects[player];
        for (i = 0; i < CANTIDAD_ARREGLO(s_impulses); i++) {
            if (nuevos & s_impulses[i].efectos) {
                empezar_golpe(player, s_impulses[i].large, s_impulses[i].small, s_impulses[i].frames);
                break;
            }
        }
        if ((s_prev_effects[player] & EFECTO_EN_EL_AIRE) && !(j->efectos & EFECTO_EN_EL_AIRE)) {
            empezar_golpe(player, ATERRIZAJE_GRANDE, 0, ATERRIZAJE_FRAMES);
        }
        /* El choque se repite cada frame mientras los karts se tocan: solo cuenta si no vibra ya */
        if (choque_pendiente[player] && s_frames_remaining[player] == 0) {
            empezar_golpe(player, CHOQUE_GRANDE, 0, CHOQUE_FRAMES);
        }
        choque_pendiente[player] = 0;
        s_prev_effects[player] = j->efectos;

        large[player] = vibracion_terreno(j);
        if (s_frames_remaining[player] != 0) {
            s_frames_remaining[player]--;
            if (s_large_strength[player] > large[player]) {
                large[player] = s_large_strength[player];
            }
            small[player] = s_small_strength[player];
        }
    }
}
