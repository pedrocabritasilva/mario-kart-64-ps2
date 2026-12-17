#include <stdio.h>
#include <stdlib.h>
long leer_archivo(const char *path, unsigned char **buf) {
    FILE *f = fopen(path, "rb"); long sz;
    if (!f) return -1;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    *buf = malloc((size_t) sz);
    if (!*buf) { fclose(f); return -1; }
    if (fread(*buf, 1, (size_t) sz, f) != (size_t) sz) { free(*buf); fclose(f); return -1; }
    fclose(f); return sz;
}
long escribir_archivo(const char *path, unsigned char *buf, long sz) {
    FILE *f = fopen(path, "wb"); long w;
    if (!f) return -1;
    w = (long) fwrite(buf, 1, (size_t) sz, f); fclose(f); return w;
}
#include "../src/system/tkmk00.c"
