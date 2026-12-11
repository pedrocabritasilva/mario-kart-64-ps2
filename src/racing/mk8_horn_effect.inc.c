static u8 ps2_horn_wind_timer[JUGADORES_NUM];

void ps2_trigger_horn(Jugador* player, s32 player_id) {
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (ps2_horn_wind_timer[player_id] > 0) return;
    ps2_horn_wind_timer[player_id] = 18;
    funcion_800C9060((u8)player_id, SONIDO_CARGA_PARAMETRO(0x19, 0x00, 0x90, 0x4F));
}

void ps2_render_horn_wind(Jugador* player, s8 player_id, s8 screen_id) {
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (ps2_horn_wind_timer[player_id] == 0) return;
    if (screen_id == JUGADOR_UNO) ps2_horn_wind_timer[player_id]--;
    renderizar_nota_musica(player, screen_id, dato_8018D49C, 1, -1.8f, 0xFF);
}
