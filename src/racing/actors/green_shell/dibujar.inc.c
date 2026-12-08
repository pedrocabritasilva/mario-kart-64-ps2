extern int ps2_misc_disable_lod;
#include <racing/actores.h>
#include <PR/gbi.h>
#include <system/main.h>
#include <assets/common_data.h>

void renderizar_actor_caparazon_verde(Camara* camara, Mat4 matriz, struct ActorCaparazon* caparazon) {
    gDPLoadTLUT_pal256(display_list_cabeza++, tlut_comun_caparazon_verde);
    renderizar_caparazon_actor(camara, matriz, caparazon);
}
