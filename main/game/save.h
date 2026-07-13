/*
===============================================================================
  save.h — Sauvegarde sur carte SD (mAKAdames)
-------------------------------------------------------------------------------
  Deux fichiers dans /sdcard/MAKADAME/ :
      CFG.DAT    réglages (niveau, 2D/3D, volumes, couleur jouée)
      GAME.DAT   partie en cours

  NOMS EN 8.3 IMPÉRATIVEMENT. La carte SD de la AKA est montée en FAT et s'est
  déjà montrée intraitable là-dessus (cf. l'épisode SCORES.DAT de pAKAman) : un
  nom long est accepté à l'écriture puis introuvable à la relecture.

  La partie est sauvegardée comme une FEN de départ + la LISTE DES COUPS, et non
  comme une simple position. C'est indispensable : rejouer les coups reconstruit
  l'historique des clés Zobrist, donc la détection de répétition. Sauver la seule
  position finale ferait « oublier » au moteur qu'une position s'est déjà
  produite deux fois — et la nulle par répétition ne se déclencherait plus.
===============================================================================
*/
#pragma once
#include <cstdint>
#include "draughts_board.h"
#include "draughts_search.h"

namespace save {

struct Config {
    uint8_t difficulty   {1};      // dames::Difficulty (1 = Amateur, par defaut)
    uint8_t player_white {1};      // le joueur humain a les blancs ?
    uint8_t view_3d      {0};
    uint8_t music_vol    {34};     // 0..100
    uint8_t sfx_vol      {85};     // 0..100
    uint8_t show_hints   {1};      // surligner les coups légaux
    uint8_t variant      {0};      // dames::VariantId (0 = internationales)
    uint8_t language     {0};      // i18n::Lang (0 = francais)
};

bool ensure_dir();

bool config_load(Config& cfg);
bool config_save(const Config& cfg);

// Partie en cours.
bool game_save(const dames::Board& start, const dames::Move* moves, int count,
               const Config& cfg);
bool game_load(dames::Board& out, dames::Move* moves, int& count, Config& cfg);
bool game_exists();
void game_delete();

constexpr int MAX_SAVED_MOVES = 400;

} // namespace save
