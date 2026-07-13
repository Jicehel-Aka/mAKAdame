/*
===============================================================================
  draughts_board.h — Position et génération de coups (mAKAdames)
-------------------------------------------------------------------------------
  Contient TOUTES les règles des dames internationales :

    - le pion avance en diagonale, mais CAPTURE dans les quatre directions
      (y compris en arrière) ;
    - la dame est « volante » : elle glisse d'autant de cases qu'elle veut, et
      capture à distance ;
    - la RAFLE MAXIMALE est obligatoire : parmi toutes les prises possibles, seules
      celles qui capturent le PLUS de pions sont légales ;
    - COUP TURC : les pions capturés ne sont retirés qu'à la FIN de la rafle. Ils
      continuent donc de bloquer le passage, et ne peuvent pas être sautés deux
      fois ;
    - un pion qui S'ARRÊTE sur la dernière rangée devient dame. S'il ne fait que
      la TRAVERSER au cours d'une rafle, il reste pion.

  Validé par perft (test/perft.cpp) contre les valeurs de référence publiées.
===============================================================================
*/
#pragma once
#include "draughts_types.h"

namespace dames {

// -----------------------------------------------------------------------------
// De quoi annuler un coup. La pièce déplacée peut avoir promu, et une rafle
// retire jusqu'à une douzaine de pions : rien de tout cela n'est recalculable
// depuis la position d'arrivée.
// -----------------------------------------------------------------------------
struct UndoInfo {
    Piece    moved;        // la pièce AVANT le coup (donc avant promotion)
    uint64_t cap_mask;     // cases capturées
    Piece    cap_piece[20];// pièces capturées, dans l'ordre des bits croissants
    uint8_t  n_cap;
    uint8_t  quiet_count;  // compteur de la règle des 25 coups, AVANT
    uint64_t key;
};

constexpr int MAX_HISTORY = 1024;

enum GameResult : uint8_t {
    RESULT_ONGOING = 0,
    RESULT_LOSS,             // le camp au trait n'a plus AUCUN coup : il a perdu
    RESULT_DRAW_25MOVES,
    RESULT_DRAW_REPETITION,
};

class Board {
public:
    Board();

    // Change de variante ET remet la position de depart. C'est le seul point
    // d'entree : changer de variante sans reinitialiser laisserait un plateau
    // 10x10 dans un moteur qui croit jouer en 8x8.
    void set_variant_and_reset(VariantId v);

    void set_startpos();

    // Chargement/écriture d'une position au format « FEN dames » simplifié :
    //   "W:Wk31,32,...:Bk1,2,..."  (préfixe k = dame)
    // Utilisé par les tests et la sauvegarde.
    bool set_fen(const char* fen);
    void to_fen(char* out, int out_size) const;

    Piece    piece_at(int sq) const { return m_sq[sq]; }
    Color    side_to_move()   const { return m_side; }
    uint64_t key()            const { return m_key; }
    int      ply()            const { return m_ply; }
    uint8_t  quiet_count()    const { return m_quiet; }
    int      count(Color c, bool king) const { return m_count[c][king ? 1 : 0]; }

    // Coups strictement légaux, rafle maximale déjà appliquée. Il n'y a pas de
    // notion de « pseudo-légal » aux dames : aucun coup ne peut mettre son propre
    // camp en échec, cette notion n'existe pas. Tout est légal ou ne l'est pas.
    void generate_moves(MoveList& list) const;

    // Vrai si au moins une prise existe (donc si les coups simples sont interdits).
    bool has_capture() const;

    void make_move(const Move& m, UndoInfo& undo);
    void unmake_move(const Move& m, const UndoInfo& undo);

    void make_null_move(UndoInfo& undo);
    void unmake_null_move(const UndoInfo& undo);

    GameResult game_result();
    bool is_repetition(int count_needed = 2) const;

    // Retrouve le coup légal complet à partir d'un simple couple (départ,
    // arrivée). ATTENTION : aux dames, ce couple peut être AMBIGU — deux rafles
    // différentes peuvent partir et arriver aux mêmes cases en capturant des
    // pions différents. La fonction renvoie alors le nombre de candidats, et
    // l'IHM doit faire choisir le joueur.
    int  find_moves(int from, int to, Move* out, int max_out);

    static void move_to_string(const Move& m, char* out, int out_size);

    // -------------------------------------------------------------------------
    // CHEMINS de rafle — pour l'INTERFACE uniquement, jamais pour la recherche.
    //
    // Une rafle peut etre AMBIGUE : deux sequences differentes peuvent partir de
    // la meme case, arriver a la meme case, et pourtant capturer des pions
    // DIFFERENTS. Le couple (depart, arrivee) ne suffit donc pas a designer un
    // coup. La seule saisie qui leve l'ambiguite est celle qu'on fait sur un vrai
    // damier : ETAPE PAR ETAPE.
    //
    // Le Move compact (from/to/masque) ne porte pas le chemin — et c'est
    // volontaire : le stocker couterait 20 octets par coup dans la recherche, ou
    // il ne sert a rien. On ne le reconstruit donc qu'ici, pour la seule piece
    // que le joueur a selectionnee.
    // -------------------------------------------------------------------------
    struct CapturePath {
        uint8_t steps[24];   // cases d'arrivee successives (hors case de depart)
        uint8_t n_steps;
        Move    move;        // le coup complet correspondant
    };
    int generate_capture_paths(int from, CapturePath* out, int max_out) const;

    const uint64_t* history_keys() const { return m_history_keys; }

private:
    Piece    m_sq[MAX_NSQ];
    Color    m_side;
    uint64_t m_key;
    uint8_t  m_count[2][2];    // [couleur][0 = pions, 1 = dames]

    // Règle des 25 coups : compte les coups consécutifs SANS prise et SANS
    // déplacement de pion (donc les coups de dames « stériles »).
    uint8_t  m_quiet;

    uint64_t m_history_keys[MAX_HISTORY];
    int      m_ply;

    void clear();
    void recompute();

    void add_piece(int sq, Piece p);
    void remove_piece(int sq);

    // Génération des rafles. On explore l'arbre des prises en profondeur, en
    // gardant UNIQUEMENT les séquences de longueur maximale.
    void gen_captures(MoveList& list) const;
    void gen_quiet(MoveList& list) const;
};

void zobrist_init(uint64_t seed = 0x9E3779B97F4A7C15ULL);

// Table des voisins, précalculée : NEXT[case][direction] = case voisine, ou -1
// si l'on sort du plateau. Elle remplace tout calcul de coordonnées dans les
// boucles chaudes.
extern int8_t NEXT[MAX_NSQ][NDIR];

} // namespace dames
