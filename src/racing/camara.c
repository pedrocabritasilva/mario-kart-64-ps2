#include <ultra64.h>
#include <game/macros.h>
#include <game/estructuras_comunes.h>
#include <game/definiciones.h>
#include <libc/math.h>
#include <game/mk64.h>

#include "racing/camara.h"
#include "racing/preparacion_carrera.h"
#include "system/matematicas.h"
#include "memory/memoria_carrera.h"
#include "game/camino.h"
#include "graphics/dibujar_jugador.h"
#include "racing/colision.h"
#include "racing/objetos_y_efectos.h"
#include "racing/ia_vehiculos_y_camara.h"
#include "system/bucle_principal.h"
#include "racing/aparicion_jugadores.h"

#include <game/pista.h>
#include "camera/camara_jugador.inc.c"
#include "camera/efectos_camara.inc.c"