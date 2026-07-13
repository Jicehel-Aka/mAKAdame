/*
===============================================================================
  draughts_eval.cpp — Evaluation statique (mAKAdames)
===============================================================================
*/
#include "draughts_eval.h"

namespace dames {

// -----------------------------------------------------------------------------
// Bonus d'avancement du pion, par ligne RELATIVE (0 = sa base, 9 = promotion).
// La progression est volontairement accélérée sur la fin : un pion à une case de
// la dame ne vaut pas « un peu plus » qu'un pion au milieu, il vaut BEAUCOUP
// plus — il menace de devenir une pièce trois fois plus forte.
// -----------------------------------------------------------------------------
static const int ADVANCE[10] = { 0, 2, 5, 9, 14, 20, 28, 40, 60, 0 };

// Le plateau fait 8 OU 10 cases de côté : on ramène la ligne relative sur une
// échelle commune 0..9 plutôt que d'entretenir deux tables.
static inline int advance_bonus(int rel, int size) {
    const int r = rel * 9 / (size - 1);
    return ADVANCE[r];
}

// Colonnes : le centre vaut mieux que le bord. Un pion sur la bande ne peut
// prendre que d'un côté. Calculé plutôt que tabulé, pour la même raison.
static inline int file_bonus(int col, int size) {
    const int center2 = size - 1;               // centre x2, pour rester entier
    int d = 2 * col - center2;
    if (d < 0) d = -d;                          // distance x2 au centre
    return 6 - d * 3 / 2;
}

int evaluate_white(const Board& b) {
    int score = 0;

    const VariantDef& v    = variant();
    const int size         = v.size;
    const int king_value   = v.flying_king ? VAL_KING_FLYING : VAL_KING_SHORT;

    // Nombre de pions encore sur sa propre rangée de fond. Les garder empêche
    // l'adversaire d'y promouvoir : c'est un principe défensif majeur aux dames,
    // et un moteur qui l'ignore vide sa base et se fait couronner dessus.
    int back_row[2] = { 0, 0 };

    for (int sq = 0; sq < nsq(); ++sq) {
        const Piece p = b.piece_at(sq);
        if (is_empty(p)) continue;

        const Color c    = color_of(p);
        const int   sign = (c == WHITE) ? 1 : -1;
        const int   row  = sq_row(sq);
        const int   col  = sq_col(sq);

        if (is_king(p)) {
            // Une dame VOLANTE (internationales) vaut bien plus qu'une dame
            // anglaise, qui n'avance que d'une case : ~3,5 pions contre ~1,6.
            score += sign * king_value;
            score += sign * (file_bonus(col, size) / 2);
        } else {
            score += sign * VAL_MAN;

            // Ligne relative : les blancs montent (la ligne décroît), les noirs
            // descendent. On ramène tout au point de vue « distance parcourue ».
            const int rel = (c == WHITE) ? (size - 1 - row) : row;
            score += sign * advance_bonus(rel, size);
            score += sign * file_bonus(col, size);

            // Rangée de fond : la dernière pour les blancs, la ligne 0 pour les
            // noirs. La garder empêche l'adversaire d'y promouvoir.
            if ((c == WHITE && row == size - 1) || (c == BLACK && row == 0))
                back_row[c]++;
        }
    }

    // Tenir sa base, oui — mais pas au point de ne plus jamais avancer. Le bonus
    // sature vite.
    for (int c = 0; c < 2; ++c) {
        const int n = back_row[c] > 4 ? 4 : back_row[c];
        score += ((c == WHITE) ? 1 : -1) * n * 8;
    }

    // Tempo : avoir le trait vaut quelque chose, surtout dans les finales de
    // pions où l'opposition décide de tout.
    score += (b.side_to_move() == WHITE) ? 4 : -4;

    return score;
}

int evaluate(const Board& b) {
    const int s = evaluate_white(b);
    return (b.side_to_move() == WHITE) ? s : -s;
}

} // namespace dames
