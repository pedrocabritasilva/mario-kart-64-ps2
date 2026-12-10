
static u8 ps2_horn_wind_timer[JUGADORES_NUM];

void ps2_trigger_horn(Jugador* player, s32 player_id) {
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (ps2_horn_wind_timer[player_id] > 0) return;
    ps2_horn_wind_timer[player_id] = 18;
    funcion_800C9060((u8)player_id, SONIDO_CARGA_PARAMETRO(0x19, 0x00, 0x80, 0x12));
}

void ps2_render_horn_wind(Jugador* player, s8 player_id, s8 screen_id) {
    s32 k;
    f32 progress;
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (ps2_horn_wind_timer[player_id] == 0) return;
    if (screen_id == JUGADOR_UNO) {
        ps2_horn_wind_timer[player_id]--;
    }
    progress = (f32)(18 - ps2_horn_wind_timer[player_id]) / 18.0f;
    for (k = 0; k < 4; k++) {
        Vec3f pos;
        Vec3s rot;
        s16 angle = (s16)(player->rotacion[1] + (k * 0x4000) + (s16)(progress * 0x2000));
        f32 radius = (player->tamanio_caja_envolvente + 3.0f) * player->size;
        pos[0] = player->pos[0] + (senos(angle) * radius);
        pos[1] = player->pos[1] + (3.0f + (progress * 14.0f) + ((f32)(k & 1) * 3.0f)) * player->size;
        pos[2] = player->pos[2] + (coss(angle) * radius);
        rot[0] = 0;
        rot[1] = player->desconocido_048[screen_id];
        rot[2] = 0x8000; /* flip wind streak vertically to face upward into the air */
        funcion_800652D4(pos, rot, 0.85f * player->size);
        gSPDisplayList(display_list_cabeza++, dato_0D008D58);
        gDPSetTextureLUT(display_list_cabeza++, G_TT_NONE);
        gDPLoadTextureBlock(display_list_cabeza++, dato_8018D49C, G_IM_FMT_IA, G_IM_SIZ_16b, 16, 16, 0,
                            G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                            G_TX_NOLOD, G_TX_NOLOD);
        funcion_8004B35C(0xFF, 0xFF, 0xFF, (u8)(220.0f * (1.0f - progress)));
        gDPSetRenderMode(display_list_cabeza++, G_RM_ZB_CLD_SURF, G_RM_ZB_CLD_SURF2);
        gSPVertex(display_list_cabeza++, dato_0D008B78, 4, 0);
        gSPDisplayList(display_list_cabeza++, dato_0D008DA0);
        cantidad_efecto_matriz++;
    }
}