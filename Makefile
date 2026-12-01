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
  $(error PS2SDK no definido: ejecuta '. tools/entorno.sh')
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

HERRAMIENTAS := build/herramientas
MIO0TOOL     := $(HERRAMIENTAS)/mio0
DLPACKER     := $(HERRAMIENTAS)/empaquetador_listas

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
  EXTRA_SRC += src/depuracion/medidor_rendimiento.c \
               src/depuracion/estadisticas_memoria.c
  DEFINES += -DSMK64_MEDIDOR=1
endif
# Los guiones de prueba (DEV) registran la memoria con la orden "memoria"
ifeq ($(DEV)$(MEDIDOR),10)
  EXTRA_SRC += src/depuracion/estadisticas_memoria.c
endif

# build/ps2/be primero: texturas u16 con los bytes invertidos
INCLUDES := -I$(BUILD)/be -Iincluir -Iincluir/libultra -I$(BUILD) -I$(BUILD)/include -Icodigo -I. \
            -I$(PS2SDK)/ee/include -I$(PS2SDK)/common/include -I$(PS2DEV)/gsKit/include
ifneq ($(EXTRA_INCLUDES),)
  INCLUDES += $(EXTRA_INCLUDES)
endif

WARNINGS := -Wall -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function \
            -Wno-missing-braces -Wno-unknown-pragmas -Wno-main -Wno-builtin-declaration-mismatch \
            -Wno-maybe-uninitialized -Wno-array-bounds -Wno-stringop-overflow -Wno-int-conversion \
            -Wno-incompatible-pointer-types -Wno-implicit-function-declaration -Wno-pointer-sign \
            -Wno-address-of-packed-member -Wno-format -Wno-parentheses

OPT      ?= -O2 -fno-math-errno -ffinite-math-only -fno-math-errno -ffinite-math-only
CFLAGS   := $(OPT) -DSMK64_BUILD_ID=\"$(shell git rev-parse --short HEAD 2>/dev/null || echo dev)\" -DSMK64_BUILD_DATE=\"$(shell date +%Y-%m-%d_%H:%M)\" -G0 -fno-strict-aliasing -fno-common -fwrapv -ffast-math -fno-reciprocal-math $(WARNINGS) $(DEFINES) $(INCLUDES)
DATAFLAGS := -O1 -G0 -fno-toplevel-reorder -fno-common -fno-zero-initialized-in-bss -w $(DEFINES) $(INCLUDES)
ASFLAGS  := -G0 -msingle-float -march=r5900 -I include/juego -I . -I $(BUILD) --defsym VERSION_US=1

LDFLAGS  := -T config/ps2.ld -L$(BUILD) -L$(PS2SDK)/ee/lib -L$(PS2DEV)/gsKit/lib \
            -Wl,-zmax-page-size=128 -Wl,--gc-sections -Wl,-Map,$(OBJDIR)/smk64.map
# Doble precision por software: caminos rapidos primero
SOFTDOUBLE_RAPIDO := __adddf3 __subdf3 __muldf3 __extendsfdf2 __truncdfsf2 __floatsidf __fixdfsi \
                     __ltdf2 __gtdf2 __ledf2 __gedf2 __eqdf2 __nedf2
LDFLAGS += $(foreach f,$(SOFTDOUBLE_RAPIDO),-Wl,--wrap=$(f))
ifneq ($(findstring SMK64_PROF,$(EXTRA_DEFINES)),)
  LDFLAGS += -Wl,--wrap=memcpy -Wl,--wrap=memset -Wl,--wrap=__divdf3
endif
LIBS     := -lgskit_toolkit -lgskit -ldmakit -laudsrv -lpad -lmtap -lmc -lcdvd -ldebug -leedebug -lpatches -lkernel -lm -lc

# --- Codigo (en este orden de enlace) ------------------------------------------------

JUEGO_SRC := \
  src/sistema/bucle_principal.c src/carrera/preparacion_carrera.c src/sistema/perfilador.c \
  src/sistema/pantalla_fallo.c src/carrera/animacion.c src/carrera/repeticiones.c \
  src/carrera/camara.c src/graficos/dibujar_jugador.c src/graficos/texturas_kart.c \
  src/carrera/control_jugador.c src/carrera/aparicion_jugadores.c src/carrera/fisica_superficie.c \
  src/graficos/macros_gbi.c src/sistema/matematicas_2.c src/graficos/dibujar_objetos.c \
  src/carrera/objetos_y_efectos.c src/carrera/variables_objetos.c src/carrera/inicio_hud_y_objetos.c \
  src/carrera/actualizar_objetos.c src/carrera/utilidades_objetos.c src/carrera/efectos.c \
  src/carrera/camara_espectador.c src/graficos/vertices_luces_800AF9B0.c src/menus/menus.c \
  src/sistema/guardado.c \
  src/audio/sintesis.c src/audio/monton.c src/audio/carga.c src/audio/reproduccion.c \
  src/audio/efectos.c src/audio/reproductor_secuencias.c src/audio/externo.c \
  src/audio/puerto_eu.c src/audio/datos.c src/audio/ajustes_sesion.c \
  src/datos/metadatos_caminos.c src/datos/atributos_kart.c src/datos/vertices_jugadores_y_listas.c \
  src/datos/luces_800E45C0.c src/datos/vertices_800E8700.c \
  src/memoria/pool_memoria.c src/memoria/aleatorio.c src/memoria/buffers.c \
  src/memoria/buffer_salida_graficos.c src/memoria/monton_audio.c src/memoria/tablas_trigonometricas.c \
  src/carrera/logica_carrera.c src/graficos/dibujar_pistas.c src/carrera/actores.c \
  src/graficos/cielo_y_pantalla_dividida.c src/memoria/memoria_carrera.c src/carrera/colision.c \
  src/carrera/actores_extendidos.c src/sistema/matematicas.c \
  src/datos/tabla_pistas.c \
  src/ceremonia/bucle_creditos.c src/ceremonia/actores_podio.c src/ceremonia/camara_ceremonia.c \
  src/ceremonia/carga_ceremonia.c src/ceremonia/dibujar_podio.c src/ceremonia/ceremonia_y_creditos.c \
  src/ceremonia/inicio_rdp_ceremonia.c

# Texto japones: el juego lo espera en EUC-JP (tambien sus partes .inc.c)
JP_SRC := src/carrera/ia/ia_vehiculos_y_camara.c src/menus/elementos_menu.c src/ceremonia/creditos.c
JP_PARTES := $(foreach f,$(JP_SRC),$(wildcard $(basename $(f))/*.inc.c))

# libultra portable (matematicas, printf, cadenas, tablas)
LIBULTRA_SRC := \
  src/sistema/libultra/guOrthoF.c src/sistema/libultra/guRotateF.c src/sistema/libultra/guScaleF.c \
  src/sistema/libultra/guPerspectiveF.c src/sistema/libultra/guLookAtF.c \
  src/sistema/libultra/guTranslateF.c src/sistema/libultra/guMtxCatL.c src/sistema/libultra/guMtxF2L.c \
  src/sistema/libultra/guNormalize.c src/sistema/libultra/guMtxCatF.c \
  src/sistema/libultra/math/sinf.c src/sistema/libultra/math/cosf.c src/sistema/libultra/_Printf.c \
  src/sistema/libultra/sprintf.c src/sistema/libultra/string.c src/sistema/libultra/_Litob.c \
  src/sistema/libultra/_Ldtob.c src/sistema/libultra/ldiv.c src/sistema/libultra/crc.c \
  src/sistema/libultra/osViTable.c src/sistema/libultra/osViData.c

# Capa de PS2: lo que en la N64 hacia el hardware
PS2_SRC := \
  src/audio/salida_audio.c src/audio/microcodigo_audio.c src/depuracion/depuracion_audio.c \
  src/depuracion/monitor_audio.c src/depuracion/guiones_prueba.c src/graficos/combinador_color.c \
  src/depuracion/depuracion.c src/sistema/descompresion.c src/graficos/interprete_f3dex.c \
  src/graficos/sintetizador_gs.c src/entrada/mandos.c src/entrada/multitap.c src/entrada/vibracion.c src/sistema/arranque_ps2.c \
  src/sistema/memory_card.c src/sistema/hardware.c src/sistema/hilos.c \
  src/sistema/retrazo_vertical.c src/sistema/ritmo_fisica.c src/sistema/carga_rom.c \
  src/sistema/tareas_rsp.c src/depuracion/muestreo_cpu.c src/sistema/guardado_ps2.c \
  src/sistema/segmentos.c src/sistema/doble_precision.c src/sistema/cronometro_fases.c \
  src/graficos/memoria_texturas.c src/graficos/pantallas_gigantes.c src/graficos/menu_video_ps2.c src/depuracion/texto_pantalla.c \
  src/carrera/ia/caminos_vehiculos.c \
  src/sistema/descompresion_tkmk00.c src/sistema/descompresion_mio0.c $(EXTRA_SRC)

# Caminos 2D del tren y del barco, calculados al compilar
CAMINOS := $(BUILD)/tabla_caminos_vehiculos.h
CAMINOS_SRC := assets/pistas/kalimari_desert/datos_pista.c assets/pistas/dks_jungle_parkway/datos_pista.c

CODE_OBJS := $(addprefix $(OBJDIR)/,$(JUEGO_SRC:.c=.o) $(LIBULTRA_SRC:.c=.o) $(PS2_SRC:.c=.o)) \
             $(OBJDIR)/src/datos/datos_embebidos.o $(addprefix $(OBJDIR)/jp/,$(JP_SRC:.c=.o))

# --- Datos de la ROM --------------------------------------------------------------

PISTAS := mario_raceway choco_mountain bowsers_castle banshee_boardwalk yoshi_valley frappe_snowland \
          koopa_troopa_beach royal_raceway luigi_raceway moo_moo_farm toads_turnpike kalimari_desert \
          sherbet_land rainbow_road wario_stadium block_fort skyscraper double_deck dks_jungle_parkway big_donut

KARTS := luigi mario yoshi peach wario toad donkey_kong bowser

ROM_ASM := $(addprefix src/datos/karts/kart_,$(addsuffix .s,$(KARTS))) \
           src/datos/otras_texturas.s src/datos/texturas_seleccion.s src/datos/texturas_fuentes.s \
           src/datos/texturas_tkmk00.s src/datos/secuencias_musica.s src/datos/conjuntos_instrumentos.s
ROM_C    := src/datos/texturas.c src/datos/segmento_datos_2.c assets/pistas/fantasmas_personal.c \
            $(foreach p,$(PISTAS),assets/pistas/$(p)/desplazamientos.c)

MIO0_ELFS := $(BUILD)/assets/comunes/datos_comunes.elf \
             $(BUILD)/assets/ceremonia/datos_ceremonia.elf \
             $(BUILD)/assets/logo_inicio/logo_inicio.elf \
             $(foreach p,$(PISTAS),$(BUILD)/assets/pistas/$(p)/datos_pista.elf)

ROM_OBJS := $(addprefix $(BUILD)/,$(ROM_ASM:.s=.o) $(ROM_C:.c=.o)) \
            $(BUILD)/sonido/bancos_instrumentos.o $(BUILD)/sonido/muestras_audio.o \
            $(BUILD)/assets/comunes/datos_comunes.mio0.o \
            $(BUILD)/assets/ceremonia/datos_ceremonia.mio0.o \
            $(BUILD)/assets/logo_inicio/logo_inicio.mio0.o \
            $(foreach p,$(PISTAS),$(BUILD)/assets/pistas/$(p)/datos_pista.mio0.o \
                                  $(BUILD)/assets/pistas/$(p)/geografia.mio0.o)

SWAP_STAMP := $(BUILD)/be/.stamp
# Cambiar las opciones recompila el codigo
FLAGS_STAMP := $(OBJDIR)/.cflags_$(shell echo '$(CFLAGS)' | md5sum | cut -c1-12)
ELF        := $(OBJDIR)/mk64.elf

# --- Objetivos --------------------------------------------------------------------

.PHONY: all elf iso clean herramientas test
.NOTINTERMEDIATE:

all: elf

elf: $(ELF)

# ISO: assets/disco (SYSTEM.CNF) + ELF + ROM, empaquetado con mkisofs
ISO_BASE     := SLUS_999.99.MarioKart64PS2_$(shell git rev-parse --short HEAD)$(if $(filter 1,$(DEBUG)),_DEBUG).iso
ISO_NAME     := releases/$(ISO_BASE)
ISO_STAGE    := $(OBJDIR)/iso
ISO_OPL      := releases/disco/OPL/CD
iso: $(ELF)
	@echo "  ISO     $(ISO_NAME)"
	$(V)rm -rf $(ISO_STAGE) && cp -r assets/disco $(ISO_STAGE)
	$(V)cp $(OBJDIR)/SLUS_999.99 $(ISO_STAGE)/SLUS_999.99
	$(if $(filter 1,$(ROM_STREAM)),$(V)cp $(OBJDIR)/MK64ROM.BIN $(ISO_STAGE)/MK64ROM.BIN)
	$(V)mkdir -p $(ISO_OPL)
	$(V)mkisofs -quiet -o $(ISO_NAME) -iso-level 2 -V SMK64_PS2 $(ISO_STAGE)/
	$(V)cp $(ISO_NAME) $(ISO_OPL)/$(ISO_BASE)

herramientas: $(MIO0TOOL) $(DLPACKER)

clean:
	rm -rf $(BUILD) $(HERRAMIENTAS)

# Pruebas en el PC: combinador de color y caminos del tren y del barco
PRUEBAS := $(BUILD)/pruebas
test: $(CAMINOS)
	@mkdir -p $(PRUEBAS)
	$(V)gcc -std=gnu99 -Wall -Wextra -O1 -D_LANGUAGE_C -DF3DEX_GBI -DTARGET_PS2 -Iincluir -Iincluir/libultra \
	    -o $(PRUEBAS)/prueba_combinador tools/pruebas/prueba_combinador.c src/graficos/combinador_color.c -lm
	$(V)$(PRUEBAS)/prueba_combinador
	$(V)gcc -std=gnu99 -Wall -O2 -fno-math-errno -ffinite-math-only -fno-math-errno -ffinite-math-only -ffp-contract=off -I$(BUILD) -DTABLA='"tabla_caminos_vehiculos.h"' \
	    -o $(PRUEBAS)/prueba_caminos_vehiculos tools/pruebas/prueba_caminos_vehiculos.c -lm
	$(V)$(PRUEBAS)/prueba_caminos_vehiculos

# --- Herramientas del PC ------------------------------------------------------------

HOST_CFLAGS := -Iincluir -Wall -Wextra -Wno-unused-parameter -pedantic -std=c99 -O2 -fno-math-errno -ffinite-math-only -fno-math-errno -ffinite-math-only -s

$(MIO0TOOL): src/sistema/descompresion_mio0.c include/sistema/descompresion_mio0.h
	@mkdir -p $(dir $@)
	$(V)gcc $(HOST_CFLAGS) -DMIO0_STANDALONE $< -o $@

$(DLPACKER): tools/empaquetador_listas.c
	@mkdir -p $(dir $@)
	$(V)gcc $(HOST_CFLAGS) -Wno-unused-result -Iincluir/libultra -DF3DEX_GBI=1 -D_LANGUAGE_C=1 $< -o $@

# --- Texturas u16 con los bytes invertidos -------------------------------------------

SWAP_SOURCES := $(shell find codigo recursos -name '*.c' 2>/dev/null)
$(SWAP_STAMP): tools/invertir_texturas.py $(SWAP_SOURCES)
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) tools/invertir_texturas.py --stamp $@ $(BUILD)/be codigo recursos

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
$(OBJDIR)/%.o: %.c $(FLAGS_STAMP) $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC      $<"
	$(V)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
endif

$(BUILD)/%.o: %.c $(FLAGS_STAMP) $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC      $<"
	$(V)$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/icono_partida.ico: tools/crear_icono.py
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) $< $@

$(OBJDIR)/src/datos/datos_embebidos.o: src/datos/datos_embebidos.s $(BUILD)/icono_partida.ico
	@mkdir -p $(dir $@)
	$(V)$(AS) $(ASFLAGS) -I$(PS2SDK)/iop/irx -I$(BUILD) --MD $(@:.o=.d) -o $@ $<

$(CAMINOS): tools/generar_caminos_vehiculos.py $(CAMINOS_SRC)
	@mkdir -p $(dir $@)
	@echo "  GEN     $@"
	$(V)$(PYTHON) tools/generar_caminos_vehiculos.py $@
$(OBJDIR)/src/carrera/ia/caminos_vehiculos.o: $(CAMINOS)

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

$(BUILD)/assets/comunes/datos_comunes.elf: $(BUILD)/assets/comunes/datos_comunes.data.o
	$(call SEG_ELF,0x0D000000,)
$(BUILD)/assets/ceremonia/datos_ceremonia.elf: $(BUILD)/assets/ceremonia/datos_ceremonia.data.o
	$(call SEG_ELF,0x0B000000,)
$(BUILD)/assets/logo_inicio/logo_inicio.elf: $(BUILD)/assets/logo_inicio/logo_inicio.data.o
	$(call SEG_ELF,0x06000000,)

$(BUILD)/assets/pistas/%/texturas.linkonly.elf: $(BUILD)/assets/pistas/%/texturas.linkonly.data.o
	$(call SEG_ELF,0x05000000,)
$(BUILD)/assets/pistas/%/listas_dibujo.inc.elf: $(BUILD)/assets/pistas/%/listas_dibujo.inc.data.o \
                                                  $(BUILD)/assets/pistas/%/texturas.linkonly.elf
	$(call SEG_ELF,0x07000000,-R $(BUILD)/assets/pistas/$*/texturas.linkonly.elf)
$(BUILD)/assets/pistas/%/vertices.inc.elf: $(BUILD)/assets/pistas/%/vertices.inc.data.o
	$(call SEG_ELF,0x0F000000,)
$(BUILD)/assets/pistas/%/datos_pista.elf: $(BUILD)/assets/pistas/%/datos_pista.data.o \
                                            $(BUILD)/assets/pistas/%/listas_dibujo.inc.elf
	$(call SEG_ELF,0x06000000,-R $(BUILD)/assets/pistas/$*/listas_dibujo.inc.elf)

# Los .inc.c de cada pista se compilan como unidad propia
$(BUILD)/assets/pistas/%.inc.data.o: assets/pistas/%.inc.c $(SWAP_STAMP)
	@mkdir -p $(dir $@)
	@echo "  CC(dat) $<"
	$(V)$(CC) $(DATAFLAGS) -MMD -MP -c -x c $< -o $@

%.bin: %.elf
	$(V)$(OBJCOPY) -O binary --only-section=.data $< $@

%.mio0: %.bin $(MIO0TOOL)
	$(V)$(MIO0TOOL) -c $< $@ > /dev/null

# Listas de dibujo de las pistas: formato empaquetado de MK64
$(BUILD)/assets/pistas/%/listas_empaquetadas.inc.bin: $(BUILD)/assets/pistas/%/listas_dibujo.inc.bin $(DLPACKER)
	$(V)$(DLPACKER) -le $< $@ > /dev/null

$(BUILD)/assets/pistas/%/geografia.mio0.s: $(BUILD)/assets/pistas/%/vertices.inc.mio0 \
                                             $(BUILD)/assets/pistas/%/listas_empaquetadas.inc.bin
	$(V)printf '.include "macros.inc"\n.section .data\n.balign 4\nglabel d_circuito_$*_vertice\n.incbin "$(BUILD)/assets/pistas/$*/vertices.inc.mio0"\n.balign 4\nglabel d_circuito_$*_empaquetado\n.incbin "$(BUILD)/assets/pistas/$*/listas_empaquetadas.inc.bin"\n.balign 0x10\n' > $@

$(BUILD)/assets/pistas/%/datos_pista.mio0.s: $(BUILD)/assets/pistas/%/datos_pista.mio0
	$(V)printf '.section .data\n.balign 4\n.incbin "$<"\n' > $@

$(BUILD)/assets/ceremonia/datos_ceremonia.mio0.s: $(BUILD)/assets/ceremonia/datos_ceremonia.mio0
	$(V)printf '.include "macros.inc"\n.data\n.balign 4\nglabel datos_ceremonia\n.incbin "$<"\n.balign 16\nglabel fin_datos_ceremonia\n' > $@

$(BUILD)/assets/logo_inicio/logo_inicio.mio0.s: $(BUILD)/assets/logo_inicio/logo_inicio.mio0
	$(V)printf '.include "macros.inc"\n.data\n.balign 4\nglabel logo_inicio\n.incbin "$<"\n.balign 16\nglabel fin_logo_inicio\n' > $@

$(BUILD)/assets/comunes/datos_comunes.mio0.s: $(BUILD)/assets/comunes/datos_comunes.mio0
	$(V)printf '.section .data\n.balign 4\n.incbin "$<"\n' > $@

$(BUILD)/%.mio0.o: $(BUILD)/%.mio0.s
	$(V)$(AS) $(ASFLAGS) -o $@ $<

# --- Audio: bancos pasados a little-endian --------------------------------------------

$(BUILD)/sonido/bancos_instrumentos.le.bin $(BUILD)/sonido/muestras_audio.le.bin &: \
        assets/sonido/bancos_instrumentos.bin assets/sonido/muestras_audio.bin tools/invertir_audio.py
	@mkdir -p $(BUILD)/sonido
	$(V)$(PYTHON) tools/invertir_audio.py assets/sonido/bancos_instrumentos.bin assets/sonido/muestras_audio.bin \
	    $(BUILD)/sonido/bancos_instrumentos.le.bin $(BUILD)/sonido/muestras_audio.le.bin

$(BUILD)/sonido/%.o: $(BUILD)/sonido/%.le.bin
	$(V)printf '.section .data\n.incbin "$<"\n' | $(AS) $(ASFLAGS) -o $@ -

# --- La ROM ------------------------------------------------------------------------------

$(BUILD)/rom.ld: tools/generar_rom_ld.py
	@mkdir -p $(dir $@)
	$(V)$(PYTHON) tools/generar_rom_ld.py $(BUILD) > $@

$(BUILD)/rom.elf: $(BUILD)/rom.ld $(ROM_OBJS) $(MIO0_ELFS)
	@echo "  LD      rom.elf"
	$(V)$(LD) -T $(BUILD)/rom.ld $(foreach e,$(MIO0_ELFS),-R $(e)) -Map $(BUILD)/rom.map -o $@ --no-check-sections

$(BUILD)/rom.bin: $(BUILD)/rom.elf
	$(V)$(OBJCOPY) -O binary $< $@
	@echo "  ROM     $$(stat -c %s $@) bytes"

# ROM entera (monolitico) o solo la cabecera (el resto en MK64ROM.BIN)
$(BUILD)/rom_cabecera.bin $(BUILD)/MK64ROM.BIN &: $(BUILD)/rom.bin $(BUILD)/rom.elf tools/partir_rom.py
	$(V)$(PYTHON) tools/partir_rom.py $(BUILD)/rom.bin \
	    0x$$($(NM) $(BUILD)/rom.elf | awk '/ __rom_stream_start$$/ {print $$1}') \
	    $(BUILD)/rom_cabecera.bin $(BUILD)/MK64ROM.BIN

$(BUILD)/rom_blob_full.o: $(BUILD)/rom.bin
	$(V)printf '.section .rom_blob, "a"\n.balign 16\n.incbin "$<"\n' | $(AS) $(ASFLAGS) -o $@ -

$(BUILD)/rom_blob_head.o: $(BUILD)/rom_cabecera.bin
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

$(ELF): $(CODE_OBJS) $(ROM_BLOB) $(BUILD)/rom_syms.ld $(BUILD)/rom.elf config/ps2.ld \
        $(if $(filter 1,$(ROM_STREAM)),$(BUILD)/MK64ROM.BIN)
	@echo "  LD      $@"
	$(V)$(CC) $(LDFLAGS) -Wl,-R,$(BUILD)/rom.elf $(foreach e,$(MIO0_ELFS),-Wl,-R,$(e)) \
	    -o $@ $(CODE_OBJS) $(ROM_BLOB) $(LIBS)
	$(V)$(STRIP) -o $(OBJDIR)/SLUS_999.99 $@
	$(V)$(if $(filter-out $(BUILD),$(OBJDIR)),$(if $(filter 1,$(ROM_STREAM)),cp $(BUILD)/MK64ROM.BIN $(OBJDIR)/MK64ROM.BIN,rm -f $(OBJDIR)/MK64ROM.BIN),true)
	@echo "  OK      $@ ($$(stat -c %s $(OBJDIR)/SLUS_999.99) bytes sin simbolos$(if $(filter 1,$(ROM_STREAM)), + MK64ROM.BIN $$(stat -c %s $(OBJDIR)/MK64ROM.BIN) bytes))"

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

print-%:
	@echo $($*)

$(OBJDIR)/src/graficos/menu_video_ps2.o: DEFINES += -DSMK64_BUILD_ID=\"$(shell git rev-parse --short HEAD 2>/dev/null || echo dev)\" -DSMK64_BUILD_DATE=\"$(shell date +%Y-%m-%d_%H:%M)\"
