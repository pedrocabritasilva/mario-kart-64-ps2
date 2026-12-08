#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <ultra64.h>
#include <PR/gbi.h>
#include <gsKit.h>

#include "graphics/color_combiner.h"
#include "graphics/f3dex_interpreter.h"
#include "graphics/gs_renderer.h"
#include "system/ps2_system.h"
#include "graphics/texture_memory.h"
#include "graphics/giant_screens.h"
#include "graphics/ps2_video_menu.h"
#include "system/profiling.h"
#include "system/phase_timer.h"
#include <game/definiciones.h>
#include "system/main.h" /* struct GfxPool: direcciones del pool de graficos */
#include "debug/test_scripts.h"
#ifdef SMK64_MEDIDOR
#include "debug/perf_meter.h"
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

#include "f3dex_interpreter/matrices_and_vertices.inc.c"
#include "f3dex_interpreter/combiner_and_clipping.inc.c"
#include "f3dex_interpreter/matrix_and_command_cache.inc.c"
#include "f3dex_interpreter/displaylists.inc.c"
#include "f3dex_interpreter/tarea_graficos.inc.c"
#include "f3dex_interpreter/diagnostico_cc.inc.c"