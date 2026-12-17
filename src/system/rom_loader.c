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
#define CHUNK_BYTES         (64u * 1024u)
#define SECTORS_PER_CHUNK   (CHUNK_BYTES / 2048u)
#define CACHE_SLOTS         64
#define CD_READ_TIMEOUT_MS  10000

extern u8 __rom_head_end[];
static u8 *s_stream_base;
static u32 s_stream_size;
static u32 s_total_chunks;

/* 1 MB (16 x 64 KB) LRU sector window in EE RAM (frees ~13.4 MB EE RAM) */
static u8 s_cache_mem[CACHE_SLOTS][CHUNK_BYTES] __attribute__((aligned(64)));
static s32 s_cache_chunk[CACHE_SLOTS];
static u32 s_cache_age[CACHE_SLOTS];
static u32 s_cache_tick = 1;
static s32 s_io_sema = -1;

static int s_from_disc;
static u32 s_rom_start_lsn;
static FILE *s_host_file;
static void *s_splash_buffer;
static u32 s_splash_size;

int ps2_rom_is_loaded(void) { return 1; }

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

static int read_rom_chunk_into(u32 chunk_idx, void *dst)
{
    u32 off = chunk_idx * CHUNK_BYTES;
    if (s_from_disc) {
        sceCdRMode mode = { 16, SCECdSpinNom, SCECdSecS2048, 0 };
        int attempt;
        for (attempt = 0; attempt < 8; attempt++) {
            if (sceCdRead(s_rom_start_lsn + chunk_idx * SECTORS_PER_CHUNK, SECTORS_PER_CHUNK, dst, &mode)) {
                if (wait_cd_ready(CD_READ_TIMEOUT_MS) && sceCdGetError() == SCECdErNO) return 1;
            }
            DelayThread(20000);
        }
        return 0;
    }
    if (fseek(s_host_file, (long) off, SEEK_SET) != 0) return 0;
    return fread(dst, 1, CHUNK_BYTES, s_host_file) == CHUNK_BYTES;
}

static const u8 *fetch_cached_chunk(u32 chunk_idx)
{
    int i, victim = 0;
    for (i = 0; i < CACHE_SLOTS; i++) {
        if (s_cache_chunk[i] == (s32) chunk_idx) {
            s_cache_age[i] = s_cache_tick++;
            return s_cache_mem[i];
        }
        if (s_cache_age[i] < s_cache_age[victim]) victim = i;
    }
    if (!read_rom_chunk_into(chunk_idx, s_cache_mem[victim])) {
        detener_por_error("failed to read MK64ROM.BIN chunk from disc");
    }
    s_cache_chunk[victim] = (s32) chunk_idx;
    s_cache_age[victim] = s_cache_tick++;
    return s_cache_mem[victim];
}

int ps2_rom_read_to(uintptr_t dev_addr, void *dst, u32 size)
{
    const u8 *p = (const u8 *) dev_addr;
    u8 *out = (u8 *) dst;
    if (size == 0) return 1;
    if (p + size <= s_stream_base) {
        if (out != p) memmove(out, p, size);
        return 1;
    }
    if (p < s_stream_base) {
        u32 head = (u32) (s_stream_base - p);
        if (out != p) memmove(out, p, head);
        p += head;
        out += head;
        size -= head;
    }
    if (s_io_sema >= 0) WaitSema(s_io_sema);
    while (size > 0) {
        u32 rel = (u32) (p - s_stream_base);
        u32 chunk = rel / CHUNK_BYTES;
        u32 off = rel % CHUNK_BYTES;
        u32 take = CHUNK_BYTES - off;
        const u8 *blk;
        if (take > size) take = size;
        if (chunk >= s_total_chunks) detener_por_error("ROM read past MK64ROM.BIN end");
        blk = fetch_cached_chunk(chunk);
        memcpy(out, blk + off, take);
        p += take;
        out += take;
        size -= take;
    }
    if (s_io_sema >= 0) SignalSema(s_io_sema);
    return 1;
}

int ps2_rom_init(const char *boot_path)
{
    ee_sema_t sema;
    int i;
    s_stream_base = __rom_head_end;
    s_stream_size = (__rom_end > __rom_head_end) ? (u32) (__rom_end - __rom_head_end) : 0u;
    s_total_chunks = (s_stream_size + CHUNK_BYTES - 1u) / CHUNK_BYTES;
    for (i = 0; i < CACHE_SLOTS; i++) { s_cache_chunk[i] = -1; s_cache_age[i] = 0; }
    memset(&sema, 0, sizeof(sema));
    sema.init_count = 1;
    sema.max_count = 1;
    s_io_sema = CreateSema(&sema);

    if (s_stream_size == 0) {
        preload_splash_stdio();
        if (s_splash_buffer == NULL && (boot_path == NULL || strncmp(boot_path, "cdrom", 5) == 0)) {
            sceCdInit(SCECdINoD); sceCdDiskReady(0);
            preload_splash_from_disc();
        }
        return 1;
    }
    s_from_disc = boot_path != NULL && strncmp(boot_path, "cdrom", 5) == 0;
    if (!s_from_disc) { s_host_file = fopen(HOST_ROM_PATH, "rb"); s_from_disc = s_host_file == NULL; }
    if (s_from_disc) {
        sceCdlFILE fp;
        sceCdInit(SCECdINoD); sceCdDiskReady(0);
        preload_splash_from_disc();
        if (!sceCdSearchFile(&fp, DISC_ROM_PATH) || fp.size < s_stream_size) return 0;
        s_rom_start_lsn = fp.lsn;
    } else {
        preload_splash_stdio();
    }
    return 1;
}

void ps2_rom_wait_range(const void *addr, u32 size)
{
    (void) addr;
    (void) size;
}

void ps2_rom_get_progress(u32 *loaded, u32 *total)
{
    if (loaded != NULL) *loaded = s_total_chunks;
    if (total != NULL) *total = s_total_chunks;
}
volatile int esperando_rom_ps2 = 0;
