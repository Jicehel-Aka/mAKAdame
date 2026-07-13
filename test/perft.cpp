/*
===============================================================================
  perft.cpp — Validation de la generation de coups, LES DEUX VARIANTES
-------------------------------------------------------------------------------
  INTERNATIONALES 10x10 (blancs au trait) :
      1:9  2:81  3:658  4:4265  5:27117  6:167140  7:1049442  8:6483961

  ANGLAISES 8x8 (NOIRS au trait) :
      1:7  2:49  3:302  4:1469  5:7361  6:36768  7:179740  8:845931

  Les deux jeux de valeurs sont publies. Parametrer un moteur prouve sans le
  REPROUVER, c'est perdre la preuve : on verifie donc les deux, a chaque build.
===============================================================================
*/
#include "../main/game/draughts_board.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <chrono>

using namespace dames;

static uint64_t perft(Board& b, int depth) {
    MoveList l;
    b.generate_moves(l);
    if (depth == 1) return (uint64_t)l.count;
    if (l.count == 0) return 0;

    uint64_t n = 0;
    UndoInfo u;
    for (int i = 0; i < l.count; ++i) {
        b.make_move(l[i], u);
        n += perft(b, depth - 1);
        b.unmake_move(l[i], u);
    }
    return n;
}

static int run(VariantId v, const uint64_t* ref, int maxd) {
    Board b;
    b.set_variant_and_reset(v);

    char fen[256]; b.to_fen(fen, sizeof fen);
    printf("\n=== %s  (%dx%d, %d cases, %s au trait)\n",
           variant().name, variant().size, variant().size, variant().nsq,
           b.side_to_move() == WHITE ? "BLANCS" : "NOIRS");
    printf("    %s\n\n", fen);

    int fails = 0;
    for (int d = 1; d <= maxd; ++d) {
        Board bb; bb.set_variant_and_reset(v);
        const uint64_t got = perft(bb, d);
        const bool ok = (got == ref[d]);
        if (!ok) fails++;
        printf("    perft(%d) = %-11llu  attendu %-11llu  %s\n",
               d, (unsigned long long)got, (unsigned long long)ref[d],
               ok ? "OK" : "<<<<<< ECHEC");

        // Reversibilite : apres des millions de make/unmake, position ET cle
        // Zobrist doivent etre strictement identiques a l'origine.
        char after[256]; bb.to_fen(after, sizeof after);
        Board fresh; fresh.set_variant_and_reset(v);
        if (strcmp(after, fen) != 0 || fresh.key() != bb.key()) {
            printf("       !! MAKE/UNMAKE NON REVERSIBLE\n");
            fails++;
        }
    }
    return fails;
}

int main() {
    zobrist_init();

    const uint64_t REF_INT[] = { 0, 9, 81, 658, 4265, 27117, 167140, 1049442, 6483961 };
    const uint64_t REF_ENG[] = { 0, 7, 49, 302, 1469, 7361,  36768,  179740,  845931  };

    auto t0 = std::chrono::steady_clock::now();
    int fails = run(VAR_INTERNATIONAL, REF_INT, 8)
              + run(VAR_ENGLISH,       REF_ENG, 8);
    auto t1 = std::chrono::steady_clock::now();

    printf("\n---------------------------------------------------------------\n");
    printf("%.2f s\n", std::chrono::duration<double>(t1 - t0).count());
    printf(fails ? "RESULTAT : %d ECHEC(S) - regles fausses.\n"
                 : "RESULTAT : LES DEUX VARIANTES PASSENT.\n", fails);
    printf("---------------------------------------------------------------\n");
    return fails ? 1 : 0;
}
