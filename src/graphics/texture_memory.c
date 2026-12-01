#include <kernel.h>
#include <stdio.h>
#include <string.h>

#include <ultra64.h>
#include <PR/gbi.h>
#include <gsKit.h>

#include "graphics/gs_renderer.h"
#include "system/ps2_system.h"
#include "graphics/texture_memory.h"
#include "graphics/giant_screens.h"
#include "system/profiling.h"
#include "texture_memory/tmem_loads.inc.c"
#include "texture_memory/decode_and_cache.inc.c"
#include "texture_memory/prepare_texture.inc.c"