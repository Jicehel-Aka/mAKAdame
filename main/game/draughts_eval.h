/*
===============================================================================
  draughts_eval.h — Evaluation statique (mAKAdames)
-------------------------------------------------------------------------------
  Score en centiemes de pion, TOUJOURS du point de vue du camp au trait
  (convention negamax : positif = "je suis mieux").
===============================================================================
*/
#pragma once
#include "draughts_board.h"

namespace dames {

// Aux dames internationales, une dame vaut nettement plus qu'aux dames
// anglaises : elle est VOLANTE (portee illimitee, prise a distance). L'usage
// la situe autour de 3 a 4 pions.
constexpr int VAL_MAN = 100;

// La dame VOLANTE des internationales (portee illimitee, prise a distance) vaut
// 3 a 4 pions. La dame ANGLAISE n'avance que d'une case : elle vaut a peine plus
// qu'un pion et demi. Utiliser la meme valeur pour les deux ferait sacrifier des
// pions a tort et a travers pour promouvoir aux anglaises.
constexpr int VAL_KING_FLYING = 350;
constexpr int VAL_KING_SHORT  = 160;

int evaluate(const Board& b);
int evaluate_white(const Board& b);

} // namespace dames
