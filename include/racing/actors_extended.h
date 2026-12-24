#ifndef CARRERA_ACTORES_EXTENDIDOS_H
#define CARRERA_ACTORES_EXTENDIDOS_H

#include <game/estructuras_comunes.h>
#include "game/tipos_actores.h"

void copiar_colision(Colision*, Colision*);
void chocar_con_jugador_triple_actor_caparazon(struct ActorCaparazon*, s32);
void funcion_802B039C(struct BananaActor*);
void funcion_802B0464(s16);
void funcion_802B04E8(struct BananaActor*, s16);
void destroy_banana_in_bunch(struct BananaActor*);
void drop_banana_from_bunch(struct PadreGrupoBanana*);
void funcion_802B0788(s16, struct PadreGrupoBanana*, Jugador*);
s32 funcion_802B09C0(s16);
void update_banana_bunch_actor(struct PadreGrupoBanana*);
bool es_existe_caparazon(s16);
void update_triple_shell_actor(TriplePadreCaparazon*, s16);
s32 use_banana_bunch_item(Jugador*);
s32 use_triple_shell_item(Jugador*, s16);
s32 init_triple_shell(TriplePadreCaparazon*, Jugador*, s16, u16);
s32 use_green_shell_item(Jugador*);
s32 use_red_shell_item(Jugador*);
s32 use_blue_shell_item(Jugador*);
void actualizar_banana_actor(struct BananaActor*);
void funcion_802B2914(struct PadreGrupoBanana*, Jugador*, s16);
s32 use_fake_item_box(Jugador*);
s32 use_banana_item(Jugador*);
s32 use_lightning_item(Jugador*);
void player_use_item(Jugador*);
void check_player_use_item(void);
void actualizar_actor_caparazon_verde(struct ActorCaparazon*);
void funcion_802B3B44(struct ActorCaparazon*);
void funcion_802B3E7C(struct ActorCaparazon*, Jugador*);
s16 funcion_802B3FD0(Jugador*, struct ActorCaparazon*);
void funcion_802B4104(struct ActorCaparazon*);
void actualizar_actor_rojo_caparazon_azul(struct ActorCaparazon*);
void funcion_802B4E30(struct Actor*);

/* Legacy Spanish symbol aliases for untouched decomp files */
#define destruir_banana_en_grupo_banana destroy_banana_in_bunch
#define soltar_banana_en_grupo_banana   drop_banana_from_bunch
#define actualizar_grupo_banana_actor   update_banana_bunch_actor
#define actualizar_caparazon_triple_actor update_triple_shell_actor
#define usar_item_grupo_banana          use_banana_bunch_item
#define usar_triple_item_caparazon      use_triple_shell_item
#define inicializar_triple_caparazon    init_triple_shell
#define usar_caparazon_verde_item       use_green_shell_item
#define usar_caparazon_rojo_item        use_red_shell_item
#define usar_caparazon_azul_item        use_blue_shell_item
#define usar_item_caja_item_falso       use_fake_item_box
#define usar_item_banana                use_banana_item
#define usar_item_trueno                use_lightning_item
#define item_usar_jugador               player_use_item
#define comprobar_item_usar_jugador     check_player_use_item

extern void funcion_800CAB4C(u8);
extern f32 dato_802B9F68;
extern s16 cantidad_globo_jugador[];

#endif
