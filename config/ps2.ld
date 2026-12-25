/* ==========================================================================
 * Mario Kart 64 PS2 Linker Script (config/ps2.ld)
 * Preserves static N64-shaped memory arenas (.racing_bss, .ending_bss,
 * .trig_tables, .memory_pool) in 32 MB physical EE RDRAM so multi-cup
 * sessions have zero heap fragmentation while staying compatible with
 * n64decomp/mk64 segment macros (unlike PC ports such as SpaghettiKart
 * that dynamically allocate segments on virtual memory OSes).
 * NOTE: Any renamed .c file listed below MUST also be updated here.
 * ========================================================================== */
ENTRY(__start);

PHDRS {
  text PT_LOAD;
  rom PT_LOAD;
}

SECTIONS {
	.text 0x00100000: {
		_ftext = . ;
		*(.text)
		*(.text.*)
		*(.gnu.linkonce.t*)
		KEEP(*(.init))
		KEEP(*(.fini))
		QUAD(0)
	} :text

	PROVIDE(_etext = .);
	PROVIDE(etext = .);

	.ctors ALIGN(16): {
		KEEP(*crtbegin*.o(.ctors))
		KEEP(*(EXCLUDE_FILE(*crtend*.o) .ctors))
		KEEP(*(SORT(.ctors.*)))
		KEEP(*(.ctors))
	}
	.dtors ALIGN(16): {
		KEEP(*crtbegin*.o(.dtors))
		KEEP(*(EXCLUDE_FILE(*crtend*.o) .dtors))
		KEEP(*(SORT(.dtors.*)))
		KEEP(*(.dtors))
	}

	.reginfo : { *(.reginfo) }

	/* Datos del segmento "racing" y "ending" */
	.racing_data ALIGN(128): {
		_inicio_datos_carreras = . ;
		*src/racing/logica_carrera.o(.data .data.*)
		*src/graphics/draw_courses.o(.data .data.*)
		*src/racing/actores.o(.data .data.*)
		*src/graphics/sky_and_splitscreen.o(.data .data.*)
		*src/memory/memory.o(.data .data.*)
		*src/racing/colision.o(.data .data.*)
		*src/racing/actores_extendidos.o(.data .data.*)
		*src/system/math_util.o(.data .data.*)
		*src/racing/ai/caminos_vehiculos.o(.data .data.*)
		*src/data/tabla_pistas.o(.data .data.*)
		. = ALIGN(16);
		_fin_datos_carreras = . ;
	}
	.ending_data ALIGN(128): {
		_inicio_datos_final = . ;
		*src/ending/credits_loop.o(.data .data.*)
		*src/ending/podium_actors.o(.data .data.*)
		*src/ending/ceremony_camera.o(.data .data.*)
		*src/ending/ceremony_load.o(.data .data.*)
		*src/ending/draw_podium.o(.data .data.*)
		*src/ending/ceremony_and_credits.o(.data .data.*)
		*src/ending/ceremony_rdp_init.o(.data .data.*)
		*src/ending/credits.o(.data .data.*)
		. = ALIGN(16);
		_fin_datos_final = . ;
	}

	/* Tablas trigonometricas */
	.trig_tables ALIGN(128): {
		_trigTablesSegmentStart = . ;
		_trigTablesSegmentRomStart = . ;
		*src/memory/trig_tables.o(.data .data.*)
		. = ALIGN(16);
		_trigTablesSegmentEnd = . ;
		_trigTablesSegmentRomEnd = . ;
	}
	_trigTablesSegmentSize = SIZEOF(.trig_tables);

	.data ALIGN(128): {
		_fdata = . ;
		*(.data)
		*(.data.*)
		*(.gnu.linkonce.d*)
		SORT(CONSTRUCTORS)
	}

	.rodata ALIGN(128): {
		*(.rodata)
		*(.rodata.*)
		*(.gnu.linkonce.r*)
	}

	.rdata ALIGN(128): { *(.rdata) }
	.gcc_except_table ALIGN(128): { *(.gcc_except_table) }

	_gp = ALIGN(128) + 0x7ff0;
	.lit4 ALIGN(128): { *(.lit4) }
	.lit8 ALIGN(128): { *(.lit8) }

	.sdata ALIGN(128): {
		*(.sdata)
		*(.sdata.*)
		*(.gnu.linkonce.s*)
	}

	_edata = .;
	PROVIDE(edata = .);

	.sbss ALIGN(128) : {
		_fbss = . ;
		*(.sbss)
		*(.sbss.*)
		*(.gnu.linkonce.sb*)
		*(.scommon)
	}

	.racing_bss ALIGN(128) (NOLOAD) : {
		_inicio_bss_carreras = . ;
		*src/racing/logica_carrera.o(.bss .bss.* COMMON)
		*src/graphics/draw_courses.o(.bss .bss.* COMMON)
		*src/racing/actores.o(.bss .bss.* COMMON)
		*src/graphics/sky_and_splitscreen.o(.bss .bss.* COMMON)
		*src/memory/memory.o(.bss .bss.* COMMON)
		*src/racing/colision.o(.bss .bss.* COMMON)
		*src/racing/actores_extendidos.o(.bss .bss.* COMMON)
		*src/system/math_util.o(.bss .bss.* COMMON)
		*src/racing/ai/caminos_vehiculos.o(.bss .bss.* COMMON)
		*src/memory/random.o(.bss .bss.* COMMON)
		. = ALIGN(16);
		_fin_bss_carreras = . ;
	}
	.ending_bss ALIGN(128) (NOLOAD) : {
		_inicio_bss_final = . ;
		*src/ending/credits_loop.o(.bss .bss.* COMMON)
		*src/ending/podium_actors.o(.bss .bss.* COMMON)
		*src/ending/ceremony_camera.o(.bss .bss.* COMMON)
		*src/ending/ceremony_load.o(.bss .bss.* COMMON)
		*src/ending/draw_podium.o(.bss .bss.* COMMON)
		*src/ending/ceremony_and_credits.o(.bss .bss.* COMMON)
		*src/ending/ceremony_rdp_init.o(.bss .bss.* COMMON)
		*src/ending/credits.o(.bss .bss.* COMMON)
		. = ALIGN(16);
		_fin_bss_final = . ;
	}

	/* El heap del juego, con la misma forma que en N64 */
	.memory_pool ALIGN(128) (NOLOAD) : {
		_memoryPoolSegmentNoloadStart = . ;
		KEEP(*src/memory/memory_pool.o(.bss .bss.* COMMON))
		. = ALIGN(16);
		_memoryPoolSegmentNoloadEnd = . ;
		_endingSegmentStart = . ;
		. += 0xDF00;
		_endingSegmentNoloadEnd = . ;
		_racingSegmentStart = . ;
		. += 0x2C470 + 0x8000;
		_racingSegmentNoloadEnd = . ;
	}
	_endingSegmentRomStart = _inicio_datos_final;
	_endingSegmentRomEnd = _inicio_datos_final;
	_racingSegmentRomStart = _inicio_datos_carreras;
	_racingSegmentRomEnd = _inicio_datos_carreras;

	.bss ALIGN(128) : {
		*(.bss)
		*(.bss.*)
		*(.gnu.linkonce.b*)
		*(COMMON)
	}
	_end_bss = .;

	/* crt0 pone a cero de _fbss a _end y arranca el heap en _end. */
	_end = . ;
	PROVIDE(end = .);
	_heap_size = 0x01D00000 - _end;

	ASSERT(_end <= 0x01600000, "codigo+datos+bss pasan de 15 MB: no caben por debajo de la ROM")

	/* La ROM */
	.rom 0x01D00000 : {
		__rom_start = . ;
		KEEP(*(.rom_blob))
		. = ALIGN(16);
		__rom_head_end = . ;
		BYTE(0);
		. = ALIGN(16) + 0x10000;
	} :rom
	__rom_end = __rom_start + __rom_total_size;

	/* + 64 KB de relleno de MK64PS2ROM.BIN y otros 64 KB de margen. */
	ASSERT(__rom_end + 0x20000 <= 0x40000000, "la ROM invade la zona de la pila")
	ASSERT(__rom_head_end <= __rom_end, "la cabecera de la ROM es mayor que la ROM")

	.spad 0x70000000: {
		*(.spad)
	}

	/* Microsrc del RSP */
	rspF3DBootStart = 0; rspF3DBootEnd = 0;
	gspF3DEXTextStart = 0; gspF3DEXDataStart = 0;
	gspF3DLXTextStart = 0; gspF3DLXDataStart = 0;
	rspAspMainStart = 0;

	/* De undefined_syms.txt del proyecto original */
	dato_0B002A00 = 0x0B002A00;

	PROVIDE(_stack = -1);
	PROVIDE(_stack_size = 128 * 1024);

	/* Simbolos de los segmentos de la ROM */
	INCLUDE rom_syms.ld
}
