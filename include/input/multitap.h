#ifndef INPUT_MULTITAP_H
#define INPUT_MULTITAP_H

/* Physical PS2 controller topology: 2 ports x up to 4 multitap/pademu slots. */
#define PS2_PAD_PORTS 2
#define PS2_MULTITAP_SLOTS 4

/* Load IOP controller modules while preserving pre-resident OPL pademu USB/BT drivers. */
int ps2_load_pad_modules(void);

/* Returns 1 if X-series IOP modules are active (Memory Card must use XMCMAN/XMCSERV). */
int ps2_using_x_pad_modules(void);

/* Returns 1 if an external pademu USB/Bluetooth pad driver was detected. */
int ps2_is_pademu_active(void);

/* Initialize multitap hardware on both ports. */
void ps2_init_multitap(void);

/* Poll multitap connect/disconnect state once per second. Returns 1 if topology changed. */
int ps2_poll_multitap(void);

int ps2_multitap_connected(int port);

/* Map logical player (0..3) to physical (port, slot). Returns 0 if unmapped. */
int ps2_player_connector(int player, int *port, int *slot);

#endif
