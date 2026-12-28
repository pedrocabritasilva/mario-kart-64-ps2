#ifndef DEPURACION_TEXTO_PANTALLA_H
#define DEPURACION_TEXTO_PANTALLA_H

#include <tamtypes.h>

#define TEXT_TEX_WIDTH 256
/* 96 filas */
#define TEXT_TEX_HEIGHT  128
#define TEXT_GS_HEIGHT_LOG2  7
#define TEXTO_ANCHO_LETRA   6 /* 5 de glifo + 1 de separacion */
#define TEXT_LINE_HEIGHT    8 /* 7 de glifo + 1 de separacion */
#define TEXT_COLUMNS      (TEXT_TEX_WIDTH / TEXTO_ANCHO_LETRA)
#define TEXTO_LINEAS        (TEXT_TEX_HEIGHT / TEXT_LINE_HEIGHT)

/* Colores CT32 (A en el byte alto */
#define TEXT_WHITE   0x80FFFFFFu
#define TEXT_GREEN    0x8040FF40u
#define TEXT_ORANGE 0x800088FFu
#define TEXT_YELLOW 0x8000E0FFu
#define TEXT_RED     0x800080FFu

typedef struct {
    u32 pixels[TEXT_TEX_WIDTH * TEXT_TEX_HEIGHT] __attribute__((aligned(16)));
    u32 vram;          /* direccion en bytes de la copia en VRAM */
    int upload_pending;
} __attribute__((aligned(64))) TextTexture;

void text_clear(TextTexture *tex);
/* Escribe una linea (se corta en TEXT_COLUMNS) */
void text_write_line(TextTexture *tex, int linea, const char *cadena, u32 color);
void texto_dibujar(TextTexture *tex, float x, float y, int lineas);

#endif
