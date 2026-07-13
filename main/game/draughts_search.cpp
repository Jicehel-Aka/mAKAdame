/*
===============================================================================
  draughts_search.cpp — Recherche alpha-beta (mAKAdames)
===============================================================================
*/
#include "draughts_search.h"
#include "draughts_eval.h"
#include <string.h>
#include <stdlib.h>
#include <time.h>

namespace dames {

// =============================================================================
//  Niveaux
// =============================================================================
//
// Quatre leviers indépendants, comme pour AKA Chess :
//   profondeur / budget temps / bruit d'évaluation / gaffe volontaire.
//
// La gaffe reste le levier décisif pour rendre les premiers niveaux battables.
// Aux dames, elle est même PLUS honnête qu'aux échecs : comme la prise est
// obligatoire, un « coup au hasard » reste toujours un coup légal, souvent une
// rafle — le moteur ne fait pas n'importe quoi, il choisit simplement mal parmi
// des coups tous plausibles. C'est exactement l'erreur d'un débutant.
//
// Les profondeurs sont plus élevées qu'aux échecs : le facteur de branchement
// des dames est bien plus faible (rafle maximale obligatoire = souvent 1 seul
// coup légal), donc on descend plus loin pour le même temps.
//
static const DifficultySettings DIFFS[DIFF_COUNT] = {
    // nom          prof  temps  bruit  gaffe  quiescence
    { "Debutant",     2,   300,   140,   30,   false },
    { "Amateur",      4,   600,    50,   10,   true  },
    { "Confirme",     7,  1500,    15,    2,   true  },
    { "Maitre",      14,  4000,     0,    0,   true  },
};

// -----------------------------------------------------------------------------
// LA SEPARATION DES NIVEAUX NE DOIT PAS DEPENDRE DE LA VITESSE DE LA MACHINE.
//
// C'est la lecon la plus couteuse de ce projet. Premiere version : les niveaux
// hauts ne se distinguaient que par leur PROFONDEUR (11 et 14). Mesure en match
// direct : 8,0 / 16. EXACTEMENT 50 %. Les deux niveaux etaient rigoureusement de
// meme force.
//
// La raison : avec leurs budgets temps, ni l'un ni l'autre n'ATTEIGNAIT son
// plafond. Ils plafonnaient a 10 et 11 — coupes par le chronometre, pas par la
// profondeur. Les plafonds annonces etaient purement decoratifs.
//
// Et sur la console c'est pire : le S3 est ~30x plus lent qu'un x86, la
// profondeur 8 y coute plusieurs secondes. Tous les niveaux hauts s'y seraient
// ecrases sur la meme profondeur effective, et la moitie de l'echelle se serait
// effondree SUR LE VRAI MATERIEL — sans qu'aucun test sur PC ne le signale.
//
// D'ou le gradient ci-dessus : bruit 140 -> 50 -> 15 -> 0 et gaffe 30 % -> 10 %
// -> 2 % -> 0. Ces deux leviers ne coutent AUCUN calcul : ils produisent le meme
// ecart sur un PC et sur la console. La profondeur, elle, n'est plus qu'un
// plafond de securite.
// -----------------------------------------------------------------------------

const DifficultySettings& difficulty_settings(Difficulty d) {
    if (d >= DIFF_COUNT) d = DIFF_AMATEUR;
    return DIFFS[d];
}

// =============================================================================
//  Horloge et aléatoire
// =============================================================================
static uint32_t default_clock() {
    return (uint32_t)((uint64_t)clock() * 1000ULL / CLOCKS_PER_SEC);
}
static ClockFn g_clock = default_clock;
void search_set_clock(ClockFn fn) { g_clock = fn ? fn : default_clock; }

static float g_time_scale = 1.0f;
void search_set_time_scale(float s) { g_time_scale = (s > 0.0f) ? s : 1.0f; }

static uint32_t g_rng = 0x1234567u;
void search_seed(uint32_t s) { g_rng = s ? s : 1u; }

static inline uint32_t rnd_u32() {
    g_rng ^= g_rng << 13;  g_rng ^= g_rng >> 17;  g_rng ^= g_rng << 5;
    return g_rng;
}
static inline uint32_t rnd_below(uint32_t n) { return n ? (rnd_u32() % n) : 0; }
static inline int rnd_signed(int amp) {
    if (amp <= 0) return 0;
    return (int)rnd_below((uint32_t)(2 * amp + 1)) - amp;
}

// =============================================================================
//  Table de transposition
// =============================================================================
enum TTFlag : uint8_t { TT_NONE = 0, TT_EXACT, TT_LOWER, TT_UPPER };

struct TTEntry {
    uint32_t key32;
    int16_t  score;
    uint8_t  depth;
    uint8_t  flag;
    uint8_t  best_from;   // on ne stocke que (départ, arrivée) : ça suffit à
    uint8_t  best_to;     // retrouver le coup, et ça économise 8 octets par
    uint16_t pad;         // entrée par rapport au masque de capture complet.
};                        // 12 octets

static TTEntry* g_tt      = nullptr;
static uint32_t g_tt_mask = 0;
static uint32_t g_tt_cnt  = 0;

uint32_t search_tt_entry_size() { return (uint32_t)sizeof(TTEntry); }

void search_set_tt(void* mem, uint32_t entries) {
    if (!mem || entries == 0) { g_tt = nullptr; g_tt_mask = 0; g_tt_cnt = 0; return; }
    uint32_t n = 1;
    while ((n << 1) != 0 && (n << 1) <= entries) n <<= 1;   // puissance de 2 : l'index est un masque
    g_tt = (TTEntry*)mem;  g_tt_cnt = n;  g_tt_mask = n - 1;
    search_clear_tt();
}
void search_clear_tt() {
    if (g_tt) memset((void*)g_tt, 0, (size_t)g_tt_cnt * sizeof(TTEntry));
}

// Les scores de gain sont RELATIFS au ply : on les normalise à l'écriture et on
// les dé-normalise à la lecture, sinon le moteur annonce des gains fantômes.
static inline int16_t tt_store(int s, int ply) {
    if (s >  SCORE_WIN_MAX) return (int16_t)(s + ply);
    if (s < -SCORE_WIN_MAX) return (int16_t)(s - ply);
    return (int16_t)s;
}
static inline int tt_read(int16_t s, int ply) {
    if (s >  SCORE_WIN_MAX) return s - ply;
    if (s < -SCORE_WIN_MAX) return s + ply;
    return s;
}

// =============================================================================
//  Espace de travail — RIEN de volumineux sur la pile ni en SRAM
// =============================================================================
constexpr int MAX_PLY = 64;   // les dames vont plus profond que les échecs

struct PlyData {
    MoveList list;
    int16_t  order[MAX_MOVES];
};

struct RootMove {
    Move move;
    int  score;
};

struct Workspace {
    PlyData  ply[MAX_PLY];
    int16_t  history[MAX_NSQ][MAX_NSQ];
    Move     killers[MAX_PLY][2];
    MoveList root_list;
    RootMove roots[MAX_MOVES];
};

static Workspace* g_ws = nullptr;

uint32_t search_workspace_size()      { return (uint32_t)sizeof(Workspace); }
void     search_set_workspace(void* m){ g_ws = (Workspace*)m; }

struct Ctx {
    uint32_t nodes {0};
    uint32_t start_ms {0};
    uint32_t limit_ms {0};
    bool     stopped {false};
    volatile bool* ext_stop {nullptr};
    bool     quiescence {true};

    void reset() {
        nodes = 0; stopped = false;
        memset(g_ws->killers, 0, sizeof(g_ws->killers));
        memset(g_ws->history, 0, sizeof(g_ws->history));
    }
};
static Ctx g_ctx;

static inline bool time_up(Ctx& c) {
    if ((c.nodes & 2047u) != 0) return c.stopped;
    if (c.ext_stop && *c.ext_stop) { c.stopped = true; return true; }
    if (c.limit_ms && (g_clock() - c.start_ms) >= c.limit_ms) { c.stopped = true; return true; }
    return c.stopped;
}

// =============================================================================
//  Tri des coups
// =============================================================================
//
// Aux dames, le critère de tri numéro un est évident : le NOMBRE DE PIONS PRIS.
// Une rafle de 4 se teste avant une rafle de 1. (Et comme la rafle maximale est
// obligatoire, tous les coups d'une position de prise ont le même n_cap — le tri
// ne départage alors que par la promotion et l'historique.)
static int16_t score_move(const Move& m, const Move& tt_move, int ply) {
    if (m.from == tt_move.from && m.to == tt_move.to && !tt_move.is_null())
        return 30000;

    if (m.n_cap > 0) return (int16_t)(20000 + m.n_cap * 100 + (m.promo ? 50 : 0));
    if (m.promo)     return 19000;    // devenir dame vaut presque une rafle

    if (ply < MAX_PLY) {
        if (m == g_ws->killers[ply][0]) return 12000;
        if (m == g_ws->killers[ply][1]) return 11000;
    }
    return g_ws->history[m.from][m.to];
}

static inline void pick_best(MoveList& l, int16_t* ord, int start) {
    int best = start;
    for (int i = start + 1; i < l.count; ++i)
        if (ord[i] > ord[best]) best = i;
    if (best != start) {
        Move t = l[start]; l[start] = l[best]; l[best] = t;
        int16_t s = ord[start]; ord[start] = ord[best]; ord[best] = s;
    }
}

static inline void history_bonus(const Move& m, int depth) {
    int16_t& h = g_ws->history[m.from][m.to];
    int v = h + depth * depth;
    if (v > 8000) {                     // borné : sinon l'historique finit par
        for (int i = 0; i < MAX_NSQ; ++i)   // dépasser les captures dans le tri
            for (int j = 0; j < MAX_NSQ; ++j)
                g_ws->history[i][j] = (int16_t)(g_ws->history[i][j] / 2);
        v = 4000;
    }
    h = (int16_t)v;
}

// =============================================================================
//  Quiescence
// =============================================================================
//
// Aux dames, la notion de « position calme » est bien plus nette qu'aux échecs :
// une position est calme s'il N'Y A AUCUNE PRISE POSSIBLE. Et comme la prise est
// obligatoire, une position de prise n'a pas de « stand pat » : on ne peut pas
// choisir de ne pas prendre. La quiescence est donc simplement : « tant qu'il y
// a des rafles, on continue ».
//
static int quiescence(Board& b, int alpha, int beta, int ply, Ctx& c) {
    c.nodes++;
    if (time_up(c)) return 0;
    if (ply >= MAX_PLY - 1) return evaluate(b);

    if (!b.has_capture()) return evaluate(b);   // position calme : on évalue

    // Position de prise : la prise est OBLIGATOIRE, donc pas de stand pat. Tous
    // les coups générés sont des rafles maximales.
    PlyData& pd = g_ws->ply[ply];
    b.generate_moves(pd.list);
    if (pd.list.count == 0) return -SCORE_WIN + ply;   // bloqué = perdu

    for (int i = 0; i < pd.list.count; ++i)
        pd.order[i] = score_move(pd.list[i], NULL_MOVE, ply);

    int best = -SCORE_INFINITE;
    UndoInfo u;

    for (int i = 0; i < pd.list.count; ++i) {
        pick_best(pd.list, pd.order, i);
        const Move m = pd.list[i];

        b.make_move(m, u);
        const int s = -quiescence(b, -beta, -alpha, ply + 1, c);
        b.unmake_move(m, u);

        if (c.stopped) return 0;
        if (s > best) {
            best = s;
            if (s > alpha) alpha = s;
            if (s >= beta) break;
        }
    }
    return best;
}

// =============================================================================
//  Negamax
// =============================================================================
static int negamax(Board& b, int depth, int alpha, int beta, int ply, Ctx& c) {
    c.nodes++;
    if (time_up(c)) return 0;

    if (ply > 0) {
        if (b.is_repetition(2) || b.quiet_count() >= 50) return SCORE_DRAW;
    }
    if (ply >= MAX_PLY - 1) return evaluate(b);

    // Extension de rafle. Une position de prise est FORCÉE (souvent un seul coup
    // légal) : la creuser d'un ply de plus ne coûte quasiment rien, et s'arrêter
    // au milieu d'une séquence de prises donnerait une évaluation absurde — on
    // compterait les pions pris sans voir la reprise.
    const bool forced = b.has_capture();
    if (forced) depth++;

    if (depth <= 0)
        return c.quiescence ? quiescence(b, alpha, beta, ply, c) : evaluate(b);

    // --- Table de transposition ---------------------------------------------
    Move tt_move = NULL_MOVE;
    const uint64_t key = b.key();
    if (g_tt) {
        TTEntry& e = g_tt[(uint32_t)key & g_tt_mask];
        if (e.flag != TT_NONE && e.key32 == (uint32_t)(key >> 32)) {
            tt_move.from = e.best_from;
            tt_move.to   = e.best_to;
            if (ply > 0 && e.depth >= depth) {
                const int s = tt_read(e.score, ply);
                if (e.flag == TT_EXACT) return s;
                if (e.flag == TT_LOWER && s >= beta)  return s;
                if (e.flag == TT_UPPER && s <= alpha) return s;
            }
        }
    }

    // PAS DE NULL-MOVE PRUNING. Aux dames, le zugzwang est la norme : être obligé
    // de jouer est très souvent un désavantage. Le raisonnement « je passe mon
    // tour, et si l'adversaire ne me dépasse pas c'est que je suis très bien »
    // est donc tout simplement faux ici, et le moteur hallucinerait des positions
    // gagnantes. C'est la principale différence avec la recherche d'échecs.

    PlyData& pd = g_ws->ply[ply];
    b.generate_moves(pd.list);

    // Aucun coup : le camp au trait a PERDU (bloqué ou plus de pièces). Aux dames
    // il n'y a pas de pat nul.
    if (pd.list.count == 0) return -SCORE_WIN + ply;

    for (int i = 0; i < pd.list.count; ++i)
        pd.order[i] = score_move(pd.list[i], tt_move, ply);

    Move    best_move = NULL_MOVE;
    int     best      = -SCORE_INFINITE;
    uint8_t flag      = TT_UPPER;
    UndoInfo u;

    for (int i = 0; i < pd.list.count; ++i) {
        pick_best(pd.list, pd.order, i);
        const Move m = pd.list[i];

        b.make_move(m, u);

        int s;
        if (i == 0) {
            s = -negamax(b, depth - 1, -beta, -alpha, ply + 1, c);
        } else {
            // Late Move Reduction. Jamais sur une position forcée : il n'y a
            // souvent qu'un coup, le réduire n'économise rien et fausse tout.
            int red = 0;
            if (depth >= 3 && i > 3 && !forced && m.n_cap == 0 && !m.promo) {
                red = 1;
                if (i > 8 && depth >= 5) red = 2;
            }
            s = -negamax(b, depth - 1 - red, -alpha - 1, -alpha, ply + 1, c);
            if (s > alpha && (red > 0 || s < beta))
                s = -negamax(b, depth - 1, -beta, -alpha, ply + 1, c);
        }

        b.unmake_move(m, u);
        if (c.stopped) return 0;

        if (s > best) {
            best      = s;
            best_move = m;
            if (s > alpha) {
                alpha = s;
                flag  = TT_EXACT;
                if (s >= beta) {
                    if (m.n_cap == 0 && ply < MAX_PLY) {
                        if (!(g_ws->killers[ply][0] == m)) {
                            g_ws->killers[ply][1] = g_ws->killers[ply][0];
                            g_ws->killers[ply][0] = m;
                        }
                        history_bonus(m, depth);
                    }
                    flag = TT_LOWER;
                    break;
                }
            }
        }
    }

    if (g_tt && !c.stopped) {
        TTEntry& e = g_tt[(uint32_t)key & g_tt_mask];
        if (e.flag == TT_NONE || e.depth <= depth || e.key32 != (uint32_t)(key >> 32)) {
            e.key32     = (uint32_t)(key >> 32);
            e.score     = tt_store(best, ply);
            e.depth     = (uint8_t)(depth > 255 ? 255 : depth);
            e.flag      = flag;
            e.best_from = best_move.from;
            e.best_to   = best_move.to;
        }
    }
    return best;
}

// =============================================================================
//  Racine
// =============================================================================
static SearchResult search_root(Board& b, int max_depth, uint32_t time_ms,
                                bool quiesce, int noise, int blunder_pct,
                                volatile bool* stop) {
    SearchResult res;

    if (!g_ws) g_ws = (Workspace*)malloc(sizeof(Workspace));
    if (!g_ws) {
        // Plus de mémoire : on joue un coup légal au hasard plutôt que de
        // planter. Sur une console, un crash c'est un redémarrage en boucle.
        MoveList l; b.generate_moves(l);
        if (l.count) res.best = l[rnd_below((uint32_t)l.count)];
        return res;
    }

    g_ctx.reset();
    g_ctx.start_ms   = g_clock();
    g_ctx.limit_ms   = time_ms;
    g_ctx.ext_stop   = stop;
    g_ctx.quiescence = quiesce;

    MoveList& legal = g_ws->root_list;
    b.generate_moves(legal);

    if (legal.count == 0) { res.score = -SCORE_WIN; return res; }

    // Un seul coup légal — TRÈS fréquent aux dames, où la rafle maximale ne
    // laisse souvent aucun choix. Inutile de réfléchir.
    if (legal.count == 1) { res.best = legal[0]; res.depth = 1; return res; }

    if (blunder_pct > 0 && (int)rnd_below(100) < blunder_pct) {
        res.best    = legal[rnd_below((uint32_t)legal.count)];
        res.depth   = 0;
        res.time_ms = g_clock() - g_ctx.start_ms;
        return res;
    }

    // Scores racine EXACTS dès qu'il y a du bruit (cf. l'en-tête : c'est LE bug
    // qui rendait les niveaux intermédiaires d'AKA Chess plus faibles que le
    // niveau débutant).
    const bool exact_root = (noise > 0);

    RootMove* roots = g_ws->roots;
    for (int i = 0; i < legal.count; ++i) { roots[i].move = legal[i]; roots[i].score = -SCORE_INFINITE; }

    Move best_so_far = legal[0];
    int  best_score  = 0;
    int  done        = 0;
    UndoInfo u;

    for (int depth = 1; depth <= max_depth; ++depth) {
        int  alpha = -SCORE_INFINITE;
        int  lbest = -SCORE_INFINITE;
        Move lmove = roots[0].move;
        bool complete = true;

        for (int i = 0; i < legal.count; ++i) {
            b.make_move(roots[i].move, u);
            const int wa = exact_root ? -SCORE_INFINITE : alpha;
            const int s  = -negamax(b, depth - 1, -SCORE_INFINITE, -wa, 1, g_ctx);
            b.unmake_move(roots[i].move, u);

            if (g_ctx.stopped) { complete = false; break; }

            roots[i].score = s;
            if (s > lbest) { lbest = s; lmove = roots[i].move; if (s > alpha) alpha = s; }
        }
        if (!complete) break;

        best_so_far = lmove;
        best_score  = lbest;
        done        = depth;

        for (int i = 1; i < legal.count; ++i) {          // tri décroissant
            RootMove t = roots[i];
            int j = i - 1;
            while (j >= 0 && roots[j].score < t.score) { roots[j + 1] = roots[j]; j--; }
            roots[j + 1] = t;
        }

        if (is_win_score(best_score)) break;
        if (time_ms && (g_clock() - g_ctx.start_ms) * 2 >= time_ms) break;
    }

    if (noise > 0 && done > 0) {
        int  bn = -SCORE_INFINITE;
        Move pick = best_so_far;
        for (int i = 0; i < legal.count; ++i) {
            if (roots[i].score == -SCORE_INFINITE) continue;
            const int n = roots[i].score + rnd_signed(noise);
            if (n > bn) { bn = n; pick = roots[i].move; }
        }
        best_so_far = pick;
    }

    res.best    = best_so_far;
    res.score   = best_score;
    res.depth   = done;
    res.nodes   = g_ctx.nodes;
    res.time_ms = g_clock() - g_ctx.start_ms;
    res.is_win  = is_win_score(best_score);
    res.win_in  = res.is_win ? win_in_moves(best_score) : 0;
    return res;
}

SearchResult search_best_move(Board& b, Difficulty d, volatile bool* stop) {
    const DifficultySettings& s = difficulty_settings(d);
    uint32_t t = (uint32_t)(s.time_ms * g_time_scale);
    if (t < 20) t = 20;
    return search_root(b, s.max_depth, t, s.use_quiescence,
                       s.eval_noise, s.blunder_pct, stop);
}

SearchResult search_analyze(Board& b, int depth, uint32_t time_ms, volatile bool* stop) {
    return search_root(b, depth, time_ms, true, 0, 0, stop);
}

} // namespace dames
