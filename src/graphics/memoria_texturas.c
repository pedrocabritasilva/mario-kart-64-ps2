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
#include "texture_memory/cargas_tmem.inc.c"
#include "texture_memory/decodificar_y_cache.inc.c"
#include "texture_memory/preparar_textura.inc.c"