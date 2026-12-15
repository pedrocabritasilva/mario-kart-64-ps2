#include <delaythread.h>
#include <kernel.h>
#include <libcdvd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ultra64.h>
#include "system/ps2_system.h"
#include "system/ps2_save.h"
#include "system/phase_timer.h"

#define DISC_ROM_PATH       "\\MK64ROM.BIN;1"
#define HOST_ROM_PATH       "host:MK64ROM.BIN"
#define CHUNK_BYTES         (64 * 1024)
#define SECTORS_PER_CHUNK   (CHUNK_BYTES / 2048)
#define MAX_CHUNKS          384
#define READAHEAD_CHUNKS    2
#define LOADER_THREAD_PRIO  60
#define CD_READ_TIMEOUT_MS  10000

extern u8 __rom_head_end[];
static u8 *s_stream_base;
static u32 s_total_chunks;
static volatile u8 s_chunk_ready[MAX_CHUNKS];
static volatile u32 s_chunks_loaded;
static volatile int s_all_chunks_loaded = 1;
static volatile s32 s_wanted_chunk = -1;
static volatile int s_stream_fatal;
volatile int esperando_rom_ps2;

static int s_from_disc;
static u32 s_rom_start_lsn;
static FILE *s_host_file;
static u32 s_start_vblank;
static volatile u32 s_wait_count, s_wait_vblanks;
static u8 s_loader_stack[16 * 1024] __attribute__((aligned(16)));
extern void *_gp;
static void *s_splash_buffer;
static u32 s_splash_size;

int ps2_rom_is_loaded(void) { return s_all_chunks_loaded; }

void *ps2_rom_take_splash(u32 *out_size)
{
    void *ptr = s_splash_buffer;
    if (out_size != NULL) *out_size = s_splash_size;
    s_splash_buffer = NULL;
    s_splash_size = 0;
    return ptr;
}

static int wait_cd_ready(int max_ms)
{
    int ms;
    for (ms = 0; sceCdSync(1); ms++) {
        if (ms >= max_ms) {
            sceCdBreak();
            for (ms = 0; sceCdSync(1) && ms < max_ms; ms++) DelayThread(1000);
            return 0;
        }
        DelayThread(1000);
    }
    return 1;
}

static void preload_splash_from_disc(void)
{
    sceCdlFILE fp;
    sceCdRMode mode = { 16, SCECdSpinNom, SCECdSecS2048, 0 };
    u32 sectors, alloc_bytes;
    void *buf;

    if (!sceCdSearchFile(&fp, "\\SPLASH.RAW;1") && !sceCdSearchFile(&fp, "\\SPLASH.RAW")) return;
    sectors = (fp.size + 2047u) / 2048u;
    alloc_bytes = sectors * 2048u;
    buf = memalign(64, alloc_bytes);
    if (buf == NULL) return;
    if (sceCdRead(fp.lsn, sectors, buf, &mode) && wait_cd_ready(CD_READ_TIMEOUT_MS) && sceCdGetError() == SCECdErNO) {
        s_splash_buffer = buf;
        s_splash_size = fp.size;
        return;
    }
    free(buf);
}

static void preload_splash_stdio(void)
{
    static const char *const paths[] = { "cdrom0:\\SPLASH.RAW;1", "cdrom0:\\SPLASH.RAW", "host:SPLASH.RAW", "mass:SPLASH.RAW" };
    size_t i;
    for (i = 0; i < 4; i++) {
        FILE *f = fopen(paths[i], "rb");
        long len;
        void *buf;
        if (!f) continue;
        if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); continue; }
        buf = memalign(64, (size_t) len);
        if (buf && fread(buf, 1, (size_t) len, f) == (size_t) len) {
            fclose(f); s_splash_buffer = buf; s_splash_size = (u32) len; return;
        }
        free(buf); fclose(f);
    }
}
static int read_rom_chunks(u32 first, u32 count)
{
    u8 *dst = s_stream_base + first * CHUNK_BYTES;
    u32 bytes = count * CHUNK_BYTES;
    if (s_from_disc) {
        sceCdRMode mode = { 16, SCECdSpinNom, SCECdSecS2048, 0 };
        int attempt;
        for (attempt = 0; attempt < 8; attempt++) {
            if (sceCdRead(s_rom_start_lsn + first * SECTORS_PER_CHUNK, count * SECTORS_PER_CHUNK, dst, &mode)) {
                if (wait_cd_ready(CD_READ_TIMEOUT_MS) && sceCdGetError() == SCECdErNO) return 1;
            }
            DelayThread(20000);
        }
        return 0;
    }
    if (fseek(s_host_file, (long) (first * CHUNK_BYTES), SEEK_SET) != 0) return 0;
    return fread(dst, 1, bytes, s_host_file) == bytes;
}

static void rom_loader_thread(void *arg)
{
    u32 next = 0;
    (void) arg;
    while (s_chunks_loaded < s_total_chunks) {
        u32 first, count, i;
        s32 wanted = s_wanted_chunk;
        if ((wanted < 0 || s_chunk_ready[wanted]) && cargando_memcard_ps2()) { DelayThread(2000); continue; }
        if (wanted >= 0 && (u32) wanted < s_total_chunks && !s_chunk_ready[wanted]) {
            first = (u32) wanted; count = 1;
        } else {
            while (next < s_total_chunks && s_chunk_ready[next]) next++;
            if (next >= s_total_chunks) break;
            first = next;
            for (count = 1; count < READAHEAD_CHUNKS && first + count < s_total_chunks && !s_chunk_ready[first + count]; count++) {}
        }
        if (!read_rom_chunks(first, count)) { s_stream_fatal = 1; detener_por_error("failed to read MK64ROM.BIN from disc"); }
        for (i = 0; i < count; i++) s_chunk_ready[first + i] = 1;
        s_chunks_loaded += count;
    }
    s_all_chunks_loaded = 1;
    if (s_host_file != NULL) { fclose(s_host_file); s_host_file = NULL; }
    ExitDeleteThread();
}

int ps2_rom_init(const char *boot_path)
{
    u32 stream_bytes = (u32) (__rom_end - __rom_head_end);
    ee_thread_t th;
    s32 id;
    if ((uintptr_t) __rom_head_end >= (uintptr_t) __rom_end) {
        preload_splash_stdio();
        if (s_splash_buffer == NULL && (boot_path == NULL || strncmp(boot_path, "cdrom", 5) == 0)) {
            sceCdInit(SCECdINoD); sceCdDiskReady(0);
            preload_splash_from_disc();
        }
        return 1;
    }
    s_stream_base = __rom_head_end;
    s_total_chunks = (stream_bytes + CHUNK_BYTES - 1) / CHUNK_BYTES;
    stream_bytes = s_total_chunks * CHUNK_BYTES;
    if (s_total_chunks > MAX_CHUNKS) detener_por_error("ROM: MK64ROM.BIN larger than expected");
    s_from_disc = boot_path != NULL && strncmp(boot_path, "cdrom", 5) == 0;
    if (!s_from_disc) { s_host_file = fopen(HOST_ROM_PATH, "rb"); s_from_disc = s_host_file == NULL; }
    if (s_from_disc) {
        sceCdlFILE fp;
        sceCdInit(SCECdINoD); sceCdDiskReady(0);
        preload_splash_from_disc();
        if (!sceCdSearchFile(&fp, DISC_ROM_PATH) || fp.size < stream_bytes) return 0;
        s_rom_start_lsn = fp.lsn;
    } else {
        preload_splash_stdio();
    }
    memset((void *) s_chunk_ready, 0, sizeof(s_chunk_ready));
    s_chunks_loaded = 0; s_all_chunks_loaded = 0; s_start_vblank = contador_vblank();
    memset(&th, 0, sizeof(th));
    th.func = (void *) rom_loader_thread; th.stack = s_loader_stack; th.stack_size = sizeof(s_loader_stack);
    th.gp_reg = &_gp; th.initial_priority = LOADER_THREAD_PRIO;
    id = CreateThread(&th);
    if (id < 0) return 0;
    StartThread(id, NULL);
    return 1;
}

void ps2_rom_wait_range(const void *addr, u32 size)
{
    const u8 *p = (const u8 *) addr;
    u32 first, last, c;
    if (s_all_chunks_loaded || size == 0 || p + size <= s_stream_base || p >= s_stream_base + s_total_chunks * CHUNK_BYTES) return;
    if (p < s_stream_base) { size -= (u32) (s_stream_base - p); p = s_stream_base; }
    first = (u32) (p - s_stream_base) / CHUNK_BYTES;
    last = (u32) (p + size - 1 - s_stream_base) / CHUNK_BYTES;
    if (last >= s_total_chunks) last = s_total_chunks - 1;
    for (c = first; c <= last; c++) {
        if (!s_chunk_ready[c]) {
            u32 vb0 = contador_vblank(); int intr = DI();
            esperando_rom_ps2++; s_wait_count++; if (intr) EI();
            while (!s_chunk_ready[c] && !s_stream_fatal) { s_wanted_chunk = (s32) c; DelayThread(500); }
            intr = DI(); esperando_rom_ps2--; s_wait_vblanks += contador_vblank() - vb0; if (intr) EI();
        }
    }
}

void ps2_rom_get_progress(u32 *loaded, u32 *total)
{
    if (loaded != NULL) *loaded = s_chunks_loaded;
    if (total != NULL) *total = s_total_chunks;
}
