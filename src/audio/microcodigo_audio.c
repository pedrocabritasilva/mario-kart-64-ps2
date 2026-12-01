#include <stdio.h>
#include <string.h>

#include <ultra64.h>
#include <PR/abi.h>

#include "audio/microcodigo_audio.h"
#ifdef SMK64_DEV
#include "system/sistema_ps2.h"
#endif
#include "audio_microcode/mezcla_y_adpcm.inc.c"
#include "audio_microcode/ejecutar_tareas.inc.c"