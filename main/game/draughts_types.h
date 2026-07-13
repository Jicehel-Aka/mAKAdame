/*
===============================================================================
  draughts_types.h — Types de base (mAKAdames)
-------------------------------------------------------------------------------
  DEUX VARIANTES, UN SEUL MOTEUR

    - DAMES INTERNATIONALES  10x10, 50 cases jouables, 20 pions par camp
    - DAMES ANGLAISES        8x8,   32 cases jouables, 12 pions par camp

  Ce ne sont PAS le meme jeu sur un plateau plus petit. Les quatre regles qui
  font l'identite des internationales s'INVERSENT toutes :

  +------------------------+----------------------+------------------------+
  |                        | Internationales      | Anglaises              |
  +------------------------+----------------------+------------------------+
  | Le pion capture...     | dans les 4 directions| en AVANT seulement     |
  | La dame...             | est VOLANTE          | avance d'UNE case      |
  | La prise...            | doit etre MAXIMALE   | est libre (obligatoire |
  |                        |                      | mais pas maximale)     |
  | Un pion qui atteint la | ne promeut PAS,      | PROMEUT, et le coup    |
  | derniere rangee en     | il continue en pion  | S'ARRETE la            |
  | pleine rafle...        |                      |                        |
  +------------------------+----------------------+------------------------+
  | Qui commence           | les BLANCS           | les NOIRS              |
  +------------------------+----------------------+------------------------+

  Une seule regle est commune — et c'est heureusement la plus subtile : le COUP
  TURC. Dans les deux variantes, les pions captures ne sont retires qu'a la FIN
  de la rafle : ils bloquent donc le passage et ne peuvent etre sautes deux fois.

  Le tout est valide par perft sur LES DEUX variantes, contre les valeurs de
  reference publiees. Parametrer un moteur prouve sans le reprouver, c'est
  perdre la preuve.
===============================================================================
*/
#pragma once
#include <stdint.h>

namespace dames {

// -----------------------------------------------------------------------------
// Couleurs
// -----------------------------------------------------------------------------
enum Color : uint8_t { WHITE = 0, BLACK = 1, COLOR_NONE = 2 };
inline Color opposite(Color c) { return (Color)(c ^ 1); }

// -----------------------------------------------------------------------------
// Pieces. Case vide = 0 : le test « occupee ? » est immediat.
//   bits 0..1 : type (1 = pion, 2 = dame)
//   bit  2    : couleur
// -----------------------------------------------------------------------------
typedef uint8_t Piece;

constexpr Piece EMPTY_SQ = 0;
constexpr Piece W_MAN    = 1;
constexpr Piece W_KING   = 2;
constexpr Piece B_MAN    = 5;
constexpr Piece B_KING   = 6;

inline bool  is_empty(Piece p) { return p == EMPTY_SQ; }
inline Color color_of(Piece p) { return (Color)((p >> 2) & 1); }
inline bool  is_king(Piece p)  { return (p & 3) == 2; }
inline bool  is_man(Piece p)   { return (p & 3) == 1; }

// =============================================================================
//  Variantes
// =============================================================================
enum VariantId : uint8_t {
    VAR_INTERNATIONAL = 0,   // 10x10
    VAR_ENGLISH       = 1,   // 8x8
    VAR_COUNT
};

struct VariantDef {
    const char* name;
    uint8_t     size;                 // 8 ou 10
    uint8_t     nsq;                  // 32 ou 50 cases jouables
    uint8_t     per_row;              // 4 ou 5 cases jouables par ligne
    uint8_t     men_rows;             // rangees de pions au depart (3 ou 4)
    bool        men_capture_backward; // le pion prend-il en arriere ?
    bool        flying_king;          // la dame est-elle volante ?
    bool        max_capture;          // la rafle doit-elle etre maximale ?
    bool        promotion_ends_move;  // promouvoir arrete-t-il la rafle ?
    Color       first_player;
};

// On dimensionne tout pour la plus grande variante et on n'utilise que les `nsq`
// premieres cases : aucune allocation dynamique dans le moteur.
constexpr int MAX_NSQ = 50;

// Selectionne la variante. RECONSTRUIT les tables (voisins, lignes, colonnes).
// DOIT etre appelee avant toute utilisation du plateau.
void set_variant(VariantId v);
const VariantDef& variant();
VariantId variant_id();

int nsq();   // nombre de cases jouables de la variante courante

// -----------------------------------------------------------------------------
// Cases. Ligne et colonne sont PRECALCULEES par variante. Les recalculer a
// chaque appel imposerait une division par une valeur d'execution (4 ou 5) dans
// des boucles chaudes — l'evaluation, notamment, est appelee des centaines de
// milliers de fois par seconde.
// -----------------------------------------------------------------------------
extern uint8_t SQ_ROW[MAX_NSQ];
extern uint8_t SQ_COL[MAX_NSQ];

inline int sq_row(int sq) { return SQ_ROW[sq]; }
inline int sq_col(int sq) { return SQ_COL[sq]; }

int  rc_to_sq(int r, int c);
bool rc_playable(int r, int c);

inline int sq_to_notation(int sq) { return sq + 1; }

// -----------------------------------------------------------------------------
// Directions diagonales. L'ordre compte : 0 et 1 « montent » (vers la ligne 0),
// ce sont donc les directions AVANT des blancs ; 2 et 3 celles des noirs.
// -----------------------------------------------------------------------------
enum Dir : uint8_t { UP_LEFT = 0, UP_RIGHT = 1, DOWN_LEFT = 2, DOWN_RIGHT = 3 };
constexpr int NDIR = 4;

// -----------------------------------------------------------------------------
// Coup
// -----------------------------------------------------------------------------
// `cap_mask` : un bit par case capturee. Avec 50 cases, un uint64_t suffit — la
// ou un tableau couterait 20 octets par coup. Il rend aussi triviales les deux
// verifications du COUP TURC : un pion deja saute ne peut pas l'etre a nouveau,
// et il bloque le passage jusqu'a la fin de la rafle.
struct Move {
    uint8_t  from     {0};
    uint8_t  to       {0};
    uint8_t  n_cap    {0};
    uint8_t  promo    {0};
    uint64_t cap_mask {0};

    bool is_capture() const { return n_cap > 0; }
    bool is_null()    const { return from == 0 && to == 0 && n_cap == 0 && cap_mask == 0; }

    bool operator==(const Move& o) const {
        return from == o.from && to == o.to && cap_mask == o.cap_mask && promo == o.promo;
    }
    bool operator!=(const Move& o) const { return !(*this == o); }
};

constexpr Move NULL_MOVE = {};

constexpr int MAX_MOVES = 256;

struct MoveList {
    Move moves[MAX_MOVES];
    int  count {0};

    void clear() { count = 0; }
    void add(const Move& m) { if (count < MAX_MOVES) moves[count++] = m; }
    Move&       operator[](int i)       { return moves[i]; }
    const Move& operator[](int i) const { return moves[i]; }
};

} // namespace dames
