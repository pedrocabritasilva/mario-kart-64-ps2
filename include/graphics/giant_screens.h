#ifndef GRAFICOS_PANTALLAS_GIGANTES_H
#define GRAFICOS_PANTALLAS_GIGANTES_H

#include "gs_textures.h"

void copy_giant_screen(int x, int y, int w, int h, const void *objetivo);
void reset_giant_screens(void);

/* Renderizador: al empezar cada frame, antes de dibujar. */
void begin_giant_screens_frame(void);
/* Renderizador: al terminar de dibujar el frame (en hires las copias van aqui). */
void end_giant_screens_frame(void);
int find_giant_screen(const void *orig_, TextureInfo *salida);

extern int ps2_jumbo_tint;
void update_jumbotron_screen(int x, int y, int w, int h, const void *base_target);
#define BYTES_VRAM_PANTALLAS_GIGANTES (128 * 1024)

#endif
