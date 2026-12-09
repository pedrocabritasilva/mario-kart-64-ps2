Mario Kart 64 HD PS2 (build de freshollie del 2 de noviembre de 2026)

Todos los créditos van para anthoo582 (port original para PS2) y freshollie (implementaciones de widescreen y HD mode, correcciones/mejoras de rendering, soporte para rumble).


Github Principal:

- https://github.com/anthoo582/mario-kart-64-ps2/ (anthoo582)

Versión HD/widescreen/rumble: (-ESTA BUILD-)

- https://github.com/anthoo582/mario-kart-64-ps2/pull/11 (freshollie, pull request: 02/11/2026)

Notas:

- El cambio de resolución in-game no está implementado, por lo que los juegos arrancan con la resolución indicada en el nombre del archivo; elige la mejor para ti.
- Lo mismo aplica para las versiones 4x3 y/o 16x9.
- Los menús son siempre 4x3.
- El progressive scan solo funciona con cables component o conversores de señal HD-HDMI.
- El modo 60 fps está presente en todas las builds y se activa y desactiva presionando el stick derecho (R3); la lógica del juego sigue operando a 30 fps.
- Menos resolución significa peores gráficos pero mejor framerate; seguramente es posible hacer más optimizaciones para compensar esto.
- Los archivos ELF se generaron primero y pueden convertirse de vuelta... pero ya hay demasiados archivos.

Detalles de las resoluciones internas:

====================================================================================================
 MARIO KART 64 PS2 - RESOLUCIONES INTERNAS DE RENDERING (sintetizador_gs.c)
====================================================================================================
 MODO       | SEÑAL PS2 GS             | RESOLUCIÓN RENDER | TOTAL DE PÍXELES    | MÉTODO RENDER
------------+--------------------------+-------------------+---------------------+------------------
 240p       | GS_MODE_NTSC (Non-Int)   | 320 x 224         | 71,680 px           | Single-pass
 480i       | GS_MODE_NTSC (Interlaced)| 704 x 452         | 318,208 px          | Single-pass
 480p       | GS_MODE_DTV_480P (Prog)  | 704 x 452         | 318,208 px          | Single-pass
 720p       | GS_MODE_DTV_720P (Prog)  | 1280 x 720        | 921,600 px          | 3-band hires
 1080i      | GS_MODE_DTV_1080I (Int)  | 1920 x 540 /field | 1,036,800 px /field | 3-band hires
====================================================================================================

NOTAS:
- 240p no fue probado porque el HDTV en el que probé es demasiado moderno para reconocerlo. Este modo es más adecuado para CRTs y debería coincidir con la resolución original de N64.
- 480i/480p hacen render a 704x452 porque 704 es múltiplo de 64 (ancho de página del PS2 GS), cabiendo aún dentro de los 4 MB de VRAM de la PS2.
- 1080i hace render a 1920x540 por field a 60Hz (alternando líneas pares/impares) para formar un frame de 1920x1080.
- 720p y 1080i usan multi-pass rendering en 3 bandas (hires = 1) para mantenerse dentro del límite de 4 MB de VRAM de la PS2.
- 576i y 576p a 50Hz fueron probados y no funcionaron correctamente, y 60Hz con estas resoluciones no es compatible en PS2, lo que reduce su utilidad.
- 1920x1080i y 1280x720 pueden compilarse para pantalla completa 4x3 o pillarboxed, pero ambos parecen redundantes para la mayoría de los casos, salvo para ahorrar algo de recursos con pillarboxing.

Controles:

======================================================================
 MARIO KART 64 PS2 - CONTROLES
======================================================================
 N64       | DUALSHOCK 2                     | Función
-----------+---------------------------------+------------------------
 A         | ✕ (Cruz)                        | Acelerar
 B         | □ (Cuadrado)                    | Frenar
 Z         | L1, L2 y ○ (Círculo)            | Usar ítems
 R         | R1 y R2                         | Saltar/Derrapar
 L         | Select                          | Alternar volumen BGM
 Start     | Start                           | Menú de Pausa
 Joystick  | Stick izquierdo y D-Pad         | Conducir el Kart
 C ⏶      | △ Triángulo/Stick Derecho ⏶     | Distancia de Cámara
 C ⏵      | Stick Derecho ⏵                 | Diferentes HUDs
 C ⏴      | Stick Derecho ⏴                 | No usado/mapeado
 C ⏷      | Stick Derecho ⏷                 | Usar ítems (igual que Z)
======================================================================

Atajo específico de PS2:

R3: Activar/desactivar 60 FPS (Toggle)

Multitap:

================================================================================
 MARIO KART 64 PS2 - MULTITAP
================================================================================
Cada jugador permanece fijo a su conector, incluso si otro mando se
desconecta:

 MULTITAP        | JUGADOR 1 | JUGADOR 2 | JUGADOR 3 | JUGADOR 4
-----------------+-----------+-----------+-----------+----------
 En puerto 1     | 1-A       | 1-B       | 1-C       | 1-D
 Solo en puerto 2| Puerto 1  | 2-A       | 2-B       | 2-C
 Sin multitap    | Puerto 1  | Puerto 2  | —         | —
================================================================================

NOTAS:
- El multitap se detecta en el boot y se vuelve a comprobar una vez por segundo.
- Usa los módulos XSIO2MAN, XPADMAN, XMTAPMAN, XMCMAN y XMCSERV de la BIOS;
  si la BIOS no los incluye, el juego carga SIO2MAN y PADMAN y funciona
  con dos mandos.