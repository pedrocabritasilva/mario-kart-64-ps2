# Mario Kart 64 PS2 Port
#
#   make                 ELF final (build/ps2/SLUS_999.99) + build/ps2/MK64ROM.BIN
#   make iso             imagen ISO para OPL o PCSX2 (releases/)
#   make DEBUG=1         panel de rendimiento y registro (build/ps2/debug)
#   make DEV=1           DEBUG + registro y guiones por host: (build/ps2/dev)
#   make MONOLITICO=1    un solo ELF con toda la ROM adentro
#   make test            pruebas en el PC
#   make clean           borra build/ps2

ifeq ($(PS2SDK),)
  $(error PS2SDK no definido: ejecuta '. tools/env.sh')
endif
PS2DEV ?= /usr/local/ps2dev

BUILD   := build/ps2
PREFIX  := mips64r5900el-ps2-elf-
CC      := $(PREFIX)gcc
AS      := $(PREFIX)as
LD      := $(PREFIX)ld
OBJCOPY := $(PREFIX)objcopy
NM      := $(PREFIX)nm
STRIP   := $(PREFIX)strip
PYTHON  ?= python3

HERRAMIENTAS := build/tools
MIO0TOOL     := $(HERRAMIENTAS)/mio0
DLPACKER     := $(HERRAMIENTAS)/displaylist_packer

V ?= @
ifeq ($(V),1)
  V :=
endif

# --- Opciones -------------------------------------------------------------------

# ROM_STREAM=1: la ROM grande va en MK64ROM.BIN y se carga en segundo plano.
DEV ?= 0
DEBUG ?= $(DEV)
MONOLITICO ?= 0
ifeq ($(MONOLITICO),1)
  ROM_STREAM := 0
endif
ROM_STREAM ?= $(if $(filter 1,$(DEV)),0,1)
BUILD_ID ?= 2026-09-25
DEFINES := -D_LANGUAGE_C -D_EE -DTARGET_PS2=1 -DVERSION_US=1 -DF3DEX_GBI=1 -DF3D_OLD=1 \
           -DNON_MATCHING=1 -DAVOID_UB=1 -DSMK64_ROM_STREAM=$(ROM_STREAM) $(EXTRA_DEFINES)
OBJDIR := $(BUILD)
ifeq ($(DEV),1)
  DEFINES += -DSMK64_DEV=1 -DSMK64_DEBUG=1 -DPS2_BUILD_ID=\"$(BUILD_ID)-dev\"
  OBJDIR  := $(BUILD)/dev
else ifeq ($(DEBUG),1)
  DEFINES += -DSMK64_DEBUG=1 -DPS2_BUILD_ID=\"$(BUILD_ID)-debug\"
  OBJDIR  := $(BUILD)/debug
else
  DEFINES += -DPS2_BUILD_ID=\"$(BUILD_ID)\"
endif
ifeq ($(MONOLITICO),1)
  OBJDIR  := $(OBJDIR)/monolitico
endif
# Pagina de audio en el panel (solo DEBUG o DEV)
DEBUG_AUDIO ?= 0
ifeq ($(DEBUG_AUDIO),1)
  ifneq ($(DEBUG),1)
    $(error DEBUG_AUDIO=1 necesita DEBUG=1 o DEV=1)
  endif
  DEFINES += -DSMK64_DEBUG_AUDIO=1
  OBJDIR  := $(OBJDIR)/debug_audio
endif
# Panel de rendimiento en pantalla (L3 + R3)
MEDIDOR ?= 1
ifeq ($(MEDIDOR),1)
  EXTRA_SRC += src/debug/perf_meter.c \
               src/debug/mem_stats.c
  DEFINES += -DSMK64_MEDIDOR=1
endif
# Los guiones de prueba (DEV) registran la memoria con la orden "memoria"
ifeq ($(DEV)$(MEDIDOR),10)
  EXTRA_SRC += src/debug/mem_stats.c
endif

# build/ps2/be primero: texturas u16 con los bytes invertidos
INCLUDES := -I$(BUILD)/be -Iinclude -Iinclude/libultra -I$(BUILD) -I$(BUILD)/include -Isrc -I. \
            -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -I$(PS2DEV)/gsKit/include
ifneq ($(EXTRA_INCLUDES),)
  INCLUDES += $(EXTRA_INCLUDES)
endif

WARNINGS := -Wall -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function \
            -Wno-missing-braces -Wno-unknown-pragmas -Wno-main -Wno-builtin-declaration-mismatch \
            -Wno-maybe-uninitialized -Wno-array-bounds -Wno-stringop-overflow -Wno-int-conversion \
            -Wno-incompatible-pointer-types -Wno-implicit-function-declaration -Wno-pointer-sign \
            -Wno-address-of-packed-member -Wno-format -Wno-parentheses

# Versioning contract: clean commits use short git hash; dirty trees auto-increment YYYYMMDD_RC<N>.
SMK64_VERSION_TAG := $(shell RC=$(RC) sh tools/build_tag.sh)

OPT      ?= -O2 -fno-math-errno -ffinite-math-only
CFLAGS   := $(OPT) -DSMK64_BUILD_ID=\"$(SMK64_VERSION_TAG)\" -DSMK64_BUILD_DATE=\"$(shell date +%Y-%m-%d_%H:%M)\" -G0 -ffunction-sections -fdata-sections -fno-strict-aliasing -fno-common -fwrapv -ffast-math -fno-reciprocal-math $(WARNINGS) $(DEFINES) $(INCLUDES)
DATAFLAGS := -O1 -G0 -fno-toplevel-reorder -fno-common -fno-zero-initialized-in-bss -w $(DEFINES) $(INCLUDES)
ASFLAGS  := -G0 -msingle-float -march=r5900 -I include/game -I . -I $(BUILD) --defsym VERSION_US=1

LDFLAGS  := -T config/ps2.ld -L$(BUILD) -L$(PS2SDK)/ee/lib -L$(PS2DEV)/gsKit/lib \
            -Wl,-zmax-page-size=128 -Wl,--gc-sections -Wl,-Map,$(OBJDIR)/smk64.map
# Software double precision: fast paths first
SOFTDOUBLE_RAPIDO := __adddf3 __subdf3 __muldf3 __extendsfdf2 __truncdfsf2 __floatsidf __fixdfsi \
                     __ltdf2 __gtdf2 __ledf2 __gedf2 __eqdf2 __nedf2
LDFLAGS += $(foreach f,$(SOFTDOUBLE_RAPIDO),-Wl,--wrap=$(f))
ifneq ($(findstring SMK64_PROF,$(EXTRA_DEFINES)),)
  LDFLAGS += -Wl,--wrap=memcpy -Wl,--wrap=memset -Wl,--wrap=__divdf3
endif
LIBS     := -lgskit_toolkit -lgskit -ldmakit -laudsrv -lpad -lmtap -lmc -lcdvd -ldebug -leedebug -lpatches -lpoweroff -lkernel -lm -lc

# --- Codigo (en este orden de enlace) ------------------------------------------------

JUEGO_SRC := \
  src/system/main.c src/racing/race_setup.c src/system/profiler.c \
  src/system/crash_screen.c src/racing/animation.c src/racing/replays.c \
  src/racing/camera.c src/graphics/draw_player.c src/graphics/kart_textures.c \
  src/racing/player_control.c src/racing/spawn_players.c src/racing/surface_physics.c \
  src/graphics/gbi_macros.c src/system/math_util_2.c src/graphics/draw_objects.c \
  src/racing/objects_and_effects.c src/racing/object_variables.c src/racing/init_hud_and_objects.c \
  src/racing/update_objects.c src/racing/object_utils.c src/racing/effects.c \
  src/racing/spectator_camera.c src/graphics/lights_vertices_800AF9B0.c src/menus/menus.c \
  src/system/save.c \
  src/audio/synthesis.c src/audio/heap.c src/audio/load.c src/audio/playback.c \
  src/audio/effects.c src/audio/seq_player.c src/audio/external.c \
  src/audio/eu_port.c src/audio/data.c src/audio/session_settings.c \
  src/data/path_metadata.c src/data/kart_attributes.c src/data/player_vertices_and_lists.c \
  src/data/lights_800E45C0.c src/data/vertices_800E8700.c \
  src/memory/memory_pool.c src/memory/random.c src/memory/buffers.c \
  src/memory/gfx_output_buffer.c src/memory/audio_heap.c src/memory/trig_tables.c \
  src/racing/race_logic.c src/graphics/draw_courses.c src/racing/actors.c \
  src/graphics/sky_and_splitscreen.c src/memory/memory.c src/racing/collision.c \
  src/racing/actors_extended.c src/system/math_util.c \
  src/data/course_table.c \
  src/ending/credits_loop.c src/ending/podium_actors.c src/ending/ceremony_camera.c \
  src/ending/ceremony_load.c src/ending/draw_podium.c src/ending/ceremony_and_credits.c \
  src/ending/ceremony_rdp_init.c

# Texto japones: el juego lo espera en EUC-JP (tambien sus partes .inc.c)
JP_SRC := src/racing/ai/vehicle_and_camera_ai.c src/menus/menu_items.c src/ending/credits.c
JP_PARTES := $(foreach f,$(JP_SRC),$(wildcard $(basename $(f))/*.inc.c))
# Rebuild JP menu_items.o whenever any included .inc.c file changes
$(OBJDIR)/jp/src/menus/menu_items.o: $(JP_PARTES)

# libultra portable (matematicas, printf, cadenas, tablas)
LIBULTRA_SRC := \
  src/system/libultra/guOrthoF.c src/system/libultra/guRotateF.c src/system/libultra/guScaleF.c \
  src/system/libultra/guPerspectiveF.c src/system/libultra/guLookAtF.c \
  src/system/libultra/guTranslateF.c src/system/libultra/guMtxCatL.c src/system/libultra/guMtxF2L.c \
  src/system/libultra/guNormalize.c src/system/libultra/guMtxCatF.c \
  src/system/libultra/math/sinf.c src/system/libultra/math/cosf.c src/system/libultra/_Printf.c \
  src/system/libultra/sprintf.c src/system/libultra/string.c src/system/libultra/_Litob.c \
  src/system/libultra/_Ldtob.c src/system/libultra/ldiv.c src/system/libultra/crc.c \
  src/system/libultra/osViTable.c src/system/libultra/osViData.c

# Capa de PS2: lo que en la N64 hacia el hardware
PS2_SRC := \
  src/audio/audio_output.c src/audio/audio_microcode.c src/debug/audio_debug.c \
  src/debug/audio_monitor.c src/debug/test_scripts.c src/graphics/color_combiner.c \
  src/debug/debug.c src/system/decompress.c src/graphics/f3dex_interpreter.c \
  src/graphics/gs_renderer.c \
	src/graphics/ps2_ui.c src/input/controllers.c src/input/multitap.c src/input/rumble.c src/system/ps2_boot.c \
  src/system/memory_card.c src/system/hardware.c src/system/threads.c \
  src/system/vi.c src/system/physics_timing.c src/system/rom_loader.c \
  src/system/rsp_tasks.c src/debug/cpu_sampler.c src/system/ps2_save.c \
  src/system/segments.c src/system/double_precision.c src/system/phase_timer.c \
  src/graphics/gs_textures.c src/graphics/giant_screens.c src/graphics/ps2_video_menu.c src/debug/screen_text.c \
  src/racing/ai/vehicle_paths.c \
  src/system/tkmk00.c src/system/mio0.c $(EXTRA_SRC)

# Caminos 2D del tren y del barco, calculados al compilar
CAMINOS := $(BUILD)/vehicle_paths_table.h
CAMINOS_SRC := assets/courses/kalimari_desert/course_data.c assets/courses/dks_jungle_parkway/course_data.c

CODE_OBJS := $(addprefix $(OBJDIR)/,$(JUEGO_SRC:.c=.o) $(LIBULTRA_SRC:.c=.o) $(PS2_SRC:.c=.o)) \
             $(OBJDIR)/src/data/embedded_data.o $(addprefix $(OBJDIR)/jp/,$(JP_SRC:.c=.o))

# --- Datos de la ROM --------------------------------------------------------------

PISTAS := mario_raceway choco_mountain bowsers_castle banshee_boardwalk yoshi_valley frappe_snowland \
          koopa_troopa_beach royal_raceway luigi_raceway moo_moo_farm toads_turnpike kalimari_desert \
          sherbet_land rainbow_road wario_stadium block_fort skyscraper double_deck dks_jungle_parkway big_donut

KARTS := luigi mario yoshi peach wario toad donkey_kong bowser

ROM_ASM := $(addprefix src/data/karts/kart_,$(addsuffix .s,$(KARTS))) \
           src/data/other_textures.s src/data/select_textures.s src/data/font_textures.s \
           src/data/tkmk00_textures.s src/data/music_sequences.s src/data/instrument_sets.s
ROM_C    := src/data/textures.c src/data/data_segment_2.c assets/courses/staff_ghosts.c \
            $(foreach p,$(PISTAS),assets/courses/$(p)/course_offsets.c)

MIO0_ELFS := $(BUILD)/assets/common/common_data.elf \
             $(BUILD)/assets/ending/ceremony_data.elf \
             $(BUILD)/assets/startup_logo/startup_logo.elf \
             $(foreach p,$(PISTAS),$(BUILD)/assets/courses/$(p)/course_data.elf)

ROM_OBJS := $(addprefix $(BUILD)/,$(ROM_ASM:.s=.o) $(ROM_C:.c=.o)) \
            $(BUILD)/sound/instrument_banks.o $(BUILD)/sound/audio_samples.o \
            $(BUILD)/assets/common/common_data.mio0.o \
            $(BUILD)/assets/ending/ceremony_data.mio0.o \
            $(BUILD)/assets/startup_logo/startup_logo.mio0.o \
            $(foreach p,$(PISTAS),$(BUILD)/assets/courses/$(p)/course_data.mio0.o \
                                  $(BUILD)/assets/courses/$(p)/geografia.mio0.o)

SWAP_STAMP := $(BUILD)/be/.stamp
# Changing options recompiles src
FLAGS_STAMP := $(OBJDIR)/.cflags_$(shell echo '$(CFLAGS)' | md5sum | cut -c1-12)
ELF        := $(OBJDIR)/mk64.elf

# --- Targets ----------------------------------------------------------------------

.PHONY: all elf iso clean tools test
.NOTINTERMEDIATE:

all: elf

elf: $(ELF)

# ISO: assets/disc (SYSTEM.CNF) + ELF + ROM, empaquetado con mkisofs
ISO_BASE     := SLUS_999.99.MarioKart64PS2_$(SMK64_VERSION_TAG)$(if $(filter 1,$(DEBUG)),_DEBUG).iso
ISO_NAME     := releases/$(ISO_BASE)
ISO_STAGE    := $(OBJDIR)/iso
ISO_OPL      := releases/disc/OPL/CD
iso: $(ELF)
	$(if $(filter 1,$(RC)),,$(if $(shell git status --porcelain),$(error Working tree has uncommitted changes! Commit and push to GitHub first, or pass RC=1 for a temporary test ISO)))
	@echo "  ISO     $(ISO_NAME)"
	$(V)rm -rf $(ISO_STAGE) && cp -r assets/disc $(ISO_STAGE)
	$(V)cp $(OBJDIR)/SLUS_999.99 $(ISO_STAGE)/SLUS_999.99
	$(if $(filter 1,$(ROM_STREAM)),$(V)cp $(OBJDIR)/MK64ROM.BIN $(ISO_STAGE)/MK64ROM.BIN)
	$(V)$(PYTHON) tools/build_boot_splash.py assets/ps2_splash $(ISO_STAGE)/SPLASH.RAW
	$(V)mkdir -p $(ISO_OPL)
	$(V)mkisofs -quiet -o $(ISO_NAME) -iso-level 2 -V SMK64_PS2 $(ISO_STAGE)/
	$(V)cp $(ISO_NAME) $(ISO_OPL)/$(ISO_BASE)
	-@explorer.exe "$$(wslpath -w releases)" >/dev/null 2>&1 || true

tools: $(MIO0TOOL) $(DLPACKER)

clean:
	rm -rf $(BUILD) $(HERRAMIENTAS)

# Pruebas en el PC: combinador de color y caminos del tren y del barco
PRUEBAS := $(BUILD)/pruebas
test: $(CAMINOS)
	@mkdir -p $(PRUEBAS)
	$(V)gcc -std=gnu99 -Wall -Wextra -O1 -D_LANGUAGE_C -DF3DEX_GBI -DTARGET_PS2 -Iinclude -Iinclude/libultra \
	    -o $(PRUEBAS)/test_combiner tools/tests/test_combiner.c src/graphics/color_combiner.c -lm
	$(V)$(PRUEBAS)/test_combiner
	$(V)gcc -std=gnu99 -Wall -O2 -fno-math-errno -ffinite-math-only -fno-math-errno -ffinite-math-only -ffp-contract=off -I$(BUILD) -DTABLA='"vehicle_paths_table.h"' \
	    -o $(PRUEBAS)/test_vehicle_paths tools/tests/test_vehicle_paths.c -lm
	$(V)$(PRUEBAS)/test_vehicle_paths

# --- PC Tools -----------------------------------------------------------------------

HOST_CFLAGS := -Iinclude -Wall -Wextra -Wno-unused-parameter -pedantic -std=c99 -O2 -fno-math-errno -ffinite-math-only -fno-math-errno -ffinite-math-only -s

$(MIO0TOOL): src/system/mio0.c include/system/mio0.h
	@mkdir -p $(dir $@)
	$(V)gcc $(HOST_CFLAGS) -DMIO0_STANDALONE $< -o $@

$(DLPACKER): tools/displaylist_packer.c
	@mkdir -p $(dir $@)
	$(V)gcc $(HOST_CFLAGS) -Wno-unused-result -Iinclude/libultra -DF3DEX_GBI=1 -D_LANGUAGE_C=1 $< -o $@

# --- Texturas u16 con los bytes invertidos -------------------------------------------

SWAP_SOURCES := $(shell find src assets -name '*.c' 2>/dev/null)
$(SWAP_STAMP): tools/endian_swap_textures.py $(SWAP_SOURCES)
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) tools/endian_swap_textures.py --stamp $@ $(BUILD)/be src assets

# --- Compilacion ----------------------------------------------------------------------

$(BUILD)/jp/%.c: %.c
	@mkdir -p $(dir $@)
	$(V)iconv -f UTF-8 -t EUC-JP $< > $@

$(addprefix $(BUILD)/jp/,$(JP_PARTES)): $(BUILD)/jp/%: %
	@mkdir -p $(dir $@)
	$(V)iconv -f UTF-8 -t EUC-JP $< > $@

$(addprefix $(OBJDIR)/jp/,$(JP_SRC:.c=.o)): $(addprefix $(BUILD)/jp/,$(JP_PARTES))

$(OBJDIR)/jp/%.o: $(BUILD)/jp/%.c $(FLAGS_STAMP) $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC(jp)  $<"
	$(V)$(CC) $(CFLAGS) -iquote $(dir $(patsubst $(BUILD)/jp/%,%,$<)) -MMD -MP -c $< -o $@

$(FLAGS_STAMP):
	@mkdir -p $(dir $@)
	@rm -f $(OBJDIR)/.cflags_*
	@touch $@

ifneq ($(OBJDIR),$(BUILD))
$(OBJDIR)/src/graphics/%.o: src/graphics/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(V)$(CC) $(CFLAGS) -O3 -c $< -o $@

$(OBJDIR)/src/audio/%.o: src/audio/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(V)$(CC) $(CFLAGS) -O3 -c $< -o $@

$(OBJDIR)/src/racing/%.o: src/racing/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(V)$(CC) $(CFLAGS) -O3 -c $< -o $@

$(OBJDIR)/src/graphics/%.o: src/graphics/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(V)$(CC) $(CFLAGS) -O3 -c $< -o $@

$(OBJDIR)/src/audio/%.o: src/audio/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(V)$(CC) $(CFLAGS) -O3 -c $< -o $@

$(OBJDIR)/src/racing/%.o: src/racing/%.c $(FLAGS_STAMP)
	@mkdir -p $(dir $@)
	$(V)$(CC) $(CFLAGS) -O3 -c $< -o $@

$(OBJDIR)/%.o: %.c $(FLAGS_STAMP) $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC      $<"
	$(V)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
endif

$(BUILD)/%.o: %.c $(FLAGS_STAMP) $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC      $<"
	$(V)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/SPLASH.RAW: tools/build_boot_splash.py $(wildcard assets/ps2_splash)
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) tools/build_boot_splash.py assets/ps2_splash $@

$(BUILD)/icono_partida.ico: tools/create_icon.py
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) $< $@

$(OBJDIR)/src/data/embedded_data.o: src/data/embedded_data.s $(BUILD)/icono_partida.ico
	@mkdir -p $(dir $@)
	$(V)$(AS) $(ASFLAGS) -I$(PS2SDK)/iop/irx -I$(BUILD) --MD $(@:.o=.d) -o $@ $<

$(OBJDIR)/src/racing/ai/vehicle_paths.o: $(CAMINOS)

$(CAMINOS): tools/generate_vehicle_paths.py $(CAMINOS_SRC)
	@mkdir -p $(dir $@)
	@echo "  GEN     $@"
	$(V)$(PYTHON) tools/generate_vehicle_paths.py $@
$(OBJDIR)/src/racing/ai/caminos_vehiculos.o: $(CAMINOS)

TKMK00_HOST_TOOL := $(BUILD)/tools/tkmk00_tool
$(TKMK00_HOST_TOOL): tools/tkmk00_host.c src/system/tkmk00.c
	@mkdir -p $(dir $@)
	$(V)gcc $(HOST_CFLAGS) -DTKMK00_STANDALONE $< -o $@

UNPACK_STAMP := $(BUILD)/raw_assets/.stamp
$(UNPACK_STAMP): tools/unpack_mio0_assets.py $(TKMK00_HOST_TOOL) $(ROM_ASM)
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) tools/unpack_mio0_assets.py $@ $(BUILD) $(TKMK00_HOST_TOOL) $(ROM_ASM)

$(addprefix $(BUILD)/gen_s/,$(ROM_ASM)): $(UNPACK_STAMP)
$(addprefix $(BUILD)/,$(ROM_ASM:.s=.o)): $(BUILD)/%.o: $(BUILD)/gen_s/%.s $(UNPACK_STAMP)
	@mkdir -p $(dir $@)
	@echo "  AS(raw) $<"
	$(V)$(AS) $(ASFLAGS) --MD $(@:.o=.d) -o $@ $<

$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	@echo "  AS      $<"
	$(V)$(AS) $(ASFLAGS) --MD $(@:.o=.d) -o $@ $<

# Datos: todo a .data (ver DATAFLAGS)
$(addprefix $(BUILD)/,$(ROM_C:.c=.o)): $(BUILD)/%.o: %.c $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC(dat) $<"
	$(V)$(CC) $(DATAFLAGS) -MMD -MP -c $< -o $@

# --- Segmentos comprimidos con MIO0 -------------------------------------------------
# Cada bloque se enlaza en su direccion segmentada, se extrae y se comprime.

$(BUILD)/%.data.o: %.c $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC(dat) $<"
	$(V)$(CC) $(DATAFLAGS) -MMD -MP -c $< -o $@

define SEG_ELF
	$(V)$(LD) -e 0 -T config/segmento_datos.ld --section-start=.data=$(1) $(2) -o $@ $< --no-check-sections
endef

$(BUILD)/assets/common/common_data.elf: $(BUILD)/assets/common/common_data.data.o
	$(call SEG_ELF,0x0D000000,)
$(BUILD)/assets/ending/ceremony_data.elf: $(BUILD)/assets/ending/ceremony_data.data.o
	$(call SEG_ELF,0x0B000000,)
$(BUILD)/assets/startup_logo/startup_logo.elf: $(BUILD)/assets/startup_logo/startup_logo.data.o
	$(call SEG_ELF,0x06000000,)

$(BUILD)/assets/courses/%/textures.linkonly.elf: $(BUILD)/assets/courses/%/textures.linkonly.data.o
	$(call SEG_ELF,0x05000000,)
$(BUILD)/assets/courses/%/displaylists.inc.elf: $(BUILD)/assets/courses/%/displaylists.inc.data.o \
                                                  $(BUILD)/assets/courses/%/textures.linkonly.elf
	$(call SEG_ELF,0x07000000,-R $(BUILD)/assets/courses/$*/textures.linkonly.elf)
$(BUILD)/assets/courses/%/vertices.inc.elf: $(BUILD)/assets/courses/%/vertices.inc.data.o
	$(call SEG_ELF,0x0F000000,)
$(BUILD)/assets/courses/%/course_data.elf: $(BUILD)/assets/courses/%/course_data.data.o \
                                            $(BUILD)/assets/courses/%/displaylists.inc.elf
	$(call SEG_ELF,0x06000000,-R $(BUILD)/assets/courses/$*/displaylists.inc.elf)

# Los .inc.c de cada pista se compilan como unidad propia
$(BUILD)/assets/courses/%.inc.data.o: assets/courses/%.inc.c $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC(dat) $<"
	$(V)$(CC) $(DATAFLAGS) -MMD -MP -c -x c $< -o $@

%.bin: %.elf
	$(V)$(OBJCOPY) -O binary --only-section=.data $< $@

%.mio0: %.bin $(MIO0TOOL)
	$(V)$(MIO0TOOL) -c $< $@ > /dev/null

# Listas de dibujo de las pistas: formato empaquetado de MK64
$(BUILD)/assets/courses/%/listas_empaquetadas.inc.bin: $(BUILD)/assets/courses/%/displaylists.inc.bin $(DLPACKER)
	$(V)$(DLPACKER) -le $< $@ > /dev/null

$(BUILD)/assets/courses/%/geografia.mio0.s: $(BUILD)/assets/courses/%/vertices.inc.mio0 \
                                             $(BUILD)/assets/courses/%/listas_empaquetadas.inc.bin
	$(V)printf '.include "macros.inc"\n.section .data\n.balign 4\nglabel d_circuito_$*_vertice\n.incbin "$(BUILD)/assets/courses/$*/vertices.inc.mio0"\n.balign 4\nglabel d_circuito_$*_empaquetado\n.incbin "$(BUILD)/assets/courses/$*/listas_empaquetadas.inc.bin"\n.balign 0x10\n' > $@

$(BUILD)/assets/courses/%/course_data.mio0.s: $(BUILD)/assets/courses/%/course_data.mio0
	$(V)printf '.section .data\n.balign 4\n.incbin "$<"\n' > $@

$(BUILD)/assets/ending/ceremony_data.mio0.s: $(BUILD)/assets/ending/ceremony_data.mio0
	$(V)printf '.include "macros.inc"\n.data\n.balign 4\nglabel ceremony_data\n.incbin "$<"\n.balign 16\nglabel fin_ceremony_data\n' > $@

$(BUILD)/assets/startup_logo/startup_logo.mio0.s: $(BUILD)/assets/startup_logo/startup_logo.mio0
	$(V)printf '.include "macros.inc"\n.data\n.balign 4\nglabel startup_logo\n.incbin "$<"\n.balign 16\nglabel fin_startup_logo\n' > $@

$(BUILD)/assets/common/common_data.mio0.s: $(BUILD)/assets/common/common_data.mio0
	$(V)printf '.section .data\n.balign 4\n.incbin "$<"\n' > $@

$(BUILD)/%.mio0.o: $(BUILD)/%.mio0.s
	$(V)$(AS) $(ASFLAGS) -o $@ $<

# --- Audio: bancos pasados a little-endian --------------------------------------------

$(BUILD)/sound/instrument_banks.le.bin $(BUILD)/sound/audio_samples.le.bin &: \
        assets/sound/instrument_banks.bin assets/sound/audio_samples.bin tools/endian_swap_audio.py
	@mkdir -p $(BUILD)/sound
	$(V)$(PYTHON) tools/endian_swap_audio.py assets/sound/instrument_banks.bin assets/sound/audio_samples.bin \
	    $(BUILD)/sound/instrument_banks.le.bin $(BUILD)/sound/audio_samples.le.bin

$(BUILD)/sound/%.o: $(BUILD)/sound/%.le.bin
	$(V)printf '.section .data\n.incbin "$<"\n' | $(AS) $(ASFLAGS) -o $@ -

# --- La ROM ------------------------------------------------------------------------------

$(BUILD)/rom.ld: tools/generate_rom_ld.py
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) tools/generate_rom_ld.py $(BUILD) > $@

$(BUILD)/rom.elf: $(BUILD)/rom.ld $(ROM_OBJS) $(MIO0_ELFS)
	@echo "  LD      rom.elf"
	$(V)$(LD) -T $(BUILD)/rom.ld $(foreach e,$(MIO0_ELFS),-R $(e)) -Map $(BUILD)/rom.map -o $@ --no-check-sections

$(BUILD)/rom.bin: $(BUILD)/rom.elf
	$(V)$(OBJCOPY) -O binary $< $@
	@echo "  ROM     $$(stat -c %s $@) bytes"

# ROM entera (monolitico) o solo la header (el resto en MK64ROM.BIN)
$(BUILD)/rom_header.bin $(BUILD)/MK64ROM.BIN &: $(BUILD)/rom.bin $(BUILD)/rom.elf tools/split_rom.py
	$(V)$(PYTHON) tools/split_rom.py $(BUILD)/rom.bin \
	    0x$$($(NM) $(BUILD)/rom.elf | awk '/ __rom_stream_start$$/ {print $$1}') \
	    $(BUILD)/rom_header.bin $(BUILD)/MK64ROM.BIN

$(BUILD)/rom_blob_full.o: $(BUILD)/rom.bin
	$(V)printf '.section .rom_blob, "a"\n.balign 16\n.incbin "$<"\n' | $(AS) $(ASFLAGS) -o $@ -

$(BUILD)/rom_blob_head.o: $(BUILD)/rom_header.bin
	$(V)printf '.section .rom_blob, "a"\n.balign 16\n.incbin "$<"\n' | $(AS) $(ASFLAGS) -o $@ -

ROM_BLOB := $(BUILD)/rom_blob_$(if $(filter 1,$(ROM_STREAM)),head,full).o

# _xxxSegmentRomStart = __rom_start + desplazamiento en la imagen
$(BUILD)/rom_syms.ld: $(BUILD)/rom.elf
	$(V)$(NM) $< | awk '/ __romseg_.*_start$$/ { n=$$3; sub(/^__romseg_/,"",n); sub(/_start$$/,"",n); \
	    printf "_%sSegmentRomStart = __rom_start + 0x%s;\n", n, $$1 } \
	    / __romseg_.*_end$$/ { n=$$3; sub(/^__romseg_/,"",n); sub(/_end$$/,"",n); \
	    printf "_%sSegmentRomEnd = __rom_start + 0x%s;\n", n, $$1 } \
	    / __rom_size$$/ { printf "__rom_total_size = 0x%s;\n", $$1 }' > $@

# --- Enlace final ------------------------------------------------------------------------

$(ELF): $(CODE_OBJS) $(BUILD)/src/system/poweroff_irx.o $(ROM_BLOB) $(BUILD)/rom_syms.ld $(BUILD)/rom.elf config/ps2.ld \
        $(if $(filter 1,$(ROM_STREAM)),$(BUILD)/MK64ROM.BIN)
	@echo "  LD      $@"
	$(V)$(CC) $(LDFLAGS) -Wl,-R,$(BUILD)/rom.elf $(foreach e,$(MIO0_ELFS),-Wl,-R,$(e)) \
	    -o $@ $(CODE_OBJS) $(BUILD)/src/system/poweroff_irx.o $(ROM_BLOB) $(LIBS)
	$(V)$(STRIP) -o $(OBJDIR)/SLUS_999.99 $@
	$(V)$(if $(filter-out $(BUILD),$(OBJDIR)),$(if $(filter 1,$(ROM_STREAM)),cp $(BUILD)/MK64ROM.BIN $(OBJDIR)/MK64ROM.BIN,rm -f $(OBJDIR)/MK64ROM.BIN),true)
	@echo "  OK      $@ ($$(stat -c %s $(OBJDIR)/SLUS_999.99) bytes stripped$(if $(filter 1,$(ROM_STREAM)), + MK64ROM.BIN $$(stat -c %s $(OBJDIR)/MK64ROM.BIN) bytes))"

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

print-%:
	@echo $($*)

$(OBJDIR)/src/graphics/ps2_video_menu.o: DEFINES += -DSMK64_BUILD_ID=\"$(SMK64_VERSION_TAG)\" -DSMK64_BUILD_DATE=\"$(shell date +%Y-%m-%d_%H:%M)\"
