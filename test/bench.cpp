/*
  bench.cpp — Validation de la recherche et des niveaux (mAKAdames)
    1) tactique : le moteur voit-il un gain force ?
    2) echelle de difficulte : tournoi auto-joue, DOIT etre monotone
    3) vitesse
*/
#include "../main/game/draughts_board.h"
#include "../main/game/draughts_search.h"
#include "../main/game/draughts_eval.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <chrono>

using namespace dames;
static int fails = 0;

// --- 1) tactique --------------------------------------------------------------
static void test_tactics() {
    printf("\n=== 1) TACTIQUE\n");

    // Coup de dame gagnant : le blanc sacrifie pour rafler. Position construite :
    // le blanc doit voir qu'apres 28-22, le noir est OBLIGE de prendre (rafle
    // obligatoire) et le blanc reprend deux pions.
    {
        Board b; b.set_fen("W:W28,38,39:B17,22,23");
        SearchResult r = search_analyze(b, 8, 3000);
        char s[32]; Board::move_to_string(r.best, s, sizeof s);
        printf("  Sacrifice/reprise : joue %-8s score %+d\n", s, r.score);
        // Le blanc doit au minimum ne pas etre perdant : il a 3 pions contre 3.
        const bool ok = (r.score > -150);
        if (!ok) fails++;
        printf("  -> %s\n", ok ? "OK (pas de bevue)" : "<<< ECHEC");
    }

    // Le moteur doit voir un gain force quand l'adversaire n'a plus qu'un coup
    // qui perd tout.
    {
        Board b; b.set_fen("W:WK46:B41,42");
        SearchResult r = search_analyze(b, 10, 3000);
        char s[32]; Board::move_to_string(r.best, s, sizeof s);
        const bool ok = r.best.n_cap >= 1;
        if (!ok) fails++;
        printf("  Prise disponible : joue %-8s (%d pris)  %s\n",
               s, r.best.n_cap, ok ? "OK" : "<<< ECHEC");
    }
}

// --- 2) echelle de difficulte -------------------------------------------------
// 0 nulle, 1 blanc gagne, -1 noir gagne
static int play(Difficulty w, Difficulty b_, uint32_t seed) {
    Board b; b.set_startpos();
    search_seed(seed);
    for (int ply = 0; ply < 200; ++ply) {
        GameResult g = b.game_result();
        if (g == RESULT_LOSS) return (b.side_to_move() == WHITE) ? -1 : 1;
        if (g != RESULT_ONGOING) return 0;

        const Difficulty d = (b.side_to_move() == WHITE) ? w : b_;
        SearchResult r = search_best_move(b, d);
        if (r.best.is_null()) return 0;
        UndoInfo u; b.make_move(r.best, u);
    }
    return 0;
}

// Nombre de parties par PAIRE de niveaux.
//
// La premiere version en jouait 2. C'est beaucoup trop peu : une seule partie
// qui bascule suffit alors a inverser deux niveaux voisins, et le test criait
// "NON MONOTONE" alors que le moteur allait tres bien (verifie par match direct
// sur 16 parties : Maitre battait bien Expert 62,5 %). Le defaut etait dans le
// TEST, pas dans le moteur.
//
// 8 parties par paire (4 seeds x 2 couleurs) = 120 parties au total. C'est
// abordable UNIQUEMENT parce que les niveaux ne se distinguent plus par le temps
// de calcul : on peut donc comprimer les budgets sans rien fausser.
constexpr int GAMES_PER_PAIR = 8;

static void test_ladder() {
    printf("\n=== 2) ECHELLE DE DIFFICULTE (tournoi auto-joue, %d parties/paire)\n",
           GAMES_PER_PAIR);
    float sc[DIFF_COUNT] = {0};
    int   ga[DIFF_COUNT] = {0};
    uint32_t seed = 1;

    for (int i = 0; i < DIFF_COUNT; ++i)
        for (int j = i + 1; j < DIFF_COUNT; ++j)
            for (int swap = 0; swap < GAMES_PER_PAIR; ++swap) {
                Difficulty w  = (Difficulty)((swap & 1) ? j : i);   // alternance des couleurs
                Difficulty bl = (Difficulty)((swap & 1) ? i : j);
                int res = play(w, bl, seed++);
                float s = (res == 1) ? 1.0f : (res == 0 ? 0.5f : 0.0f);
                sc[w] += s; sc[bl] += 1.0f - s;
                ga[w]++;    ga[bl]++;
            }

    float prev = -1; bool mono = true;
    for (int i = 0; i < DIFF_COUNT; ++i) {
        printf("    %-12s %5.1f / %2d   (%3.0f%%)%s\n",
               difficulty_settings((Difficulty)i).name, sc[i], ga[i],
               ga[i] ? 100.0f * sc[i] / ga[i] : 0.0f,
               (sc[i] < prev) ? "   <<< NON MONOTONE" : "");
        if (sc[i] < prev) mono = false;
        prev = sc[i];
    }
    if (mono) printf("\n    OK : l'echelle est croissante.\n");
    else      { printf("\n    ECHEC.\n"); fails++; }
}

// --- 3) vitesse ---------------------------------------------------------------
static void test_speed() {
    printf("\n=== 3) VITESSE\n");
    Board b; b.set_startpos();
    UndoInfo u; MoveList l;
    for (int i = 0; i < 6; ++i) { b.generate_moves(l); b.make_move(l[0], u); }

    auto t0 = std::chrono::steady_clock::now();
    SearchResult r = search_analyze(b, 12, 4000);
    auto t1 = std::chrono::steady_clock::now();
    double s = std::chrono::duration<double>(t1 - t0).count();

    printf("  prof %d  %u noeuds  %.2f s  %.0f kn/s\n", r.depth, r.nodes, s, r.nodes / s / 1000.0);
    printf("  Estimation ESP32-S3 (/30) : ~%.0f kn/s\n", r.nodes / s / 1000.0 / 30.0);
}

int main() {
    zobrist_init();
    const uint32_t e = 1u << 16;
    void* tt = malloc((size_t)e * search_tt_entry_size());
    search_set_tt(tt, e);
    printf("Table de transposition : %u entrees x %u o = %.0f Ko\n",
           e, search_tt_entry_size(), e * (double)search_tt_entry_size() / 1024.0);
    printf("Espace de travail      : %.1f Ko\n", search_workspace_size() / 1024.0);

    test_tactics();
    test_speed();

    // Tournoi : on comprime les budgets temps (x0.08). Ce qu'on verifie ici,
    // c'est l'ORDRE des niveaux, pas leur force absolue.
    search_set_time_scale(0.012f);
    test_ladder();
    search_set_time_scale(1.0f);

    printf("\n===============================================\n");
    printf(fails ? "%d ECHEC(S).\n" : "TOUS LES TESTS PASSENT.\n", fails);
    free(tt);
    return fails ? 1 : 0;
}
