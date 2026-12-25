/*
 * PS2 Emotion Engine Boot Entry Point.
 *
 * Preserves OPL's resident IOP modules (SMB, HDD, MX4SIO, MMCE, VMC, PADEMU)
 * when launched via Open PS2 Loader, starts the crash-screen watchdog before
 * any IOP RPCs, initializes libultra compatibility threads, GS video,
 * controllers, Memory Card, and SPU2 audio, and displays the failsafe boot
 * splash / resolution selector before entering funcion_principal().
 */

#include <delaythread.h>
#include <iopcontrol.h>
#include <kernel.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifrpc.h>
#include <stdio.h>
#include <string.h>

#include <ultra64.h>

#include "system/ps2_system.h"
#include "graphics/f3dex_interpreter.h"
#include "audio/audio_output.h"
#include "system/ps2_save.h"
#include "system/phase_timer.h"

extern void funcion_principal(void);

/* Lowest user priority so background ROM/MC threads preempt main() cleanly. */
#define MAIN_THREAD_PRIORITY 126

#ifdef MK64PS2_BOOT_STOP
#include <debug/game_debug.h>
static void halt_at_boot_stage(int stage)
{
    if (stage == MK64PS2_BOOT_STOP) {
        init_scr();
        scr_printf("\n  MK64 PS2: diagnostic halt at stage %d\n", stage);
        for (;;) {
            SleepThread();
        }
    }
}
#define BOOT_STAGE(n) halt_at_boot_stage(n)
#else
#define BOOT_STAGE(n) do { } while (0)
#endif

#define IOP_RESET_TIMEOUT_MS 10000
#define MODULE_NO_RESIDENT   1

/* Reset the IOP to a clean baseline state when booted standalone (disc/uLE). */
static void reset_iop_clean(void)
{
    int ms;

    SifInitRpc(0);
    for (ms = 0; !SifIopReset("", 0); ms++) {
        if (ms >= IOP_RESET_TIMEOUT_MS) {
            detener_por_error("IOP refused reset");
        }
        DelayThread(1000);
    }
    for (ms = 0; !SifIopSync(); ms++) {
        if (ms >= IOP_RESET_TIMEOUT_MS) {
            detener_por_error("IOP failed to finish reset");
        }
        DelayThread(1000);
    }
    SifInitRpc(0);
    SifLoadFileInit();
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();
}

/*
 * OPL's EE core stays resident between 0x84000 and 0x100000 with this config
 * signature (OPL ee_core/include/coreconfig.h).
 */
#define OPL_MAGIC_0 0x4D614730u
#define OPL_MAGIC_1 0x4D616731u

static int is_launched_by_opl(const char *boot_path)
{
    const volatile u32 *p;

    /* OPL presents the game as a cdrom0: disc image. */
    if (boot_path == NULL || strncmp(boot_path, "cdrom", 5) != 0) {
        return 0;
    }
    for (p = (const volatile u32 *) 0x00084000; p < (const volatile u32 *) 0x000FFFF8; p++) {
        if (p[0] == OPL_MAGIC_0 && p[1] == OPL_MAGIC_1) {
            return 1;
        }
    }
    return 0;
}

/*
 * Under OPL, the IOP is already reset with OPL's CDVDMAN and storage driver
 * (USB, HDD, SMB, MX4SIO, MMCE). Resetting the IOP again would force OPL to
 * reload its driver and break VMC/PADEMU/IGR.
 */
static void prepare_iop_without_reset(void)
{
    SifInitRpc(0);
    SifLoadFileInit();
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();
}

int cargar_modulo_iop(const char *path)
{
    int result = MODULE_NO_RESIDENT;
    int id = SifLoadStartModule(path, 0, NULL, &result);

    if (id < 0 || (result & 3) == MODULE_NO_RESIDENT) {
        registrar("IOP: failed to load %s (id %d, result %d)", path, id, result);
        return 0;
    }
    return 1;
}

int ejecutar_modulo_iop(const char *name, void *irx, u32 size)
{
    int result = MODULE_NO_RESIDENT;
    int id = SifExecModuleBuffer(irx, size, 0, NULL, &result);

    if (id < 0 || (result & 3) == MODULE_NO_RESIDENT) {
        registrar("IOP: failed to load %s (id %d, result %d)", name, id, result);
        return 0;
    }
    return 1;
}

char smk64_boot_elf[256] = "cdrom0:\\SLUS_999.99;1";

int main(int argc, char *argv[])
{
    BOOT_STAGE(0);
    empezar_tiempos_ps2("boot");

    /* Start the crash watchdog before touching the IOP so any stall displays
     * the diagnostic screen instead of freezing on OPL's "Loading config...". */
    inicializar_depuracion();

#ifndef MK64PS2_NO_IOP_RESET
    if (is_launched_by_opl(argc > 0 ? argv[0] : NULL)) {
        prepare_iop_without_reset();
        registrar("boot: launched via OPL, keeping IOP");
    } else {
        reset_iop_clean();
    }
#else
    SifInitRpc(0);
#endif

    marcar_tiempos_ps2("IOP reset");
    ChangeThreadPriority(GetThreadId(), MAIN_THREAD_PRIORITY);
    BOOT_STAGE(1);
    BOOT_STAGE(2);

    registrar("boot: ROM %u KB at %p", (unsigned) ((__rom_end - __rom_start) / 1024), __rom_start);
    if (!ps2_rom_init(argc > 0 ? argv[0] : NULL)) {
        detener_por_error("missing MK64ROM.BIN: use the full ISO (or monolithic ELF via uLaunchELF)");
    }
    marcar_tiempos_ps2("disc data: load started");

    inicializar_hilos();
    inicializar_hardware_libultra();
    guardar_segmentos_iniciales();
    marcar_tiempos_ps2("debug, threads, segments");
    BOOT_STAGE(3);

    inicializar_renderizador();
    marcar_tiempos_ps2("GS and textures");
    BOOT_STAGE(4);

    ps2_init_controllers();
    marcar_tiempos_ps2("controllers (XSIO2MAN/XPADMAN/XMTAPMAN or SIO2MAN/PADMAN)");

    inicializar_memory_card(); /* requires (X)SIO2MAN loaded by ps2_init_controllers() */
    marcar_tiempos_ps2("memory card (MCMAN, MCSERV; background read active)");
    BOOT_STAGE(5);

    inicializar_ps2_audio();
    marcar_tiempos_ps2("audio (LIBSD, AUDSRV)");

    inicializar_retrazo();
    BOOT_STAGE(6);

    /* Failsafe splash + resolution selector: skips immediately in 0 ms if SPLASH.RAW is absent. */

    registrar("entering main_func");
    funcion_principal();

    for (;;) {
        SleepThread();
    }
    return 0;
}
