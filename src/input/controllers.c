#include <kernel.h>
#include <libpad.h>
#include <loadfile.h>
#include <sifrpc.h>
#include <string.h>

#include <ultra64.h>
#include <PR/os.h>

#include "system/ps2_system.h"
#include "input/multitap.h"
#include "input/rumble.h"
#include "graphics/f3dex_interpreter.h"
#include "graphics/ps2_video_menu.h"
extern s32 estado_juego;
#include "debug/test_scripts.h"
#ifdef SMK64_MEDIDOR
#include "debug/perf_meter.h"
#endif

enum { PORT_CLOSED, PORT_WAIT_STABLE, PORT_WAIT_MODE, PORT_WAIT_ACTUATORS, PORT_READY };

/* 256-byte buffer per connector (port and multitap slot), 64-byte aligned for XPADMAN */
static char s_pad_dma_buf[PUERTOS_MANDO_PS2][RANURAS_MULTITAP][256] __attribute__((aligned(64)));
static u8 s_connector_state[PUERTOS_MANDO_PS2][RANURAS_MULTITAP];
static u8 s_mode_retries[PUERTOS_MANDO_PS2][RANURAS_MULTITAP];
static u8 s_has_actuators[PUERTOS_MANDO_PS2][RANURAS_MULTITAP];
/* Last values sent to rumble motors (small, large) to avoid redundant calls each frame */
static u8 s_sent_actuators[PUERTOS_MANDO_PS2][RANURAS_MULTITAP][2];
static OSContPad s_pads[MAXCONTROLLERS];
static int s_pads_initialized;
static int s_padman_ok;

u8 __osContLastCmd;
u8 __osMaxControllers = MAXCONTROLLERS;

#define STICK_CENTER   128
#define STICK_DEADZONE 24
#define N64_STICK_MAX  80 /* typical N64 analog stick range in MK64 */

static s8 convert_axis(u8 crudo)
{
    int v = (int) crudo - STICK_CENTER;
    int sign = (v < 0) ? -1 : 1;

    v *= sign;
    if (v < STICK_DEADZONE) {
        return 0;
    }
    v = (v - STICK_DEADZONE) * N64_STICK_MAX / (127 - STICK_DEADZONE);
    if (v > N64_STICK_MAX) {
        v = N64_STICK_MAX;
    }
    return (s8) (v * sign);
}

static void convert_pad(const struct padButtonStatus *in, int analogico, OSContPad *salida)
{
    u16 b = (u16) (0xFFFF ^ in->btns);
    u16 n = 0;
    s8 sx = 0;
    s8 sy = 0;

    if (b & PAD_CROSS) n |= A_BUTTON;
    if (b & PAD_SQUARE) n |= B_BUTTON;
    extern int ps2_misc_rear_view, ps2_misc_auto_accel, ps2_misc_auto_hold_item;
    if (estado_juego == 4) {
        u16 item_btns = ps2_misc_rear_view ? (PAD_CIRCLE | PAD_L2 | PAD_R2) : (PAD_TRIANGLE | PAD_CIRCLE | PAD_L2 | PAD_R2);
        if (b & item_btns) n |= Z_TRIG;
        if (b & (PAD_L1 | PAD_R1)) n |= R_TRIG;
        if (ps2_misc_auto_accel && !(n & B_BUTTON)) n |= A_BUTTON;
    } else {
        if (b & (PAD_CIRCLE | PAD_L2 | PAD_R2)) n |= B_BUTTON;
        if (b & PAD_L1) n |= L_TRIG;
        if (b & PAD_R1) n |= R_TRIG;
    }
    if (b & PAD_START) n |= START_BUTTON;
    if (b & PAD_UP)       n |= U_JPAD;
    if (b & PAD_DOWN)     n |= D_JPAD;
    if (b & PAD_LEFT)     n |= L_JPAD;
    if (b & PAD_RIGHT)    n |= R_JPAD;

    if (analogico) {
        sx = convert_axis(in->ljoy_h);
        sy = (s8) -convert_axis(in->ljoy_v); /* N64: up is positive */

        /* Right stick: Left = L_TRIG (race audio/HUD toggle), Up & Down = C-Up (no accidental item use) */
        if (in->rjoy_h < STICK_CENTER - 64) n |= L_TRIG;
        if (in->rjoy_h > STICK_CENTER + 64) n |= R_CBUTTONS;
        if (in->rjoy_v < STICK_CENTER - 64 || in->rjoy_v > STICK_CENTER + 64) n |= U_CBUTTONS;
    }

    if (sx == 0 && sy == 0) {
        if (b & PAD_LEFT)  sx = -N64_STICK_MAX;
        if (b & PAD_RIGHT) sx = N64_STICK_MAX;
        if (b & PAD_UP)    sy = N64_STICK_MAX;
        if (b & PAD_DOWN)  sy = -N64_STICK_MAX;
    }

    salida->button = n;
    salida->stick_x = sx;
    salida->stick_y = sy;
    salida->errno = 0;
}

/* Open active slots: all 4 with multitap connected, only slot 0 without it. */
static void open_connectors(void)
{
    int puerto, ranura;

    for (puerto = 0; puerto < PUERTOS_MANDO_PS2; puerto++) {
        int ranuras = multitap_conectado_ps2(puerto) ? RANURAS_MULTITAP : 1;

        for (ranura = 0; ranura < RANURAS_MULTITAP; ranura++) {
            int abierto = s_connector_state[puerto][ranura] != PORT_CLOSED;

            if (ranura < ranuras && !abierto) {
                if (padPortOpen(puerto, ranura, s_pad_dma_buf[puerto][ranura])) {
                    s_connector_state[puerto][ranura] = PORT_WAIT_STABLE;
                } else {
                    registrar("padPortOpen(%d, %d) fallo", puerto, ranura);
                }
            } else if (ranura >= ranuras && abierto) {
                padPortClose(puerto, ranura);
                s_connector_state[puerto][ranura] = PORT_CLOSED;
            }
        }
    }
}

void inicializar_mandos_ps2(void)
{
    if (s_pads_initialized) {
        return;
    }
    s_padman_ok = cargar_modulos_mando_ps2();
    if (s_padman_ok && padInit(0) != 1) {
        registrar("padInit fallo");
        s_padman_ok = 0;
    }
    if (s_padman_ok) {
        inicializar_multitap_ps2();
        open_connectors();
    }
    memset(s_pads, 0, sizeof(s_pads));
    s_pads_initialized = 1;
    inicializar_guiones_prueba();
}

/* Small motor on actuator 0 and large on 1 (DualShock). Advances to PORT_WAIT_ACTUATORS or PORT_READY. */
static void prepare_actuators(int puerto, int ranura)
{
    static const char alineacion[6] = { 0, 1, 0xff, 0xff, 0xff, 0xff };
    u8 *estado_c = &s_connector_state[puerto][ranura];

    s_has_actuators[puerto][ranura] = 0;
    s_sent_actuators[puerto][ranura][0] = 0;
    s_sent_actuators[puerto][ranura][1] = 0;
    if (padInfoAct(puerto, ranura, -1, 0) != 0 && padSetActAlign(puerto, ranura, alineacion) == 1) {
        *estado_c = PORT_WAIT_ACTUATORS;
        s_mode_retries[puerto][ranura] = 0;
        return;
    }
    *estado_c = PORT_READY;
}

/* Poll one connector. Returns 1 and outputs active-high raw buttons if a controller is ready. */
static int poll_connector(int puerto, int ranura, OSContPad *salida, u32 *crudos)
{
    struct padButtonStatus botones;
    u8 *estado_c = &s_connector_state[puerto][ranura];
    int estado;

    salida->button = 0;
    salida->stick_x = 0;
    salida->stick_y = 0;
    salida->errno = CONT_NO_RESPONSE_ERROR;

    if (*estado_c == PORT_CLOSED) {
        return 0;
    }

    estado = padGetState(puerto, ranura);
    if (estado == PAD_STATE_DISCONN) {
        *estado_c = PORT_WAIT_STABLE;
        s_has_actuators[puerto][ranura] = 0;
        return 0;
    }
    if (estado != PAD_STATE_STABLE && estado != PAD_STATE_FINDCTP1) {
        return 0;
    }

    if (*estado_c == PORT_WAIT_STABLE) {
        /* Newly connected controller: lock analog mode if supported */
        if (padInfoMode(puerto, ranura, PAD_MODECUREXID, 0) != 0 &&
            padSetMainMode(puerto, ranura, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK) == 1) {
            *estado_c = PORT_WAIT_MODE;
            s_mode_retries[puerto][ranura] = 0;
            return 0;
        }
        prepare_actuators(puerto, ranura);
        return 0;
    } else if (*estado_c == PORT_WAIT_MODE) {
        if (padGetReqState(puerto, ranura) != PAD_RSTAT_BUSY || ++s_mode_retries[puerto][ranura] > 120) {
            prepare_actuators(puerto, ranura);
        }
        return 0;
    } else if (*estado_c == PORT_WAIT_ACTUATORS) {
        if (padGetReqState(puerto, ranura) != PAD_RSTAT_BUSY || ++s_mode_retries[puerto][ranura] > 120) {
            s_has_actuators[puerto][ranura] = padGetReqState(puerto, ranura) != PAD_RSTAT_FAILED;
            *estado_c = PORT_READY;
        }
        return 0;
    }

    if (padRead(puerto, ranura, &botones) == 0) {
        return 0;
    }
    {
        int id = padInfoMode(puerto, ranura, PAD_MODECURID, 0);

        convert_pad(&botones, id == PAD_TYPE_DUALSHOCK || id == PAD_TYPE_ANALOG, salida);
    }
    *crudos = 0xFFFFu ^ botones.btns;
    return 1;
}

#ifdef SMK64_DEV
static void log_connectors(void)
{
    static u32 cantidad_registro;
    int puerto, ranura;

    if ((cantidad_registro++ % 240) != 0) {
        return;
    }
    for (puerto = 0; puerto < PUERTOS_MANDO_PS2; puerto++) {
        for (ranura = 0; ranura < RANURAS_MULTITAP; ranura++) {
            struct padButtonStatus b;
            int r;

            if (s_connector_state[puerto][ranura] == PORT_CLOSED) {
                continue;
            }
            r = padRead(puerto, ranura, &b);
            registrar("pad%d%c estado %d/%d leido %d ok %02x modo %02x btns %04x ejes %d,%d id %d", puerto + 1, 'A' + ranura,
                      s_connector_state[puerto][ranura], padGetState(puerto, ranura), r, b.ok, b.mode, b.btns, b.ljoy_h,
                      b.ljoy_v, padInfoMode(puerto, ranura, PAD_MODECURID, 0));
        }
    }
}
#endif

/* Solo llama a padSetActDirect cuando cambia algo: cada llamada es una peticion al IOP. */
static void update_actuators(int puerto, int ranura, u8 pequeno, u8 grande)
{
    char accion[6] = { 0, 0, 0, 0, 0, 0 };
    u8 *enviados = s_sent_actuators[puerto][ranura];

    if (!s_has_actuators[puerto][ranura] || s_connector_state[puerto][ranura] != PORT_READY ||
        (enviados[0] == pequeno && enviados[1] == grande)) {
        return;
    }
    accion[0] = (char) pequeno;
    accion[1] = (char) grande;
    if (padSetActDirect(puerto, ranura, accion) == 1) {
        enviados[0] = pequeno;
        enviados[1] = grande;
    }
}

static u32 s_raw_pad_p1 = 0;
void leer_mandos_ps2(void)
{
    int jugador;
    u8 vib_pequeno[MAXCONTROLLERS];
    u8 vib_grande[MAXCONTROLLERS];

    if (s_padman_ok && vigilar_multitap_ps2()) {
        open_connectors();
    }
#ifdef SMK64_DEV
    if (s_padman_ok) {
        log_connectors();
    }
#endif
    calcular_vibracion(vib_pequeno, vib_grande);
    for (jugador = 0; jugador < MAXCONTROLLERS; jugador++) {
        int puerto, ranura;
        u32 crudos = 0;

        if (!conector_jugador_ps2(jugador, &puerto, &ranura) ||
            !poll_connector(puerto, ranura, &s_pads[jugador], &crudos)) {
            memset(&s_pads[jugador], 0, sizeof(OSContPad));
            s_pads[jugador].errno = CONT_NO_RESPONSE_ERROR;
            continue;
        }
        if (s_padman_ok) {
            update_actuators(puerto, ranura, vib_pequeno[jugador], vib_grande[jugador]);
        }
        if (jugador == 0) { s_raw_pad_p1 = crudos;
            /* R3 solo (sin L3, que con R3 es el medidor): 60 FPS si/no. */
            extern int ps2_misc_auto_hold_item; extern s16 juego_en_pausa;
            static u8 auto_hold_on = 0; static u16 prev_z = 0;
            u16 cur_z = s_pads[0].button & Z_TRIG;
            if (!ps2_misc_auto_hold_item || estado_juego != 4 || juego_en_pausa != 0) { auto_hold_on = 0; } else {
                if (cur_z && !prev_z) {
                    auto_hold_on ^= 1u;
                    if (!auto_hold_on) { s_pads[0].button &= ~Z_TRIG; }
                } else if (auto_hold_on) {
                    s_pads[0].button |= Z_TRIG;
                }
            }
            prev_z = cur_z;
#ifdef SMK64_MEDIDOR
            medidor_entrada_mando(crudos);
#endif
        }
    }
    ps2_video_menu_input(s_raw_pad_p1); if (ps2_video_menu_is_open()) { memset(&s_pads, 0, sizeof(OSContPad)); } if (guion_prueba_activo()) {
        avanzar_guion_prueba(s_pads); /* el guion sustituye a los mandos */
    }
}

s32 osContInit(OSMesgQueue *mq, u8 *bitpattern, OSContStatus *situacion)
{
    int puerto;
    u8 bits = 0;

    (void) mq;
    inicializar_mandos_ps2();

    /* MK64 solo mira el bit del jugador 1 para decidir si hay mando */
    for (puerto = 0; puerto < MAXCONTROLLERS; puerto++) {
        int p, r;

        memset(&situacion[puerto], 0, sizeof(OSContStatus));
        /* Con un guion de pruebas (DEV) los 4 mandos existen */
        if ((s_padman_ok && conector_jugador_ps2(puerto, &p, &r) && s_connector_state[p][r] != PORT_CLOSED) ||
            guion_prueba_activo()) {
            bits |= (u8) (1 << puerto);
            situacion[puerto].type = CONT_TYPE_NORMAL;
        } else {
            situacion[puerto].errnum = CONT_NO_RESPONSE_ERROR;
        }
    }
    *bitpattern = bits;
    return 0;
}

s32 osContStartReadData(OSMesgQueue *mq)
{
    leer_mandos_ps2();
    if (mq != NULL) {
        osSendMesg(mq, (OSMesg) 0, OS_MESG_NOBLOCK);
    }
    return 0;
}

void osContGetReadData(OSContPad *relleno)
{
    memcpy(relleno, s_pads, sizeof(OSContPad) * MAXCONTROLLERS);
}

s32 osContStartQuery(OSMesgQueue *mq)
{
    if (mq != NULL) {
        osSendMesg(mq, (OSMesg) 0, OS_MESG_NOBLOCK);
    }
    return 0;
}

void osContGetQuery(OSContStatus *situacion)
{
    u8 bits;

    osContInit(NULL, &bits, situacion);
}

s32 osContSetCh(u8 ch)
{
    (void) ch;
    return 0;
}
