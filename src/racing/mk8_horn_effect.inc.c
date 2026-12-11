static u8 mk8_horn_timer[JUGADORES_NUM];

void ps2_trigger_horn(Jugador* player, s32 player_id) {
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (mk8_horn_timer[player_id] > 0) return;
    mk8_horn_timer[player_id] = 18;
    funcion_800C9060((u8)player_id, SONIDO_CARGA_PARAMETRO(0x19, 0x00, 0x90, 0x1A));
}

void ps2_render_horn_wind(Jugador* player, s8 player_id, s8 screen_id) {
    Vec3f pos;
    Vec3s rot;
    f32 t, scale;
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (mk8_horn_timer[player_id] == 0) return;
    if (screen_id == JUGADOR_UNO) mk8_horn_timer[player_id]--;
    t = (f32)(18 - mk8_horn_timer[player_id]) / 18.0f;
    scale = (0.65f + (t * 0.45f)) * player->size;
    pos[0] = player->pos[0];
    pos[1] = player->pos[1] + ((10.0f + (t * 9.0f)) * player->size);
    pos[2] = player->pos[2];
    rot[0] = 0;
    rot[1] = player->desconocido_048[screen_id];
    rot[2] = 0x8000;
    funcion_800652D4(pos, rot, scale);
    gSPDisplayList(display_list_cabeza++, dato_0D008DB8);
    gDPLoadTextureBlock(display_list_cabeza++, dato_8018D48C, G_IM_FMT_I, G_IM_SIZ_8b, 32, 32, 0,
                        G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                        G_TX_NOLOD, G_TX_NOLOD);
    funcion_8004B414(0xC8, 0xC8, 0xC8, (s16)(210.0f * (1.0f - t)));
    gSPDisplayList(display_list_cabeza++, dato_0D008E20);
    cantidad_efecto_matriz += 1;
}
