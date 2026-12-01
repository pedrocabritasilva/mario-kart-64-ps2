#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <ultra64.h>
#include <PR/gbi.h>
#include <gsKit.h>

#include "graphics/combinador_color.h"
#include "graphics/interprete_f3dex.h"
#include "graphics/sintetizador_gs.h"
#include "system/sistema_ps2.h"
#include "graphics/memoria_texturas.h"
#include "graphics/pantallas_gigantes.h"
#include "graphics/menu_video_ps2.h"
#include "system/perfilado.h"
#include "system/cronometro_fases.h"
#include <game/definiciones.h>
#include "system/bucle_principal.h" /* struct GfxPool: direcciones del pool de graficos */
#include "debug/guiones_prueba.h"
#ifdef SMK64_MEDIDOR
#include "debug/medidor_rendimiento.h"
#endif
/* Diagnostico del combinador (diagnostico_cc.inc.c) */
#ifdef SMK64_DIAG_CC
struct VtxColor;
static u32 diag_timg_seg;
static int diag_es_rect, diag_blanco;
static void diag_combinador(const u8 sh[4], const struct VtxColor *o);
#define DIAG_CC(sh, o) diag_combinador(sh, o)
#define DIAG_CC_ESTADO(rect, blanco) (diag_es_rect = (rect), diag_blanco = (blanco))
#define DIAG_CC_TIMG(w1) (diag_timg_seg = (w1))
#else
#define DIAG_CC(sh, o) ((void) 0)
#define DIAG_CC_ESTADO(rect, blanco) ((void) 0)
#define DIAG_CC_TIMG(w1) ((void) 0)
#endif

#include "f3dex_interpreter/matrices_y_vertices.inc.c"
#include "f3dex_interpreter/combinador_y_recorte.inc.c"
#include "f3dex_interpreter/cache_matrices_y_ordenes.inc.c"
#include "f3dex_interpreter/listas_dibujo.inc.c"
#include "f3dex_interpreter/tarea_graficos.inc.c"
#include "f3dex_interpreter/diagnostico_cc.inc.c"