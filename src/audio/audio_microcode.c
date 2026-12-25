#include <stdio.h>
#include <string.h>

#include <ultra64.h>
#include <PR/abi.h>

#include "audio/audio_microcode.h"
#ifdef MK64PS2_DEV
#include "system/ps2_system.h"
#endif
#include "audio_microcode/mix_and_adpcm.inc.c"
#include "audio_microcode/execute_tasks.inc.c"