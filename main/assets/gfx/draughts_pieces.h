/*
  draughts_pieces.h — GENERE par tools/gen_pieces.py, ne pas editer.
  BGR565, 18x18, cle magenta 0xF81F.
*/
#pragma once
#include <cstdint>

constexpr int PIECE_SPRITE_SIZE = 18;

extern const uint16_t piece_w_man[324];
extern const uint16_t piece_w_king[324];
extern const uint16_t piece_b_man[324];
extern const uint16_t piece_b_king[324];

// [couleur][dame ?]  0 = blanc, 1 = noir
extern const uint16_t* const PIECE_SPRITES[2][2];
