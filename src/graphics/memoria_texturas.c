#include <kernel.h>
#include <stdio.h>
#include <string.h>

#include <ultra64.h>
#include <PR/gbi.h>
#include <gsKit.h>

#include "graphics/sintetizador_gs.h"
#include "system/sistema_ps2.h"
#include "graphics/memoria_texturas.h"
#include "graphics/pantallas_gigantes.h"
#include "system/perfilado.h"
#include "texture_memory/tmem_loads.inc.c"
#include "texture_memory/decode_and_cache.inc.c"
#include "texture_memory/prepare_texture.inc.c"