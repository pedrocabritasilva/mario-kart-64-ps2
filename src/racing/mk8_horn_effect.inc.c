static u8 s_mk8_horn_cooldown[JUGADORES_NUM];

void ps2_trigger_horn(Jugador* player, s32 player_id) {
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (s_mk8_horn_cooldown[player_id] > 0 || (player->graficos_kart & SILBATO)) return;
    s_mk8_horn_cooldown[player_id] = 20;
    player->graficos_kart |= SILBATO;
    funcion_800C9060((u8)player_id, 0x19008002);
}

void ps2_render_horn_wind(Jugador* player, s8 player_id, s8 screen_id) {
    (void)player;
    if (player_id < 0 || player_id >= JUGADORES_NUM) return;
    if (screen_id == JUGADOR_UNO && s_mk8_horn_cooldown[player_id] > 0) {
        s_mk8_horn_cooldown[player_id]--;
    }
}
