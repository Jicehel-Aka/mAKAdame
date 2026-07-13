/*
===============================================================================
  rules.cpp — Tests cibles des regles que perft NE COUVRE PAS (mAKAdames)
-------------------------------------------------------------------------------
  Depuis la position de depart, la premiere dame n'apparait pas avant le coup 11 :
  perft(8) ne teste donc AUCUNE regle de la dame. Ces tests-ci portent sur des
  positions construites a la main, dont on peut calculer la reponse exacte.
===============================================================================
*/
#include "../main/game/draughts_board.h"
#include <stdio.h>
#include <string.h>

using namespace dames;
static int fails = 0;

static void check(const char* name, long got, long want) {
    const bool ok = (got == want);
    if (!ok) fails++;
    printf("  %-52s %4ld (attendu %4ld)  %s\n", name, got, want, ok ? "OK" : "<<< ECHEC");
}

static int nmoves(const char* fen) {
    Board b; if (!b.set_fen(fen)) { printf("FEN KO: %s\n", fen); fails++; return -1; }
    MoveList l; b.generate_moves(l);
    return l.count;
}

static int maxcap(const char* fen) {
    Board b; if (!b.set_fen(fen)) { printf("FEN KO\n"); fails++; return -1; }
    MoveList l; b.generate_moves(l);
    int m = 0;
    for (int i = 0; i < l.count; ++i) if (l[i].n_cap > m) m = l[i].n_cap;
    return m;
}
static int promo_of_first(const char* fen) {
    Board b; if (!b.set_fen(fen)) { fails++; return -1; }
    MoveList l; b.generate_moves(l);
    return l.count ? l[0].promo : -1;
}

static void dump(const char* fen) {
    Board b; b.set_fen(fen);
    MoveList l; b.generate_moves(l);
    char s[32];
    for (int i = 0; i < l.count; ++i) {
        Board::move_to_string(l[i], s, sizeof s);
        printf("      %-8s prises=%d promo=%d\n", s, l[i].n_cap, l[i].promo);
    }
}

int main() {
    zobrist_init();

    printf("\n=== 1) DAME VOLANTE : mobilite\n");
    // Dame blanche seule sur la case 28 = (ligne 5, colonne 4). Longueurs des
    // quatre diagonales depuis cette case : 4 + 5 + 4 + 4 = 17.
    check("Dame seule en 28, plateau vide -> 17 coups", nmoves("W:WK28:B"), 17);

    printf("\n=== 2) DAME VOLANTE : prise a distance, choix de l'arrivee\n");
    // Dame en 46 = (9,0). Pion noir en 41 = (8,1). Au-dela, la grande diagonale
    // est vide : la dame peut se poser sur N'IMPORTE laquelle des 8 cases.
    check("Dame 46 prend 41 -> 8 arrivees possibles", nmoves("W:WK46:B41"), 8);
    dump("W:WK46:B41");

    printf("\n=== 3) RAFLE MAXIMALE OBLIGATOIRE\n");
    {
        // Pion blanc en 11 = (2,1). Noirs en 7 = (1,2) et 8 = (1,4).
        // Une seule rafle possible : 2 prises. Le coup simple est INTERDIT.
        Board b; b.set_fen("W:W11:B7,8");
        MoveList l; b.generate_moves(l);
        check("Deux prises disponibles -> 1 seul coup legal", l.count, 1);
        check("  ... et il capture bien 2 pions", l.count ? l[0].n_cap : -1, 2);
    }

    printf("\n=== 4) PROMOTION : seulement si le pion S'ARRETE (regle piegeuse)\n");
    {
        // (a) Pion 11 prend le noir en 7, s'ARRETE sur la case 2 (derniere
        //     rangee) -> il DEVIENT dame.
        Board b; b.set_fen("W:W11:B7");
        MoveList l; b.generate_moves(l);
        check("(a) s'arrete sur la derniere rangee -> 1 coup", l.count, 1);
        check("(a) ... promo = 1", l.count ? l[0].promo : -1, 1);

        // (b) MEME depart, mais un second noir en 8 permet de continuer la rafle.
        //     Le pion TRAVERSE la derniere rangee et repart : il ne promeut PAS.
        //     C'est l'erreur classique.
        Board c; c.set_fen("W:W11:B7,8");
        MoveList m; c.generate_moves(m);
        check("(b) traverse la derniere rangee -> 1 coup", m.count, 1);
        check("(b) ... promo = 0  <-- LA regle piegeuse", m.count ? m[0].promo : -1, 0);
        check("(b) ... et il finit en 13", m.count ? sq_to_notation(m[0].to) : -1, 13);
        dump("W:W11:B7,8");
    }

    printf("\n=== 5) COUP TURC : un pion capture BLOQUE et ne se resaute pas\n");
    {
        // Dame blanche en 26 = (5,0). Noirs en 21 = (4,1), 12 = (2,3), 13 = (2,5).
        // Rafle : 21, puis 12, puis 13 -> 3 prises.
        // Arrivee possible en (3,6) ; de la, la dame "verrait" a nouveau le noir
        // en 13 (2,5)... mais il est DEJA capture : il reste sur le plateau et
        // bloque. Sans la regle du coup turc, on trouverait 4 prises.
        Board b; b.set_fen("W:WK26:B21,12,13");
        MoveList l; b.generate_moves(l);
        int best = 0;
        for (int i = 0; i < l.count; ++i) if (l[i].n_cap > best) best = l[i].n_cap;
        check("Rafle maximale = 3 (et NON 4)", best, 3);
        dump("W:WK26:B21,12,13");
    }

    printf("\n=== 6) LE PION CAPTURE EN ARRIERE (contrairement aux dames anglaises)\n");
    {
        // Pion blanc en 28 = (5,4). Noir DERRIERE lui en 33 = (6,5)... le pion
        // blanc monte, donc (6,5) est derriere. Il doit pouvoir le prendre.
        Board b; b.set_fen("W:W28:B33");
        MoveList l; b.generate_moves(l);
        int caps = 0;
        for (int i = 0; i < l.count; ++i) if (l[i].is_capture()) caps++;
        check("Pion 28, noir derriere en 33 -> prise en arriere", caps, 1);
    }

    printf("\n=== 7) BLOCAGE = DEFAITE (il n'y a pas de pat nul aux dames)\n");
    {
        // Pion blanc en 46 = (9,0), coince dans le coin par un pion noir en 41.
        // Il ne peut ni avancer ni prendre (pas de case au-dela de 41).
        Board b; b.set_fen("W:W46:B41,37");
        check("Blanc sans aucun coup -> RESULT_LOSS", b.game_result(), RESULT_LOSS);
    }

    // =========================================================================
    //  DAMES ANGLAISES : les memes regles, INVERSEES.
    // =========================================================================
    //  C'est ici que se joue la credibilite du parametrage. Si un seul drapeau
    //  n'etait pas cable, perft resterait juste (il ne teste pas les dames) et
    //  le jeu serait faux en silence.
    // =========================================================================
    set_variant(VAR_ENGLISH);
    printf("\n\n############ DAMES ANGLAISES (8x8) ############\n");

    printf("\n=== A) La dame anglaise n'est PAS volante : elle avance d'UNE case\n");
    // Dame blanche seule au centre : 4 directions x 1 case = 4 coups.
    // (Aux internationales, la meme dame en aurait une douzaine.)
    check("Dame seule au centre -> 4 coups (et non 12+)", nmoves("W:WK15:B"), 4);

    printf("\n=== B) Le pion anglais ne capture QU'EN AVANT\n");
    {
        // Pion blanc en 15 = (3,4). Il monte. Un noir DERRIERE lui, en 19 = (4,5).
        // Aux internationales il le prendrait ; aux anglaises, non.
        const int caps = maxcap("W:W15:B19");
        check("Noir DERRIERE le pion -> aucune prise", caps, 0);
        // Le meme noir DEVANT (en 11 = (2,3)) doit, lui, etre pris.
        check("Noir DEVANT le pion  -> prise", maxcap("W:W15:B11"), 1);
    }

    printf("\n=== C) La rafle N'EST PAS maximale : on choisit librement\n");
    {
        // Position ou coexistent une prise SIMPLE (21x14) et une prise DOUBLE
        // (24x8). Aux INTERNATIONALES, seule la double serait legale — la simple
        // serait eliminee par la rafle maximale (cf. test 3 plus haut, ou deux
        // prises disponibles ne laissaient QU'UN SEUL coup legal).
        // Aux ANGLAISES, LES DEUX sont legales : la prise est obligatoire, son
        // AMPLEUR ne l'est pas. C'est le joueur qui choisit.
        Board b; b.set_fen("W:W21,24:B17,19,11");
        MoveList l; b.generate_moves(l);
        int n1 = 0, n2 = 0;
        for (int i = 0; i < l.count; ++i) {
            if (l[i].n_cap == 1) n1++;
            if (l[i].n_cap >= 2) n2++;
        }
        printf("      prises simples : %d | rafles multiples : %d\n", n1, n2);
        check("La prise SIMPLE reste legale malgre la double", n1, 1);
        check("  ... et la double aussi", n2, 1);
        dump("W:W21,24:B17,19,11");
    }

    printf("\n=== D) La promotion ARRETE le coup (inverse des internationales)\n");
    {
        // Pion blanc en 10 = (2,3). Noir en 6 = (1,2). Il saute en 1 = (0,1),
        // derniere rangee -> il PROMEUT et le coup s'arrete la, MEME si un second
        // noir en 2 lui permettait de continuer.
        // Aux internationales, il traverserait sans promouvoir et continuerait.
        const int p = promo_of_first("W:W10:B6,2");
        check("Atteint la derniere rangee en pleine rafle -> PROMEUT", p, 1);
        check("  ... et le coup s'arrete : 1 seule prise", maxcap("W:W10:B6,2"), 1);
    }

    set_variant(VAR_INTERNATIONAL);   // on rend le moteur a son etat par defaut

    printf("\n===============================================================\n");
    if (fails == 0) printf("TOUS LES TESTS DE REGLES PASSENT.\n");
    else            printf("%d ECHEC(S).\n", fails);
    printf("===============================================================\n");
    return fails ? 1 : 0;
}
