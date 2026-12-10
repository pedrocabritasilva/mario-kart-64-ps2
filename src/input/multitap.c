#include <libpad.h>
#include <kernel.h>
#include <libmtap.h>

#include <ultra64.h>

#include "system/ps2_system.h"
#include "input/multitap.h"

static int x_modules_loaded;
static int mtap_loaded; /* sin XMTAPMAN, mtapInit() esperaria su servidor RPC para siempre */
static int mtap_opened[PS2_PAD_PORTS];
static int mtap_connected[PS2_PAD_PORTS];
static u32 last_poll_time;

static int s_pademu_detected = 0;

int ps2_is_pademu_active(void)
{
    return s_pademu_detected;
}

int ps2_load_pad_modules(void)
{
    /* Preserve OPL pademu USB/Bluetooth hook if padInit(0) is already resident */
    if (padInit(0) == 1) {
        s_pademu_detected = 1;
        x_modules_loaded = 1;
        registrar("controllers: preserved pre-resident padman/pademu USB/BT driver");
        return 1;
    }
    /* La familia X va junta: XPADMAN y XMTAPMAN necesitan XSIO2MAN, y no se mezcla con SIO2MAN. */
    if (cargar_modulo_iop("rom0:XSIO2MAN")) {
        x_modules_loaded = 1;
        if (!cargar_modulo_iop("rom0:XPADMAN")) {
            return 0;
        }
        mtap_loaded = cargar_modulo_iop("rom0:XMTAPMAN");
        if (!mtap_loaded) {
            registrar("mandos: sin XMTAPMAN, solo un mando por port");
        }
        return 1;
    }
    x_modules_loaded = 0;
    registrar("mandos: la BIOS no tiene XSIO2MAN, sin multitap");
    return cargar_modulo_iop("rom0:SIO2MAN") && cargar_modulo_iop("rom0:PADMAN");
}

int ps2_using_x_pad_modules(void)
{
    return x_modules_loaded;
}

void ps2_init_multitap(void)
{
    int port;

    if (!mtap_loaded || mtapInit() != 1) {
        return;
    }
    for (port = 0; port < PS2_PAD_PORTS; port++) {
        mtap_opened[port] = mtapPortOpen(port) == 1;
        mtap_connected[port] = mtap_opened[port] && mtapGetConnection(port) == 1;
        registrar("multitap en el port %d: %s", port + 1,
                  mtap_connected[port] ? "conectado" : (mtap_opened[port] ? "no" : "sin servicio"));
    }
    last_poll_time = contador_vblank();
}

int ps2_poll_multitap(void)
{
    int port, cambio = 0;
    u32 ahora = contador_vblank();

    if (ahora - last_poll_time < 60) {
        return 0;
    }
    last_poll_time = ahora;
    for (port = 0; port < PS2_PAD_PORTS; port++) {
        int c;

        if (!mtap_opened[port]) {
            continue;
        }
        c = mtapGetConnection(port) == 1;
        if (c != mtap_connected[port]) {
            mtap_connected[port] = c;
            cambio = 1;
            registrar("multitap en el port %d: %s", port + 1, c ? "conectado" : "quitado");
        }
    }
    return cambio;
}

int ps2_multitap_connected(int port)
{
    return mtap_connected[port];
}

/* Asignacion fija por enchufe, como en los juegos de PS2 con multitap: cada player conserva su
   conector aunque otro mando se desconecte.
     multitap en el port 1:  J1-J4 = 1A, 1B, 1C, 1D
     multitap solo en el 2:    J1 = 1,  J2-J4 = 2A, 2B, 2C
     sin multitap:             J1 = 1,  J2 = 2 */
int ps2_player_connector(int player, int *port, int *slot)
{
    if (player < 0 || player >= PS2_MULTITAP_SLOTS) {
        return 0;
    }
    if (mtap_connected[0]) {
        *port = 0;
        *slot = player;
        return 1;
    }
    if (player == 0) {
        *port = 0;
        *slot = 0;
        return 1;
    }
    if (mtap_connected[1]) {
        *port = 1;
        *slot = player - 1;
        return 1;
    }
    if (player == 1) {
        *port = 1;
        *slot = 0;
        return 1;
    }
    return 0;
}
