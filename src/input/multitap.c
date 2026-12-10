#include <sifrpc.h>
#include <libpad.h>
#include <kernel.h>
#include <libmtap.h>
#include <ultra64.h>
#include "system/ps2_system.h"
#include "input/multitap.h"

static int x_modules_loaded;
static int mtap_loaded;
static int mtap_opened[PS2_PAD_PORTS];
static int mtap_connected[PS2_PAD_PORTS];
static u32 last_poll_time;
static int s_pademu_detected = 0;

int ps2_is_pademu_active(void) { return s_pademu_detected; }

int ps2_load_pad_modules(void) {
    if (cargar_modulo_iop("rom0:XSIO2MAN")) {
        x_modules_loaded = 1;
        if (!cargar_modulo_iop("rom0:XPADMAN")) return 0;
        mtap_loaded = cargar_modulo_iop("rom0:XMTAPMAN");
        if (!mtap_loaded) registrar("controllers: XMTAPMAN unavailable, 1 pad per port");
        return 1;
    }
    x_modules_loaded = 0;
    registrar("controllers: BIOS lacks XSIO2MAN, falling back to SIO2MAN/PADMAN");
    return cargar_modulo_iop("rom0:SIO2MAN") && cargar_modulo_iop("rom0:PADMAN");
}

int ps2_using_x_pad_modules(void) { return x_modules_loaded; }

void ps2_init_multitap(void) {
    int port;
    if (!mtap_loaded || mtapInit() != 1) return;
    for (port = 0; port < PS2_PAD_PORTS; port++) {
        mtap_opened[port] = mtapPortOpen(port) == 1;
        mtap_connected[port] = mtap_opened[port] && mtapGetConnection(port) == 1;
        registrar("multitap port %d: %s", port + 1, mtap_connected[port] ? "connected" : (mtap_opened[port] ? "none" : "no service"));
    }
    last_poll_time = contador_vblank();
}

int ps2_poll_multitap(void) {
    int port, changed = 0;
    u32 now = contador_vblank();
    if (now - last_poll_time < 60) return 0;
    last_poll_time = now;
    for (port = 0; port < PS2_PAD_PORTS; port++) {
        int c;
        if (!mtap_opened[port]) continue;
        c = mtapGetConnection(port) == 1;
        if (c != mtap_connected[port]) {
            mtap_connected[port] = c;
            changed = 1;
            registrar("multitap port %d: %s", port + 1, c ? "connected" : "disconnected");
        }
    }
    return changed;
}

int ps2_multitap_connected(int port) {
    if (s_pademu_detected && port == 0) return 1;
    return mtap_connected[port];
}

int ps2_player_connector(int player, int *port, int *slot) {
    if (player < 0 || player >= PS2_MULTITAP_SLOTS) return 0;
    if (ps2_multitap_connected(0)) { *port = 0; *slot = player; return 1; }
    if (player == 0) { *port = 0; *slot = 0; return 1; }
    if (ps2_multitap_connected(1)) { *port = 1; *slot = player - 1; return 1; }
    if (player == 1) { *port = 1; *slot = 0; return 1; }
    return 0;
}
