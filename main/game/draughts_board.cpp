/*
===============================================================================
  draughts_board.cpp — Plateau des dames internationales (mAKAdames)
===============================================================================
*/
#include "draughts_board.h"
#include <string.h>
#include <stdio.h>

namespace dames {

// =============================================================================
//  Tables
// =============================================================================
int8_t  NEXT[MAX_NSQ][NDIR];
uint8_t SQ_ROW[MAX_NSQ];
uint8_t SQ_COL[MAX_NSQ];

static uint64_t Z_PIECE[8][MAX_NSQ];
static uint64_t Z_SIDE;
static bool     g_ready = false;

// -----------------------------------------------------------------------------
// Definition des deux variantes.
//
// Tout ce qui les distingue tient dans ces quelques drapeaux. C'est deliberé :
// une regle codee en dur quelque part dans le generateur serait une regle qu'on
// oublierait de basculer.
// -----------------------------------------------------------------------------
static const VariantDef VARIANTS[VAR_COUNT] = {
    // nom              taille nsq per_row men_rows  arriere volante maxi  promo_stop  1er
    { "Internationales",  10,  50,   5,      4,      true,   true,   true,  false,     WHITE },
    { "Anglaises",         8,  32,   4,      3,      false,  false,  false, true,      BLACK },
};

static VariantId g_var = VAR_INTERNATIONAL;

const VariantDef& variant()    { return VARIANTS[g_var]; }
VariantId         variant_id() { return g_var; }
int               nsq()        { return VARIANTS[g_var].nsq; }

int rc_to_sq(int r, int c) { return r * VARIANTS[g_var].per_row + c / 2; }

bool rc_playable(int r, int c) {
    const int n = VARIANTS[g_var].size;
    return r >= 0 && r < n && c >= 0 && c < n && ((r + c) & 1);
}

static uint64_t xorshift64(uint64_t& s) {
    s ^= s >> 12;  s ^= s << 25;  s ^= s >> 27;
    return s * 0x2545F4914F6CDD1DULL;
}

// Décalage de ligne/colonne pour chacune des quatre diagonales.
static const int DR[NDIR] = { -1, -1, +1, +1 };
static const int DC[NDIR] = { -1, +1, -1, +1 };

// Reconstruit les tables geometriques pour la variante courante : lignes,
// colonnes, voisins. TOUT depend de la taille du plateau — oublier d'en
// reconstruire une seule laisserait un moteur 10x10 dans un jeu 8x8.
static void build_tables() {
    const VariantDef& v = VARIANTS[g_var];

    for (int sq = 0; sq < v.nsq; ++sq) {
        const int r = sq / v.per_row;
        // Les cases sombres sont decalees d'une ligne a l'autre : la colonne
        // depend donc de la parite de la ligne.
        const int c = 2 * (sq % v.per_row) + ((r & 1) ? 0 : 1);
        SQ_ROW[sq] = (uint8_t)r;
        SQ_COL[sq] = (uint8_t)c;
    }

    for (int sq = 0; sq < v.nsq; ++sq) {
        const int r = SQ_ROW[sq];
        const int c = SQ_COL[sq];
        for (int d = 0; d < NDIR; ++d) {
            const int nr = r + DR[d];
            const int nc = c + DC[d];
            NEXT[sq][d] = rc_playable(nr, nc) ? (int8_t)rc_to_sq(nr, nc) : (int8_t)-1;
        }
    }
}

void set_variant(VariantId v) {
    if (v >= VAR_COUNT) v = VAR_INTERNATIONAL;
    g_var = v;
    build_tables();
}

void zobrist_init(uint64_t seed) {
    uint64_t s = seed;
    for (int p = 0; p < 8; ++p)
        for (int i = 0; i < MAX_NSQ; ++i)
            Z_PIECE[p][i] = xorshift64(s);
    Z_SIDE = xorshift64(s);

    build_tables();
    g_ready = true;
}

// =============================================================================
//  Construction
// =============================================================================
Board::Board() {
    if (!g_ready) zobrist_init();
    set_startpos();
}

void Board::set_variant_and_reset(VariantId v) {
    dames::set_variant(v);
    set_startpos();
}

void Board::clear() {
    memset(m_sq, EMPTY_SQ, sizeof(m_sq));
    memset(m_count, 0, sizeof(m_count));
    m_side  = WHITE;
    m_key   = 0;
    m_quiet = 0;
    m_ply   = 0;
}

void Board::add_piece(int sq, Piece p) {
    m_sq[sq] = p;
    m_count[color_of(p)][is_king(p) ? 1 : 0]++;
    m_key ^= Z_PIECE[p][sq];
}

void Board::remove_piece(int sq) {
    const Piece p = m_sq[sq];
    if (is_empty(p)) return;
    m_key ^= Z_PIECE[p][sq];
    m_count[color_of(p)][is_king(p) ? 1 : 0]--;
    m_sq[sq] = EMPTY_SQ;
}

void Board::recompute() {
    m_key = 0;
    memset(m_count, 0, sizeof(m_count));
    for (int i = 0; i < nsq(); ++i) {
        const Piece p = m_sq[i];
        if (is_empty(p)) continue;
        m_count[color_of(p)][is_king(p) ? 1 : 0]++;
        m_key ^= Z_PIECE[p][i];
    }
    if (m_side == BLACK) m_key ^= Z_SIDE;
}

void Board::set_startpos() {
    if (!g_ready) zobrist_init();
    clear();

    const VariantDef& v = variant();
    const int n_men = v.men_rows * v.per_row;   // 20 (10x10) ou 12 (8x8)

    // Les NOIRS occupent le haut du plateau (lignes 0..men_rows-1), les BLANCS le
    // bas. Les blancs montent toujours (la ligne decroit).
    //
    // Qui commence change selon la variante : les BLANCS aux internationales, les
    // NOIRS aux anglaises. Se tromper la-dessus fausse perft des la profondeur 1
    // — c'est d'ailleurs comme ca qu'on s'en apercoit.
    for (int i = 0; i < n_men; ++i)              m_sq[i] = B_MAN;
    for (int i = v.nsq - n_men; i < v.nsq; ++i)  m_sq[i] = W_MAN;

    m_side  = v.first_player;
    m_quiet = 0;
    m_ply   = 0;
    recompute();
}

// -----------------------------------------------------------------------------
// FEN dames simplifiée : "W:W31,32,K45:B1,2,K7"
//   - premier champ  : camp au trait (W ou B)
//   - champ W / B    : cases occupées, préfixe K pour une dame
// -----------------------------------------------------------------------------
bool Board::set_fen(const char* fen) {
    if (!g_ready) zobrist_init();
    clear();

    const char* p = fen;
    if      (*p == 'W' || *p == 'w') m_side = WHITE;
    else if (*p == 'B' || *p == 'b') m_side = BLACK;
    else return false;
    p++;

    while (*p) {
        if (*p != ':') { p++; continue; }
        p++;
        if (*p != 'W' && *p != 'B') return false;
        const Color c = (*p == 'W') ? WHITE : BLACK;
        p++;

        while (*p && *p != ':') {
            bool king = false;
            if (*p == 'K' || *p == 'k') { king = true; p++; }
            if (*p < '0' || *p > '9') { p++; continue; }

            int n = 0;
            while (*p >= '0' && *p <= '9') n = n * 10 + (*p++ - '0');
            if (n < 1 || n > nsq()) return false;

            const int sq = n - 1;
            m_sq[sq] = king ? (c == WHITE ? W_KING : B_KING)
                            : (c == WHITE ? W_MAN  : B_MAN);
            if (*p == ',') p++;
        }
    }
    recompute();
    m_ply   = 0;
    m_quiet = 0;
    return true;
}

void Board::to_fen(char* out, int out_size) const {
    int n = 0;
    n += snprintf(out + n, out_size - n, "%c", m_side == WHITE ? 'W' : 'B');

    for (int c = 0; c < 2; ++c) {
        n += snprintf(out + n, out_size - n, ":%c", c == WHITE ? 'W' : 'B');
        bool first = true;
        for (int i = 0; i < nsq(); ++i) {
            const Piece p = m_sq[i];
            if (is_empty(p) || color_of(p) != (Color)c) continue;
            n += snprintf(out + n, out_size - n, "%s%s%d",
                          first ? "" : ",", is_king(p) ? "K" : "", sq_to_notation(i));
            first = false;
            if (n >= out_size - 8) return;
        }
    }
}

// =============================================================================
//  Génération des rafles — le cœur des dames
// =============================================================================
//
//  ASTUCE CENTRALE : on ne modifie JAMAIS le plateau pendant l'exploration.
//
//  Ce n'est pas de la coquetterie, c'est ce qui rend le « coup turc » correct
//  sans effort. Pendant une rafle :
//    - la pièce qui rafle a quitté sa case de départ : cette case est donc VIDE
//      (et peut même servir de case d'arrivée en cours de route) ;
//    - les pions capturés restent sur le plateau. Ils BLOQUENT le passage, et
//      ne peuvent pas être sautés une seconde fois.
//
//  Il suffit donc de tester :
//      « case vide »  <=>  m_sq[s] == 0  OU  s == case de départ
//      « déjà pris »  <=>  bit s de cap_mask
//
//  Aucune copie du plateau, aucune restauration, aucun état à défaire.
//
// =============================================================================

struct CapDfs {
    const Board* b;
    MoveList*    list;
    int          best;      // longueur de la meilleure rafle trouvée jusqu'ici
    int          origin;
    Color        us;
    int          promo_row;

    // Les drapeaux de la variante, copiés ici une fois pour toutes : les relire
    // dans la boucle chaude coûterait un déréférencement par nœud.
    bool         max_capture;
    bool         back_capture;
    bool         promo_ends;
};

// Une direction est-elle « en avant » pour ce camp ? Les blancs montent (dir 0
// et 1), les noirs descendent (2 et 3).
static inline bool is_forward(int d, Color us) {
    return (us == WHITE) ? (d < 2) : (d >= 2);
}

static inline bool cell_free(const CapDfs& x, int s) {
    return x.b->piece_at(s) == EMPTY_SQ || s == x.origin;
}

// Enregistre une rafle terminée.
static void record(CapDfs& x, int to, int n, uint64_t mask, bool promo) {
    // RAFLE MAXIMALE : obligatoire aux internationales, PAS aux anglaises.
    // Aux anglaises, la prise reste obligatoire — mais on choisit librement
    // LAQUELLE. On garde donc toutes les rafles complètes, courtes comprises.
    if (x.max_capture) {
        if (n < x.best) return;                        // trop courte : interdite
        if (n > x.best) { x.list->clear(); x.best = n; }// on a fait mieux : le
                                                        // reste est caduc
    }

    // Déduplication. Deux ordres de capture différents qui prennent LES MÊMES
    // pions et finissent sur LA MÊME case sont, réglementairement, un seul et
    // même coup (la position d'arrivée est identique). Sans ce filtre, perft
    // compterait plusieurs fois le même coup.
    for (int i = 0; i < x.list->count; ++i) {
        const Move& e = (*x.list)[i];
        if (e.to == to && e.cap_mask == mask) return;
    }

    Move m;
    m.from     = (uint8_t)x.origin;
    m.to       = (uint8_t)to;
    m.n_cap    = (uint8_t)n;
    m.promo    = promo ? 1 : 0;
    m.cap_mask = mask;
    x.list->add(m);
}

// --- Rafle d'un PION ----------------------------------------------------------
// Le pion capture dans les QUATRE directions, y compris en arrière — c'est une
// des différences majeures avec les dames anglaises.
static void dfs_man(CapDfs& x, int cur, uint64_t mask, int n) {
    // ANGLAISES : un pion qui atteint la dernière rangée PROMEUT, et le coup
    // S'ARRÊTE là — même s'il pouvait encore sauter. C'est l'exact inverse des
    // internationales, où il ne promeut PAS et poursuit sa rafle en pion.
    // Cette seule ligne porte toute la différence.
    if (n > 0 && x.promo_ends && sq_row(cur) == x.promo_row) {
        record(x, cur, n, mask, true);
        return;
    }

    bool extended = false;

    for (int d = 0; d < NDIR; ++d) {
        // ANGLAISES : le pion ne capture QU'EN AVANT.
        if (!x.back_capture && !is_forward(d, x.us)) continue;

        const int n1 = NEXT[cur][d];
        if (n1 < 0) continue;

        const Piece p = x.b->piece_at(n1);
        if (is_empty(p) || color_of(p) == x.us) continue;
        if (mask & (1ULL << n1)) continue;         // déjà capturé : bloque (coup turc)

        const int n2 = NEXT[n1][d];
        if (n2 < 0 || !cell_free(x, n2)) continue;

        extended = true;
        dfs_man(x, n2, mask | (1ULL << n1), n + 1);
    }

    // Fin de rafle. Aux INTERNATIONALES, c'est SEULEMENT ici qu'un pion promeut —
    // s'il s'ARRÊTE sur la dernière rangée. S'il l'a seulement TRAVERSÉE en cours
    // de route, il est resté pion (le test ci-dessus ne s'est pas déclenché).
    if (!extended && n > 0)
        record(x, cur, n, mask, sq_row(cur) == x.promo_row);
}

// --- Rafle d'une dame NON VOLANTE (anglaises) --------------------------------
// Elle saute exactement comme un pion, mais dans les quatre directions. Et elle
// ne promeut jamais (elle est déjà dame).
static void dfs_king_short(CapDfs& x, int cur, uint64_t mask, int n) {
    bool extended = false;

    for (int d = 0; d < NDIR; ++d) {
        const int n1 = NEXT[cur][d];
        if (n1 < 0) continue;

        const Piece p = x.b->piece_at(n1);
        if (is_empty(p) || color_of(p) == x.us) continue;
        if (mask & (1ULL << n1)) continue;

        const int n2 = NEXT[n1][d];
        if (n2 < 0 || !cell_free(x, n2)) continue;

        extended = true;
        dfs_king_short(x, n2, mask | (1ULL << n1), n + 1);
    }
    if (!extended && n > 0) record(x, cur, n, mask, false);
}

// --- Rafle d'une DAME VOLANTE (internationales) -------------------------------
static void dfs_king(CapDfs& x, int cur, uint64_t mask, int n) {
    bool extended = false;

    for (int d = 0; d < NDIR; ++d) {
        // On glisse au-dessus des cases vides jusqu'à rencontrer une pièce.
        int s = NEXT[cur][d];
        while (s >= 0 && cell_free(x, s)) s = NEXT[s][d];
        if (s < 0) continue;

        const Piece p = x.b->piece_at(s);
        if (color_of(p) == x.us) continue;          // notre pièce : la route est coupée
        if (mask & (1ULL << s)) continue;           // déjà capturée : elle bloque

        // Toutes les cases vides AU-DELÀ sont des arrivées possibles : la dame
        // choisit où se poser. Chacune peut ouvrir une rafle différente — c'est
        // ce qui fait exploser le nombre de séquences, et pourquoi la rafle
        // maximale doit être calculée et non devinée.
        int t = NEXT[s][d];
        while (t >= 0 && cell_free(x, t)) {
            extended = true;
            dfs_king(x, t, mask | (1ULL << s), n + 1);
            t = NEXT[t][d];
        }
    }

    if (!extended && n > 0)
        record(x, cur, n, mask, false);             // une dame ne promeut pas
}

void Board::gen_captures(MoveList& list) const {
    const VariantDef& v = variant();

    CapDfs x;
    x.b            = this;
    x.list         = &list;
    x.best         = 1;                                  // au moins une prise
    x.us           = m_side;
    x.promo_row    = (m_side == WHITE) ? 0 : (v.size - 1);
    x.max_capture  = v.max_capture;
    x.back_capture = v.men_capture_backward;
    x.promo_ends   = v.promotion_ends_move;

    for (int sq = 0; sq < v.nsq; ++sq) {
        const Piece p = m_sq[sq];
        if (is_empty(p) || color_of(p) != m_side) continue;

        x.origin = sq;
        if (is_king(p)) {
            if (v.flying_king) dfs_king(x, sq, 0, 0);
            else               dfs_king_short(x, sq, 0, 0);
        } else {
            dfs_man(x, sq, 0, 0);
        }
    }
}

// =============================================================================
//  Chemins de rafle (IHM)
// =============================================================================
//
// Meme DFS que ci-dessus, mais on garde la trace des cases traversees. Reserve a
// l'interface : la recherche, elle, n'a que faire du chemin — seul compte le
// resultat.
//
struct PathDfs {
    const Board*        b;
    Board::CapturePath* out;
    int                 n_out;
    int                 max_out;
    int                 best;
    int                 origin;
    Color               us;
    int                 promo_row;
    bool                max_capture;
    bool                back_capture;
    bool                promo_ends;
    bool                flying;
    uint8_t             stack[24];
};

static inline bool pfree(const PathDfs& x, int s) {
    return x.b->piece_at(s) == EMPTY_SQ || s == x.origin;
}

static void prec(PathDfs& x, int depth, int n, uint64_t mask, bool promo) {
    if (x.max_capture) {                     // internationales seulement
        if (n < x.best) return;
        if (n > x.best) { x.n_out = 0; x.best = n; }
    }
    if (x.n_out >= x.max_out) return;

    Board::CapturePath& p = x.out[x.n_out];
    p.n_steps = (uint8_t)depth;
    for (int i = 0; i < depth && i < 24; ++i) p.steps[i] = x.stack[i];
    p.move.from     = (uint8_t)x.origin;
    p.move.to       = x.stack[depth - 1];
    p.move.n_cap    = (uint8_t)n;
    p.move.promo    = promo ? 1 : 0;
    p.move.cap_mask = mask;
    x.n_out++;
}

static void pdfs_man(PathDfs& x, int cur, uint64_t mask, int n, int depth) {
    // Anglaises : promouvoir arrete le coup.
    if (n > 0 && x.promo_ends && sq_row(cur) == x.promo_row) {
        prec(x, depth, n, mask, true);
        return;
    }
    bool ext = false;
    for (int d = 0; d < NDIR; ++d) {
        if (!x.back_capture && !is_forward(d, x.us)) continue;   // anglaises
        const int n1 = NEXT[cur][d];
        if (n1 < 0) continue;
        const Piece p = x.b->piece_at(n1);
        if (is_empty(p) || color_of(p) == x.us) continue;
        if (mask & (1ULL << n1)) continue;
        const int n2 = NEXT[n1][d];
        if (n2 < 0 || !pfree(x, n2)) continue;
        ext = true;
        if (depth < 24) x.stack[depth] = (uint8_t)n2;
        pdfs_man(x, n2, mask | (1ULL << n1), n + 1, depth + 1);
    }
    if (!ext && n > 0) prec(x, depth, n, mask, sq_row(cur) == x.promo_row);
}

// Dame anglaise : un seul pas, quatre directions.
static void pdfs_king_short(PathDfs& x, int cur, uint64_t mask, int n, int depth) {
    bool ext = false;
    for (int d = 0; d < NDIR; ++d) {
        const int n1 = NEXT[cur][d];
        if (n1 < 0) continue;
        const Piece p = x.b->piece_at(n1);
        if (is_empty(p) || color_of(p) == x.us) continue;
        if (mask & (1ULL << n1)) continue;
        const int n2 = NEXT[n1][d];
        if (n2 < 0 || !pfree(x, n2)) continue;
        ext = true;
        if (depth < 24) x.stack[depth] = (uint8_t)n2;
        pdfs_king_short(x, n2, mask | (1ULL << n1), n + 1, depth + 1);
    }
    if (!ext && n > 0) prec(x, depth, n, mask, false);
}

static void pdfs_king(PathDfs& x, int cur, uint64_t mask, int n, int depth) {
    bool ext = false;
    for (int d = 0; d < NDIR; ++d) {
        int s = NEXT[cur][d];
        while (s >= 0 && pfree(x, s)) s = NEXT[s][d];
        if (s < 0) continue;
        const Piece p = x.b->piece_at(s);
        if (color_of(p) == x.us) continue;
        if (mask & (1ULL << s)) continue;

        int t = NEXT[s][d];
        while (t >= 0 && pfree(x, t)) {
            ext = true;
            if (depth < 24) x.stack[depth] = (uint8_t)t;
            pdfs_king(x, t, mask | (1ULL << s), n + 1, depth + 1);
            t = NEXT[t][d];
        }
    }
    if (!ext && n > 0) prec(x, depth, n, mask, false);
}

int Board::generate_capture_paths(int from, CapturePath* out, int max_out) const {
    const Piece p = m_sq[from];
    if (is_empty(p) || color_of(p) != m_side) return 0;

    const VariantDef& v = variant();

    PathDfs x;
    x.b = this; x.out = out; x.n_out = 0; x.max_out = max_out;
    x.best = 1; x.origin = from; x.us = m_side;
    x.promo_row    = (m_side == WHITE) ? 0 : (v.size - 1);
    x.max_capture  = v.max_capture;
    x.back_capture = v.men_capture_backward;
    x.promo_ends   = v.promotion_ends_move;
    x.flying       = v.flying_king;

    if (is_king(p)) {
        if (v.flying_king) pdfs_king(x, from, 0, 0, 0);
        else               pdfs_king_short(x, from, 0, 0, 0);
    } else {
        pdfs_man(x, from, 0, 0, 0);
    }

    // La rafle MAXIMALE est obligatoire a l'echelle du PLATEAU, pas seulement de
    // la piece : une AUTRE piece peut faire mieux, et alors celle-ci n'est pas
    // jouable du tout. On filtre donc contre le vrai maximum global.
    // (Aux anglaises, ou la rafle n'a pas a etre maximale, ce filtre ne fait
    // rien : global_best vaut 1 des qu'une prise existe.)
    if (v.max_capture) {
        MoveList all;
        generate_moves(all);
        int global_best = 0;
        for (int i = 0; i < all.count; ++i)
            if (all[i].n_cap > global_best) global_best = all[i].n_cap;
        if (x.best < global_best) return 0;
    }
    return x.n_out;
}

// =============================================================================
//  Coups simples
// =============================================================================
void Board::gen_quiet(MoveList& list) const {
    const VariantDef& v   = variant();
    const Color us        = m_side;
    const int   promo_row = (us == WHITE) ? 0 : (v.size - 1);

    // Les blancs montent (directions 0 et 1), les noirs descendent (2 et 3).
    const int d0 = (us == WHITE) ? 0 : 2;

    for (int sq = 0; sq < v.nsq; ++sq) {
        const Piece p = m_sq[sq];
        if (is_empty(p) || color_of(p) != us) continue;

        if (is_king(p)) {
            if (v.flying_king) {
                // Dame VOLANTE (internationales) : elle glisse aussi loin qu'elle
                // veut, dans les quatre directions.
                for (int d = 0; d < NDIR; ++d)
                    for (int s = NEXT[sq][d]; s >= 0 && is_empty(m_sq[s]); s = NEXT[s][d]) {
                        Move m;
                        m.from = (uint8_t)sq;
                        m.to   = (uint8_t)s;
                        list.add(m);
                    }
            } else {
                // Dame ANGLAISE : une seule case, mais dans les quatre directions.
                for (int d = 0; d < NDIR; ++d) {
                    const int s = NEXT[sq][d];
                    if (s < 0 || !is_empty(m_sq[s])) continue;
                    Move m;
                    m.from = (uint8_t)sq;
                    m.to   = (uint8_t)s;
                    list.add(m);
                }
            }
        } else {
            // Pion : une case, en avant seulement. (Il ne capture, lui, que dans
            // les quatre directions — mais ça, c'est gen_captures.)
            for (int k = 0; k < 2; ++k) {
                const int s = NEXT[sq][d0 + k];
                if (s < 0 || !is_empty(m_sq[s])) continue;
                Move m;
                m.from  = (uint8_t)sq;
                m.to    = (uint8_t)s;
                m.promo = (sq_row(s) == promo_row) ? 1 : 0;
                list.add(m);
            }
        }
    }
}

void Board::generate_moves(MoveList& list) const {
    list.clear();

    // La prise est OBLIGATOIRE. On cherche donc d'abord les rafles ; s'il en
    // existe une seule, aucun coup simple n'est légal.
    gen_captures(list);
    if (list.count > 0) return;

    gen_quiet(list);
}

// -----------------------------------------------------------------------------
// Y a-t-il au moins une prise ? — SANS RIEN ALLOUER.
//
// La premiere version construisait une MoveList complete et testait son compteur.
// Une MoveList pese 4 104 OCTETS. Et cette fonction est appelee a CHAQUE NOEUD de
// la recherche (extension de rafle, et entree de quiescence). Sur un PC, avec 8 Mo
// de pile, on ne voit rien. Sur la console, la tache IA n'a que 8 Ko : a
// profondeur 10, la pile deborde, la console panique et redemarre sur le loader.
// C'est exactement le bug qu'a produit le bouton « indice ».
//
// Ici : on cherche la PREMIERE prise et on sort. Zero allocation, zero pile.
// -----------------------------------------------------------------------------
bool Board::has_capture() const {
    const VariantDef& v  = variant();
    const Color       us = m_side;

    for (int sq = 0; sq < v.nsq; ++sq) {
        const Piece p = m_sq[sq];
        if (is_empty(p) || color_of(p) != us) continue;

        const bool king = is_king(p);

        for (int d = 0; d < NDIR; ++d) {
            // Le pion anglais ne capture qu'en avant.
            if (!king && !v.men_capture_backward && !is_forward(d, us)) continue;

            int target;
            if (king && v.flying_king) {
                // Dame volante : on glisse sur les cases vides jusqu'a la premiere
                // piece rencontree.
                int t = NEXT[sq][d];
                while (t >= 0 && is_empty(m_sq[t])) t = NEXT[t][d];
                target = t;
            } else {
                target = NEXT[sq][d];
            }

            if (target < 0) continue;
            const Piece q = m_sq[target];
            if (is_empty(q) || color_of(q) == us) continue;

            const int land = NEXT[target][d];
            if (land >= 0 && is_empty(m_sq[land])) return true;
        }
    }
    return false;
}

// =============================================================================
//  Exécution
// =============================================================================
void Board::make_move(const Move& m, UndoInfo& u) {
    u.moved       = m_sq[m.from];
    u.cap_mask    = m.cap_mask;
    u.n_cap       = m.n_cap;
    u.quiet_count = m_quiet;
    u.key         = m_key;

    if (m_ply < MAX_HISTORY) m_history_keys[m_ply] = m_key;
    m_ply++;

    const Piece p = m_sq[m.from];
    remove_piece(m.from);

    // Les pions capturés ne sont retirés que MAINTENANT — pas pendant la rafle.
    // On parcourt les bits par ordre croissant, et unmake_move fera exactement
    // le même parcours : les pièces se remettent donc à leur place.
    int k = 0;
    uint64_t mask = m.cap_mask;
    while (mask) {
        const int s = __builtin_ctzll(mask);
        mask &= mask - 1;
        u.cap_piece[k++] = m_sq[s];
        remove_piece(s);
    }

    Piece np = p;
    if (m.promo) np = (color_of(p) == WHITE) ? W_KING : B_KING;
    add_piece(m.to, np);

    // Règle des 25 coups : seuls les coups de dame SANS prise sont « stériles ».
    // Un coup de pion ou une prise est irréversible et remet le compteur à zéro.
    if (m.n_cap > 0 || is_man(p)) m_quiet = 0;
    else                          m_quiet++;

    m_key ^= Z_SIDE;
    m_side = opposite(m_side);
}

void Board::unmake_move(const Move& m, const UndoInfo& u) {
    m_side = opposite(m_side);

    remove_piece(m.to);
    add_piece(m.from, u.moved);      // u.moved est la pièce AVANT promotion

    int k = 0;
    uint64_t mask = u.cap_mask;
    while (mask) {
        const int s = __builtin_ctzll(mask);
        mask &= mask - 1;
        add_piece(s, u.cap_piece[k++]);
    }

    m_quiet = u.quiet_count;
    m_key   = u.key;
    m_ply--;
}

void Board::make_null_move(UndoInfo& u) {
    u.moved       = EMPTY_SQ;
    u.cap_mask    = 0;
    u.n_cap       = 0;
    u.quiet_count = m_quiet;
    u.key         = m_key;

    if (m_ply < MAX_HISTORY) m_history_keys[m_ply] = m_key;
    m_ply++;

    m_key ^= Z_SIDE;
    m_side = opposite(m_side);
    m_quiet++;
}

void Board::unmake_null_move(const UndoInfo& u) {
    m_side  = opposite(m_side);
    m_quiet = u.quiet_count;
    m_key   = u.key;
    m_ply--;
}

// =============================================================================
//  État de la partie
// =============================================================================
bool Board::is_repetition(int count_needed) const {
    int reps  = 1;
    int limit = m_ply - (int)m_quiet;
    if (limit < 0) limit = 0;

    for (int i = m_ply - 2; i >= limit; i -= 2) {
        if (m_history_keys[i] == m_key)
            if (++reps >= count_needed) return true;
    }
    return false;
}

GameResult Board::game_result() {
    MoveList l;
    generate_moves(l);

    // Aux dames, on perd si l'on n'a PLUS DE COUP — que ce soit faute de pièces
    // ou parce qu'elles sont toutes bloquées. Il n'y a pas de « pat » nul :
    // être bloqué, c'est avoir perdu.
    if (l.count == 0) return RESULT_LOSS;

    if (m_quiet >= 50)     return RESULT_DRAW_25MOVES;   // 25 coups de chaque camp
    if (is_repetition(3))  return RESULT_DRAW_REPETITION;

    return RESULT_ONGOING;
}

// =============================================================================
//  Utilitaires
// =============================================================================
int Board::find_moves(int from, int to, Move* out, int max_out) {
    MoveList l;
    generate_moves(l);

    int n = 0;
    for (int i = 0; i < l.count && n < max_out; ++i)
        if (l[i].from == from && l[i].to == to)
            out[n++] = l[i];
    return n;
}

void Board::move_to_string(const Move& m, char* out, int out_size) {
    // Notation officielle : "32-28" pour un coup simple, "32x23" pour une prise.
    snprintf(out, out_size, "%d%c%d",
             sq_to_notation(m.from),
             m.is_capture() ? 'x' : '-',
             sq_to_notation(m.to));
}

} // namespace dames
