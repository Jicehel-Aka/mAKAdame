/*
===============================================================================
  draughts_search.h — Recherche du meilleur coup + niveaux (mAKAdames)
-------------------------------------------------------------------------------
  Repris du moteur d'AKA Chess, avec les memes lecons durement acquises :

    - les SCORES RACINE doivent etre EXACTS des qu'on ajoute du bruit. Avec une
      fenetre (alpha, +inf), les coups qui echouent bas renvoient une borne egale
      a alpha, pas leur vraie valeur : tous les coups ressortent au meme score et
      le bruit tire au sort entre eux, gaffes comprises.

    - RIEN de volumineux sur la pile. Les listes de coups vivent dans un espace
      de travail alloue en PSRAM, jamais en BSS ni sur la pile d'une tache.

  UNE DIFFERENCE IMPORTANTE AVEC LES ECHECS : pas de null-move pruning.
  Aux dames, le ZUGZWANG est la regle, pas l'exception — etre oblige de jouer est
  tres souvent un desavantage. Le raisonnement du null-move (« si je passe mon
  tour et que l'adversaire ne me depasse pas, ma position est excellente ») est
  donc faux ici, et produit des evaluations delirantes. On s'en passe.
===============================================================================
*/
#pragma once
#include "draughts_board.h"

namespace dames {

constexpr int SCORE_INFINITE = 32000;
constexpr int SCORE_WIN      = 30000;   // defaite immediate de l'adversaire
constexpr int SCORE_WIN_MAX  = 29000;
constexpr int SCORE_DRAW     = 0;

inline bool is_win_score(int s) { return s > SCORE_WIN_MAX || s < -SCORE_WIN_MAX; }
inline int  win_in_moves(int s) {
    const int plies = SCORE_WIN - (s > 0 ? s : -s);
    return (plies + 1) / 2;
}

// QUATRE niveaux, pas six.
//
// L'echelle a six crans avait deux gouffres en bas : Facile ecrasait Debutant
// 100-0, et Moyen ecrasait Facile 100-0. Deux crans pour rien. Aux dames, quatre
// paliers bien espaces valent mieux que six dont la moitie ne se distingue pas.
enum Difficulty : uint8_t {
    DIFF_BEGINNER = 0,   // "Debutant"  : pend des pions, se laisse rafler
    DIFF_AMATEUR,        // "Amateur"
    DIFF_ADVANCED,       // "Confirme"
    DIFF_MASTER,         // "Maitre"    : tout ce que la console peut donner
    DIFF_COUNT
};

struct DifficultySettings {
    const char* name;
    uint8_t  max_depth;
    uint16_t time_ms;
    uint16_t eval_noise;
    uint8_t  blunder_pct;
    bool     use_quiescence;
};

const DifficultySettings& difficulty_settings(Difficulty d);

struct SearchResult {
    Move     best     {};
    int      score    {0};
    int      depth    {0};
    uint32_t nodes    {0};
    uint32_t time_ms  {0};
    bool     is_win   {false};
    int      win_in   {0};
};

typedef uint32_t (*ClockFn)();
void search_set_clock(ClockFn fn);

void     search_set_tt(void* memory, uint32_t entry_count);
uint32_t search_tt_entry_size();
void     search_clear_tt();

uint32_t search_workspace_size();
void     search_set_workspace(void* memory);

void search_seed(uint32_t seed);

// Facteur d'echelle applique aux budgets temps des niveaux (1.0 par defaut).
// Sert aux tests, qui doivent jouer des centaines de parties : a 3,5 s par coup,
// un tournoi complet prendrait des heures. Il preserve l'ordre relatif des
// niveaux, qui est ce que le test verifie.
void search_set_time_scale(float scale);

SearchResult search_best_move(Board& b, Difficulty diff, volatile bool* stop_flag = nullptr);
SearchResult search_analyze(Board& b, int depth, uint32_t time_ms,
                            volatile bool* stop_flag = nullptr);

} // namespace dames
