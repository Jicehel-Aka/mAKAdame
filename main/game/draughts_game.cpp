/*
===============================================================================
  draughts_game.cpp — Le jeu (mAKAdames)
===============================================================================
*/
#include "draughts_game.h"
#include "draughts_board.h"
#include "draughts_search.h"
#include "draughts_eval.h"
#include "draughts3d.h"
#include "ai.h"
#include "save.h"
#include "i18n.h"
#include "../tasks/task_system.h"

#include "../core/graphics.h"
#include "../core/input.h"
#include "../core/audio.h"
#include "../assets/gfx/draughts_pieces.h"

#include <stdio.h>
#include <string.h>

extern "C" const uint8_t title_bin_start[] asm("_binary_title_bin_start");

namespace game {

// ATTENTION : `dames::Color` (blanc/noir) et `core::Color` (l'enum graphique
// herite d'AKArt) portent le meme nom. Le double `using namespace` les rend
// ambigus : on qualifie donc systematiquement `dames::Color`.
using namespace dames;
using namespace core;

// =============================================================================
//  Mise en page (320 x 240)
// =============================================================================
constexpr int SCR_W = 320, SCR_H = 240;
constexpr int TOP_H = 18;
constexpr int BOT_H = 14;
constexpr int MID_Y = TOP_H;
constexpr int MID_H = SCR_H - TOP_H - BOT_H;    // 208

// La case fait 20 px dans les deux variantes (le sprite en fait 18). Le damier
// mesure donc 200 px en 10x10 et 160 px en 8x8 : on le RECENTRE dans la zone
// disponible plutot que d'agrandir les cases, ce qui obligerait a regenerer des
// sprites a deux tailles.
constexpr int CELL      = 20;
constexpr int BOARD_Y   = MID_Y + 4;
constexpr int BOARD_AREA= 204;                  // largeur reservee au damier

static inline int board_w()  { return CELL * variant().size; }
static inline int board_x()  { return 6 + (BOARD_AREA - board_w()) / 2; }

constexpr int PANEL_X = 6 + BOARD_AREA + 4;     // 214
constexpr int PANEL_W = SCR_W - PANEL_X - 2;

// =============================================================================
//  Palette
// =============================================================================
static uint16_t C_BG, C_BAR, C_TEXT, C_DIM, C_ACCENT;
static uint16_t C_LIGHT, C_DARK, C_SEL, C_TARGET, C_CURSOR, C_LAST, C_PATH;
static uint16_t C_BAR_W, C_BAR_B, C_MENU_BG, C_MENU_SEL;

static void build_palette() {
    C_BG       = graphics_make_color( 30,  22,  20);
    C_BAR      = graphics_make_color( 58,  38,  30);
    C_TEXT     = graphics_make_color(240, 232, 220);
    C_DIM      = graphics_make_color(160, 140, 126);
    C_ACCENT   = graphics_make_color(240, 176,  64);   // l'or du titre

    C_LIGHT    = graphics_make_color(228, 202, 168);
    // Case sombre ECLAIRCIE. A (120,80,56), un pion noir (66,62,70) s'y noyait :
    // 55 unites de luminance d'ecart, c'est invisible sur une petite dalle. A
    // (166,122,86), l'ecart passe a ~100 et le pion se detache franchement.
    C_DARK     = graphics_make_color(166, 122,  86);
    C_SEL      = graphics_make_color( 96, 196, 108);
    C_TARGET   = graphics_make_color( 96, 158, 214);
    C_CURSOR   = graphics_make_color(244, 214,  92);
    C_LAST     = graphics_make_color(150, 110,  70);
    C_PATH     = graphics_make_color(220, 130,  60);

    C_BAR_W    = graphics_make_color(238, 232, 216);
    C_BAR_B    = graphics_make_color( 58,  52,  56);
    C_MENU_BG  = graphics_make_color( 42,  28,  24);
    C_MENU_SEL = graphics_make_color( 92,  60,  44);
}

// =============================================================================
//  État
// =============================================================================
enum class State : uint8_t {
    Title, MainMenu, LevelSelect, Playing, InGameMenu, Options, GameOver, ConfirmQuit
};

static State        s_state = State::Title;

static Board        s_board;
static Board        s_start;
static Move         s_moves[save::MAX_SAVED_MOVES];
static int          s_move_count = 0;

// REFAIRE. Annuler ne DETRUIT pas les coups : ils restent dans s_moves. On garde
// simplement la trace du plus loin qu'on soit alle, et « refaire » ravance dedans.
// Jouer un coup NEUF apres une annulation coupe la branche (s_max_moves revient a
// s_move_count) : on ne peut plus refaire un futur qui n'existe plus.
static int          s_max_moves  = 0;
static save::Config s_cfg;

static int   s_cursor   = 30;       // case 31 (premier pion blanc jouable)
static int   s_selected = -1;
static bool  s_targets[MAX_NSQ] = {};
static bool  s_pathmark[MAX_NSQ] = {};
static Move  s_last  = NULL_MOVE;
static Move  s_hint  = NULL_MOVE;
static uint32_t s_hint_until = 0;

// --- Saisie d'une rafle, étape par étape -------------------------------------
// Une rafle peut être ambiguë : mêmes cases de départ et d'arrivée, pions
// capturés différents. On fait donc désigner CHAQUE étape, exactement comme sur
// un vrai damier.
static Board::CapturePath s_paths[64];
static int     s_npaths    = 0;
static uint8_t s_prefix[24];
static int     s_prefix_len = 0;

static char     s_msg[44] = "";
static uint32_t s_msg_until = 0;
static int      s_menu = 0;
static int      s_eval = 0;
static bool     s_exit = false;
static bool     s_thinking = false;
static uint32_t s_now = 0;
static GameResult s_result = RESULT_ONGOING;

// Nom du niveau dans la langue courante. Le moteur, lui, garde ses noms internes
// (utiles aux tests et aux traces) et ignore tout de la langue.
static const char* level_name(Difficulty d) {
    static const i18n::StrId IDS[DIFF_COUNT] = {
        i18n::STR_LVL_1, i18n::STR_LVL_2, i18n::STR_LVL_3, i18n::STR_LVL_4
    };
    return i18n::T(IDS[(d < DIFF_COUNT) ? d : 0]);
}

static void say(const char* m, uint32_t now, uint32_t dur = 2200) {
    snprintf(s_msg, sizeof(s_msg), "%s", m);
    s_msg_until = now + dur;
}

static inline bool human_turn() {
    const dames::Color human = s_cfg.player_white ? WHITE : BLACK;
    return s_board.side_to_move() == human;
}
static inline bool flipped() { return !s_cfg.player_white; }

// Case (0..49) -> position à l'écran. Le damier est retourné quand le joueur a
// les noirs : on joue toujours face à soi.
static void sq_to_screen(int sq, int& px, int& py) {
    const int N = variant().size - 1;
    int r = sq_row(sq), c = sq_col(sq);
    if (flipped()) { r = N - r; c = N - c; }
    px = board_x() + c * CELL;
    py = BOARD_Y   + r * CELL;
}
static int screen_to_sq(int col, int row) {
    const int N = variant().size - 1;
    if (flipped()) { row = N - row; col = N - col; }
    if (!rc_playable(row, col)) return -1;
    return rc_to_sq(row, col);
}
static void sq_to_grid(int sq, int& col, int& row) {
    const int N = variant().size - 1;
    row = sq_row(sq); col = sq_col(sq);
    if (flipped()) { row = N - row; col = N - col; }
}

// =============================================================================
//  Saisie
// =============================================================================
static void clear_selection() {
    s_selected   = -1;
    s_npaths     = 0;
    s_prefix_len = 0;
    memset(s_targets,  0, sizeof(s_targets));
    memset(s_pathmark, 0, sizeof(s_pathmark));
}

// Met à jour les cases proposées, en fonction de ce qui a déjà été désigné.
static void refresh_targets() {
    memset(s_targets,  0, sizeof(s_targets));
    memset(s_pathmark, 0, sizeof(s_pathmark));
    if (s_selected < 0) return;

    for (int i = 0; i < s_prefix_len; ++i) s_pathmark[s_prefix[i]] = true;

    if (s_npaths > 0) {
        // Rafle en cours : on ne propose que les étapes SUIVANTES compatibles
        // avec ce qui a déjà été désigné.
        for (int i = 0; i < s_npaths; ++i) {
            const Board::CapturePath& p = s_paths[i];
            if (p.n_steps <= s_prefix_len) continue;

            bool ok = true;
            for (int k = 0; k < s_prefix_len; ++k)
                if (p.steps[k] != s_prefix[k]) { ok = false; break; }
            if (ok) s_targets[p.steps[s_prefix_len]] = true;
        }
    } else if (s_cfg.show_hints) {
        // Coup simple : toutes les arrivées légales depuis cette case.
        // L'option « aide aux coups » ne masque QUE celles-ci. Les étapes d'une
        // rafle, elles, restent toujours affichées : sans elles, la saisie pas à
        // pas serait impraticable — on ne devine pas où poser une dame volante
        // au milieu d'une rafle de cinq pions.
        MoveList l;
        s_board.generate_moves(l);
        for (int i = 0; i < l.count; ++i)
            if (l[i].from == s_selected) s_targets[l[i].to] = true;
    }
}

static void update_eval() { s_eval = evaluate_white(s_board); }

static void check_game_over(uint32_t now) {
    s_result = s_board.game_result();
    if (s_result == RESULT_ONGOING) return;

    s_state = State::GameOver;
    if (s_result == RESULT_LOSS) {
        // Aux dames, le camp au trait qui n'a plus AUCUN coup a perdu. Il n'y a
        // pas de pat nul : être bloqué, c'est avoir perdu.
        const bool human_lost = human_turn();
        sfx_gameover();
        audio_play_tune(human_lost ? Tune::Defeat : Tune::Victory);
        say(i18n::T(human_lost ? i18n::STR_BLOCKED : i18n::STR_WON), now, 6000);
    } else {
        sfx_draw();
        audio_play_tune(Tune::None);
        say(i18n::T(i18n::STR_DRAW), now, 6000);
    }
    save::game_delete();
}

static void apply_move(const Move& m, uint32_t now) {
    UndoInfo u;
    s_board.make_move(m, u);

    if (s_move_count < save::MAX_SAVED_MOVES) s_moves[s_move_count++] = m;
    s_max_moves = s_move_count;      // coup neuf : la branche « refaire » est coupee
    s_last = m;
    s_hint = NULL_MOVE;
    clear_selection();

    // Le son doit dire ce qui s'est passé sans regarder l'écran : une rafle de 4
    // ne sonne pas comme un déplacement.
    if      (m.n_cap >= 3) sfx_multi_capture();
    else if (m.n_cap > 0)  sfx_capture();
    else                   sfx_move();
    if (m.promo) sfx_promote();

    update_eval();

    if (m.n_cap >= 2) {
        char b[52];
        snprintf(b, sizeof b, "%s %d !", i18n::T(i18n::STR_MSG_MULTI), m.n_cap);
        say(b, now, 1600);
    }
    check_game_over(now);
}

static void replay_to(int count) {
    // On rejoue depuis le debut plutot que de depiler des UndoInfo : plus simple,
    // plus sur, et ca reconstruit au passage l'historique Zobrist (donc la
    // detection de repetition), qu'un depilage naif casserait.
    s_board = s_start;
    UndoInfo u;
    for (int i = 0; i < count; ++i) s_board.make_move(s_moves[i], u);

    s_move_count = count;
    s_last   = (count > 0) ? s_moves[count - 1] : NULL_MOVE;
    s_hint   = NULL_MOVE;
    s_result = RESULT_ONGOING;
    clear_selection();
    update_eval();
}

static bool redo_one() {
    if (s_move_count >= s_max_moves) return false;
    replay_to(s_move_count + 1);
    return true;
}

static void undo_one() {
    if (s_move_count == 0) return;
    s_move_count--;

    // On rejoue depuis le début plutôt que de dépiler des UndoInfo : c'est plus
    // simple, plus sûr, et ça reconstruit au passage l'historique Zobrist (donc
    // la détection de répétition), qu'un dépilage naïf casserait.
    replay_to(s_move_count);
}

static void new_game() {
    s_board.set_startpos();
    s_start      = s_board;
    s_move_count = 0;
    s_max_moves  = 0;
    s_last       = NULL_MOVE;
    s_hint       = NULL_MOVE;
    s_result     = RESULT_ONGOING;
    s_cursor     = s_cfg.player_white ? 30 : 19;
    clear_selection();
    update_eval();
    search_clear_tt();
}

// Le joueur valide la case sous le curseur.
static void on_confirm(uint32_t now) {
    const int sq = s_cursor;
    if (sq < 0) { sfx_illegal(); return; }

    const Piece pc = s_board.piece_at(sq);

    // --- Rien de sélectionné : on choisit une pièce --------------------------
    if (s_selected < 0) {
        if (is_empty(pc) || color_of(pc) != s_board.side_to_move()) {
            sfx_illegal();
            return;
        }

        // La prise est OBLIGATOIRE, et la rafle MAXIMALE : cette pièce n'est
        // peut-être tout simplement pas jouable, même si elle a des cases libres
        // devant elle.
        s_npaths = s_board.generate_capture_paths(sq, s_paths, 64);

        if (s_npaths == 0) {
            MoveList l;
            s_board.generate_moves(l);
            bool playable = false;
            for (int i = 0; i < l.count; ++i)
                if (l[i].from == sq) { playable = true; break; }

            if (!playable) {
                sfx_illegal();
                    say(i18n::T(s_board.has_capture() ? i18n::STR_MSG_CAP_ELSE
                                                  : i18n::STR_MSG_CANT_PLAY), now, 1800);
                return;
            }
        }

        s_selected   = sq;
        s_prefix_len = 0;
        refresh_targets();
        sfx_select();
        return;
    }

    // --- Annulation par re-clic sur la pièce ---------------------------------
    if (sq == s_selected && s_prefix_len == 0) {
        clear_selection();
        sfx_cancel();
        return;
    }

    // --- Coup simple joué alors que l'aide est désactivée ---------------------
    // Sans l'aide, s_targets est vide : on ne peut pas s'en servir pour valider.
    // On interroge donc directement le générateur.
    if (s_npaths == 0 && !s_cfg.show_hints) {
        Move cand[4];
        if (s_board.find_moves(s_selected, sq, cand, 4) >= 1) {
            apply_move(cand[0], now);
            return;
        }
    }

    // --- La case désignée est-elle une étape valide ? -------------------------
    if (!s_targets[sq]) {
        // Changement de sélection sur une autre de ses pièces (uniquement si
        // aucune rafle n'est déjà entamée : au milieu d'une rafle, on ne change
        // pas d'avis).
        if (s_prefix_len == 0 && !is_empty(pc) && color_of(pc) == s_board.side_to_move()) {
            clear_selection();
            s_cursor = sq;
            on_confirm(now);
            return;
        }
        sfx_illegal();
        return;
    }

    // --- Coup simple ---------------------------------------------------------
    if (s_npaths == 0) {
        Move cand[4];
        const int n = s_board.find_moves(s_selected, sq, cand, 4);
        if (n >= 1) apply_move(cand[0], now);
        else        sfx_illegal();
        return;
    }

    // --- Étape d'une rafle ---------------------------------------------------
    if (s_prefix_len < 24) s_prefix[s_prefix_len++] = (uint8_t)sq;

    // Y a-t-il une rafle COMPLÈTE qui correspond exactement à ce chemin ?
    int done = -1;
    bool more = false;
    for (int i = 0; i < s_npaths; ++i) {
        const Board::CapturePath& p = s_paths[i];
        if (p.n_steps < s_prefix_len) continue;

        bool ok = true;
        for (int k = 0; k < s_prefix_len; ++k)
            if (p.steps[k] != s_prefix[k]) { ok = false; break; }
        if (!ok) continue;

        if (p.n_steps == s_prefix_len) done = i;
        else                           more = true;
    }

    // Si la rafle peut continuer, elle DOIT continuer (rafle maximale) : on ne
    // valide donc que si plus aucune suite n'existe.
    if (done >= 0 && !more) {
        apply_move(s_paths[done].move, now);
        return;
    }

    sfx_select();          // étape acceptée, la rafle continue
    refresh_targets();
}

// =============================================================================
//  Rendu
// =============================================================================
static void draw_top_bar() {
    graphics_fill_rect_raw(0, 0, SCR_W, TOP_H, C_BAR);

    char b[48];

    // Les noms de niveaux viennent d'i18n, pas de la table du moteur : la
    // recherche n'a pas a connaitre la langue du joueur.
    graphics_draw_text_raw(4, 5, level_name((Difficulty)s_cfg.difficulty), C_TEXT);

    snprintf(b, sizeof b, "%s: %s", i18n::T(i18n::STR_TURN),
             i18n::T(s_board.side_to_move() == WHITE ? i18n::STR_WHITE : i18n::STR_BLACK));
    graphics_draw_text_raw(120, 5, b, C_TEXT);

    if (s_thinking) {
        const int n = (int)((s_now / 300) % 4);
        char dots[5] = "    ";
        for (int i = 0; i < n; ++i) dots[i] = '.';
        snprintf(b, sizeof b, "%s%s", i18n::T(i18n::STR_THINKING), dots);
        graphics_draw_text_raw(SCR_W - graphics_text_width(b) - 4, 5, b, C_ACCENT);
    } else {
        graphics_draw_text_raw(SCR_W - 24, 5, s_cfg.view_3d ? "3D" : "2D", C_DIM);
    }
}

static void draw_bottom_bar(uint32_t now, bool in_menu) {
    graphics_fill_rect_raw(0, SCR_H - BOT_H, SCR_W, BOT_H, C_BAR);

    // DANS UN MENU, les boutons ne font PAS la meme chose. Afficher l'aide du jeu
    // pendant qu'on navigue dans les options est trompeur — c'etait le bug
    // signale : on lisait « D: retour » et on appuyait sur D, en vain.
    if (in_menu) {
        graphics_draw_text_center_raw(SCR_H - BOT_H + 3, i18n::T(i18n::STR_HELP_MENU), C_DIM);
        return;
    }

    if (now < s_msg_until && s_msg[0]) {
        graphics_draw_text_center_raw(SCR_H - BOT_H + 3, s_msg, C_ACCENT);
    } else if (s_board.has_capture() && human_turn()) {
        // Signal permanent : c'est LA regle qui surprend les debutants. Et le
        // message n'est pas le meme selon la variante — la rafle n'est maximale
        // qu'aux internationales.
        graphics_draw_text_center_raw(
            SCR_H - BOT_H + 3,
            i18n::T(variant().max_capture ? i18n::STR_MUST_CAPTURE_MAX
                                          : i18n::STR_MUST_CAPTURE),
            C_ACCENT);
    } else {
        // La barre fait 40 caracteres MAXIMUM (320 px / 8 px). La liste complete des
        // commandes en fait 47 : elle ne rentre pas, quelle que soit la langue. On
        // ALTERNE deux moities toutes les 4 s plutot que de tronquer.
        const bool second = ((now / 4000) & 1) != 0;
        graphics_draw_text_center_raw(
            SCR_H - BOT_H + 3,
            i18n::T(second ? i18n::STR_HELP_2 : i18n::STR_HELP_1), C_DIM);
    }
}

static void draw_eval_bar(int x, int y, int h) {
    constexpr int W = 8;
    graphics_fill_rect_raw(x, y, W, h, C_BAR_B);

    int cp = s_eval;
    if (cp >  900) cp =  900;      // au-dela, l'issue est de toute facon scellee
    if (cp < -900) cp = -900;

    const int wh = (h * (cp + 900)) / 1800;
    graphics_fill_rect_raw(x, y + h - wh, W, wh, C_BAR_W);
    graphics_draw_rect_raw(x, y, W, h, C_DIM);
    graphics_draw_line_raw(x, y + h / 2, x + W - 1, y + h / 2, C_ACCENT);
}

static void draw_panel() {
    graphics_fill_rect_raw(PANEL_X - 2, MID_Y, PANEL_W + 4, MID_H, C_BG);
    draw_eval_bar(PANEL_X, MID_Y + 4, MID_H - 8);

    const int tx = PANEL_X + 13;
    int ty = MID_Y + 6;
    char b[24];

    graphics_draw_text_raw(tx, ty, i18n::T(i18n::STR_EVAL), C_DIM); ty += 11;
    snprintf(b, sizeof b, "%+.1f", s_eval / 100.0f);
    graphics_draw_text_raw(tx, ty, b, C_TEXT); ty += 18;

    graphics_draw_text_raw(tx, ty, i18n::T(i18n::STR_WHITES), C_DIM); ty += 11;
    snprintf(b, sizeof b, "%d+%dD", s_board.count(WHITE, false), s_board.count(WHITE, true));
    graphics_draw_text_raw(tx, ty, b, C_TEXT); ty += 18;

    graphics_draw_text_raw(tx, ty, i18n::T(i18n::STR_BLACKS), C_DIM); ty += 11;
    snprintf(b, sizeof b, "%d+%dD", s_board.count(BLACK, false), s_board.count(BLACK, true));
    graphics_draw_text_raw(tx, ty, b, C_TEXT); ty += 18;

    if (!s_last.is_null()) {
        graphics_draw_text_raw(tx, ty, i18n::T(i18n::STR_LAST), C_DIM); ty += 11;
        char s[32];
        Board::move_to_string(s_last, s, sizeof s);
        graphics_draw_text_raw(tx, ty, s, C_TEXT);
    }
}

static void draw_board_2d(uint32_t now) {
    const int SZ = variant().size;
    for (int r = 0; r < SZ; ++r) {
        for (int c = 0; c < SZ; ++c) {
            const int px = board_x() + c * CELL;
            const int py = BOARD_Y   + r * CELL;

            const int sq = screen_to_sq(c, r);
            if (sq < 0) {                     // case claire : jamais jouable
                graphics_fill_rect_raw(px, py, CELL, CELL, C_LIGHT);
                continue;
            }

            uint16_t col = C_DARK;
            if (!s_last.is_null() && (s_last.from == sq || s_last.to == sq)) col = C_LAST;
            if (s_pathmark[sq])   col = C_PATH;
            if (s_targets[sq])    col = C_TARGET;
            if (sq == s_selected) col = C_SEL;
            graphics_fill_rect_raw(px, py, CELL, CELL, col);

            const Piece p = s_board.piece_at(sq);
            if (!is_empty(p)) {
                const uint16_t* spr = PIECE_SPRITES[color_of(p)][is_king(p) ? 1 : 0];
                graphics_draw_bitmap565(px + 1, py + 1,
                                        PIECE_SPRITE_SIZE, PIECE_SPRITE_SIZE, spr);
            }

            // Curseur et selection dessines APRES le pion. Avant, le sprite (18 px
            // dans une case de 20) recouvrait le cadre interieur : on ne voyait plus
            // quel pion etait selectionne des qu'il y avait un pion dessus — ce qui
            // est le cas general.
            if (sq == s_selected) {
                graphics_draw_rect_raw(px,     py,     CELL,     CELL,     C_SEL);
                graphics_draw_rect_raw(px + 1, py + 1, CELL - 2, CELL - 2, C_SEL);
            }
            if (sq == s_cursor) {
                graphics_draw_rect_raw(px,     py,     CELL,     CELL,     C_CURSOR);
                graphics_draw_rect_raw(px + 1, py + 1, CELL - 2, CELL - 2, C_CURSOR);
            }
        }
    }

    if (!s_hint.is_null() && now < s_hint_until) {
        for (int k = 0; k < 2; ++k) {
            const int sq = k ? s_hint.to : s_hint.from;
            int px, py; sq_to_screen(sq, px, py);
            graphics_draw_rect_raw(px, py, CELL, CELL, C_ACCENT);
        }
    }
}

static void fill_tri_bridge(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t c) {
    graphics_fill_triangle_raw(x0, y0, x1, y1, x2, y2, c);
}

static void draw_board_3d() {
    graphics_fill_rect_raw(0, MID_Y, SCR_W, MID_H, C_BG);

    uint8_t pieces[MAX_NSQ];
    memset(pieces, 0, sizeof(pieces));
    for (int i = 0; i < nsq(); ++i) pieces[i] = s_board.piece_at(i);

    dames3d::draw_board(pieces, s_selected, s_cursor, s_targets, s_pathmark, flipped());
    draw_eval_bar(SCR_W - 10, MID_Y + 4, MID_H - 8);
}

// =============================================================================
//  Menus
// =============================================================================
struct MenuDef { const char* title; const char* items[8]; int count; };

static void draw_menu(const MenuDef& m, int sel) {
    // LARGEUR CALCULEE, pas fixee. Une largeur en dur (210 px = 26 caracteres)
    // suffisait au francais et debordait des qu'une chaine s'allongeait :
    // « Variante   Internationales » fait 26 caracteres, « Sprache   Français »
    // en fait d'autres... et une traduction allemande deborde toujours. On mesure
    // le contenu, et la boite s'adapte.
    int wmax = graphics_text_width(m.title);
    for (int i = 0; i < m.count; ++i) {
        const int w = graphics_text_width(m.items[i]);
        if (w > wmax) wmax = w;
    }

    int w = wmax + 34;                       // marges gauche + droite
    if (w > SCR_W - 12) w = SCR_W - 12;      // jamais plus large que l'ecran
    if (w < 170)        w = 170;

    const int h = 30 + m.count * 18;
    const int x = (SCR_W - w) / 2;
    const int y = (SCR_H - h) / 2;

    graphics_fill_rect_raw(x, y, w, h, C_MENU_BG);
    graphics_draw_rect_raw(x, y, w, h, C_ACCENT);
    graphics_draw_text_center_raw(y + 7, m.title, C_ACCENT);

    for (int i = 0; i < m.count; ++i) {
        const int iy = y + 26 + i * 18;
        if (i == sel) graphics_fill_rect_raw(x + 5, iy - 3, w - 10, 16, C_MENU_SEL);
        graphics_draw_text_raw(x + 13, iy, m.items[i], (i == sel) ? C_TEXT : C_DIM);
    }
}

static bool menu_nav(int& idx, int n) {
    if (input_repeat(Button::Up))   { idx = (idx + n - 1) % n; sfx_cursor(); }
    if (input_repeat(Button::Down)) { idx = (idx + 1) % n;     sfx_cursor(); }
    if (input_was_pressed(Button::A)) { sfx_menu_ok(); return true; }
    return false;
}

// =============================================================================
//  États
// =============================================================================
static void update_playing(uint32_t now) {
    SearchResult r;
    bool hint = false;
    if (ai::take_result(r, &hint)) {
        s_thinking = false;
        if (hint) {
            s_hint = r.best;
            s_hint_until = now + 4000;
            char b[52];
            if (r.is_win) snprintf(b, sizeof b, "%s : +%d", i18n::T(i18n::STR_MSG_HINT), r.win_in);
            else          snprintf(b, sizeof b, "%s : %+.1f", i18n::T(i18n::STR_MSG_HINT),
                                   r.score / 100.0f);
            say(b, now, 4000);
        } else if (!r.best.is_null()) {
            apply_move(r.best, now);
        }
    }

    if (!human_turn() && !ai::busy() && !s_thinking && s_state == State::Playing) {
        s_thinking = true;
        ai::request_move(s_board, (Difficulty)s_cfg.difficulty);
    }

    // --- Curseur ------------------------------------------------------------
    //
    // LE PIEGE : sur un damier, deux cases jouables voisines sur la MEME LIGNE
    // sont distantes de DEUX colonnes (une case claire les separe). Deplacer le
    // curseur de « une colonne a gauche » le fait donc tomber sur une case
    // claire — et ma premiere version « rattrapait » en descendant d'une ligne.
    // Resultat : la fleche gauche allait en bas a gauche, et en bas de plateau
    // on ne pouvait plus aller a gauche du tout.
    //
    // La bonne facon de voir les choses : les cases jouables forment une GRILLE
    // A ELLES SEULES — 5 colonnes par ligne en 10x10, 4 en 8x8. On navigue dans
    // CETTE grille. Gauche/droite = colonne +/- 1 dans la grille jouable (soit
    // deux colonnes a l'ecran, ce qui est bien le pion « juste a gauche »).
    // Haut/bas = ligne +/- 1.
    {
        const int SZ  = variant().size;
        const int PER = variant().per_row;

        int col, row;
        sq_to_grid(s_cursor, col, row);     // coordonnees ECRAN (retournement inclus)
        int i = col / 2;                    // index dans la grille jouable, 0..PER-1

        int di = 0, dr = 0;
        if (input_repeat(Button::Left))  di = -1;
        if (input_repeat(Button::Right)) di = +1;
        if (input_repeat(Button::Up))    dr = -1;
        if (input_repeat(Button::Down))  dr = +1;

        if (di || dr) {
            int ni = i + di;
            int nr = row + dr;
            if (ni < 0)        ni = 0;
            if (ni > PER - 1)  ni = PER - 1;
            if (nr < 0)        nr = 0;
            if (nr > SZ - 1)   nr = SZ - 1;

            // Reconstruction de la colonne ecran : les cases jouables sont
            // decalees d'une ligne a l'autre, donc la colonne depend de la parite
            // de la ligne.
            const int nc  = 2 * ni + ((nr & 1) ? 0 : 1);
            const int nsq = screen_to_sq(nc, nr);
            if (nsq >= 0 && nsq != s_cursor) { s_cursor = nsq; sfx_cursor(); }
        }
    }

    if (input_was_pressed(Button::A) && human_turn()) on_confirm(now);

    if (input_was_pressed(Button::B) && s_selected >= 0) {
        clear_selection();
        sfx_cancel();
    }

    if (input_was_pressed(Button::C) && human_turn() && !ai::busy()) {
        ai::request_hint(s_board);
        s_thinking = true;
        say(i18n::T(i18n::STR_MSG_HINT_WAIT), now, 1500);
    }

    // --- D : DEFAIRE --------------------------------------------------------
    if (input_was_pressed(Button::D) && !ai::busy()) {
        // On annule DEUX coups : le sien et la réponse de l'IA. N'en annuler
        // qu'un rendrait le trait à l'IA, qui rejouerait aussitôt.
        if (s_move_count > 0) {
            undo_one();
            if (!human_turn() && s_move_count > 0) undo_one();
            sfx_cancel();
            say(i18n::T(i18n::STR_MSG_UNDONE), now, 1200);
        } else {
            sfx_illegal();
        }
    }

    // --- R1 : REFAIRE (l'inverse exact de D) --------------------------------
    if (input_was_pressed(Button::R1) && !ai::busy()) {
        bool any = redo_one();
        if (any && !human_turn()) any = redo_one() || any;   // et la reponse de l'IA
        if (any) {
            sfx_select();
            say(i18n::T(i18n::STR_MSG_REDONE), now, 1200);
            check_game_over(now);
        } else {
            sfx_illegal();
        }
    }

    // --- L1 : 2D / 3D -------------------------------------------------------
    if (input_was_pressed(Button::L1)) {
        if (dames3d::available()) {
            s_cfg.view_3d = !s_cfg.view_3d;
            save::config_save(s_cfg);
            sfx_menu_ok();
        } else {
            sfx_illegal();
            say(i18n::T(i18n::STR_MSG_NO_3D), now);
        }
    }

    if (input_was_pressed(Button::Menu)) {
        ai::abort();
        s_thinking = false;
        s_menu  = 0;
        s_state = State::InGameMenu;
        sfx_menu_ok();
    }
}

static void update_title(uint32_t) {
    audio_play_tune(Tune::Title);
    if (input_was_pressed(Button::A) || input_was_pressed(Button::Run)) {
        sfx_menu_ok();
        s_menu  = 0;
        s_state = State::MainMenu;
    }
}

static void update_main_menu(uint32_t now) {
    const bool has = save::game_exists();
    const int  n   = has ? 4 : 3;

    if (menu_nav(s_menu, n)) {
        int pick = s_menu;
        if (!has && pick >= 1) pick++;

        switch (pick) {
            case 0: s_menu = 0; s_state = State::LevelSelect; break;
            case 1: {
                int k = 0;
                if (save::game_load(s_board, s_moves, k, s_cfg)) {
                    s_move_count = k;
                    s_start.set_startpos();
                    s_last = (k > 0) ? s_moves[k - 1] : NULL_MOVE;
                    clear_selection();
                    s_result = RESULT_ONGOING;
                    update_eval();
                    audio_play_tune(Tune::Game);
                    s_state = State::Playing;
                    say(i18n::T(i18n::STR_MSG_RESUMED), now);
                } else {
                    say(i18n::T(i18n::STR_MSG_BAD_SAVE), now);
                    save::game_delete();
                }
                break;
            }
            case 2: s_menu = 0; s_state = State::Options; break;
            case 3: s_menu = 1; s_state = State::ConfirmQuit; break;   // « Non » par defaut
        }
    }
    if (input_was_pressed(Button::B)) { sfx_menu_back(); s_state = State::Title; }
}

// Quitter = revenir au loader. C'est irreversible, donc on demande confirmation —
// et le curseur part sur « Non » : un appui distrait ne doit pas ejecter le joueur
// de sa partie.
static void update_confirm_quit(uint32_t) {
    if (menu_nav(s_menu, 2)) {
        if (s_menu == 0) {
            save::config_save(s_cfg);
            audio_stop_music();
            s_exit = true;
            tasks::return_to_loader();       // esp_ota_set_boot_partition + esp_restart
        } else {
            s_menu  = 0;
            s_state = State::MainMenu;
        }
    }
    if (input_was_pressed(Button::B)) { sfx_menu_back(); s_menu = 0; s_state = State::MainMenu; }
}

static void update_level(uint32_t now) {
    const int n = DIFF_COUNT + 1;
    if (input_repeat(Button::Up))   { s_menu = (s_menu + n - 1) % n; sfx_cursor(); }
    if (input_repeat(Button::Down)) { s_menu = (s_menu + 1) % n;     sfx_cursor(); }

    if (s_menu == DIFF_COUNT &&
        (input_repeat(Button::Left) || input_repeat(Button::Right))) {
        s_cfg.player_white = !s_cfg.player_white;
        sfx_cursor();
    }

    if (input_was_pressed(Button::A)) {
        sfx_menu_ok();
        if (s_menu < DIFF_COUNT) s_cfg.difficulty = (uint8_t)s_menu;
        save::config_save(s_cfg);
        new_game();
        audio_play_tune(Tune::Game);
        s_state = State::Playing;
        say(i18n::T(i18n::STR_MSG_GOOD_GAME), now);
    }
    if (input_was_pressed(Button::B)) { sfx_menu_back(); s_menu = 0; s_state = State::MainMenu; }
}

static void update_ingame(uint32_t now) {
    if (menu_nav(s_menu, 6)) {
        switch (s_menu) {
            case 0: s_state = State::Playing; break;
            case 1:
                say(i18n::T(save::game_save(s_start, s_moves, s_move_count, s_cfg)
                        ? i18n::STR_MSG_SAVED : i18n::STR_MSG_SAVE_FAIL), now);
                s_state = State::Playing;
                break;
            case 2: {   // Capture d'ecran (la place de R1, qui sert desormais a refaire)
                char path[64];
                if (graphics_save_screenshot_bmp(path, sizeof path)) {
                    const char* n = strrchr(path, '/');
                    say(n ? n + 1 : "OK", now);
                } else {
                    say(i18n::T(i18n::STR_MSG_SHOT_FAIL), now);
                }
                s_state = State::Playing;
                break;
            }
            case 3: s_menu = 0; s_state = State::Options;     break;
            case 4: s_menu = 0; s_state = State::LevelSelect; break;
            case 5:
                save::game_save(s_start, s_moves, s_move_count, s_cfg);
                audio_play_tune(Tune::Title);
                s_menu  = 0;
                s_state = State::MainMenu;
                break;
        }
    }
    if (input_was_pressed(Button::B)) { sfx_menu_back(); s_state = State::Playing; }
}

// Changer de variante REDEMARRE la partie : on ne peut pas transposer un damier
// 10x10 en 8x8. On le fait donc explicitement, plutot que de laisser un plateau
// incoherent derriere soi.
static void apply_variant(uint8_t v, uint32_t now) {
    s_cfg.variant = v;
    s_board.set_variant_and_reset((VariantId)v);
    s_start      = s_board;
    s_move_count = 0;
    s_last       = NULL_MOVE;
    s_hint       = NULL_MOVE;
    s_result     = RESULT_ONGOING;
    s_cursor     = 0;
    clear_selection();
    update_eval();
    search_clear_tt();          // la table de transposition parle de l'AUTRE jeu
    save::game_delete();        // la sauvegarde aussi
    (void)now;
}

static void update_options(uint32_t now) {
    constexpr int N = 7;
    if (input_repeat(Button::Up))   { s_menu = (s_menu + N - 1) % N; sfx_cursor(); }
    if (input_repeat(Button::Down)) { s_menu = (s_menu + 1) % N;     sfx_cursor(); }

    const int dir = (input_repeat(Button::Right) ? 1 : 0) - (input_repeat(Button::Left) ? 1 : 0);
    if (dir) {
        switch (s_menu) {
            case 0: {   // Variante
                const uint8_t v = (uint8_t)((s_cfg.variant + VAR_COUNT + dir) % VAR_COUNT);
                if (v != s_cfg.variant) apply_variant(v, now);
                break;
            }
            case 1: {   // Langue
                const int l = ((int)s_cfg.language + i18n::LANG_COUNT + dir) % i18n::LANG_COUNT;
                s_cfg.language = (uint8_t)l;
                i18n::set_lang((i18n::Lang)l);
                break;
            }
            case 2: if (dames3d::available()) s_cfg.view_3d = !s_cfg.view_3d; break;
            case 3: {
                int v = s_cfg.music_vol + dir * 10;
                if (v < 0)   v = 0;
                if (v > 100) v = 100;
                s_cfg.music_vol = (uint8_t)v;
                audio_set_music_volume(v / 100.0f);
                break;
            }
            case 4: {
                int v = s_cfg.sfx_vol + dir * 10;
                if (v < 0)   v = 0;
                if (v > 100) v = 100;
                s_cfg.sfx_vol = (uint8_t)v;
                audio_set_sfx_volume(v / 100.0f);
                break;
            }
            case 5: s_cfg.show_hints = !s_cfg.show_hints; break;
            default: break;
        }
        sfx_cursor();
    }

    if (input_was_pressed(Button::A) && s_menu == 6) {
        // On NE calibre PAS ici : calibrate_center() enchaîne 2000 lectures ADC
        // en attente active. L'appeler depuis la tâche de jeu, pendant que la
        // tâche système lit le même ADC, fait paniquer la console. On pose une
        // demande ; la tâche système, seule propriétaire du matériel, l'honore.
        input_request_calibration();
        sfx_menu_ok();
        say(i18n::T(i18n::STR_MSG_CALIB), now, 1500);
    }

    if (input_was_pressed(Button::B)) {
        sfx_menu_back();
        save::config_save(s_cfg);
        s_menu  = 0;
        s_state = (s_move_count > 0 || s_result != RESULT_ONGOING) ? State::Playing
                                                                   : State::MainMenu;
    }
}

static void update_over(uint32_t) {
    if (input_was_pressed(Button::A) || input_was_pressed(Button::B)) {
        sfx_menu_ok();
        audio_play_tune(Tune::Title);
        s_menu  = 0;
        s_state = State::MainMenu;
    }
}

// =============================================================================
//  API
// =============================================================================
void init() {
    build_palette();

    if (!save::config_load(s_cfg)) {
        s_cfg = save::Config{};
        save::ensure_dir();
        save::config_save(s_cfg);
    }
    audio_set_music_volume(s_cfg.music_vol / 100.0f);
    audio_set_sfx_volume(s_cfg.sfx_vol / 100.0f);

    // La variante et la langue viennent de la config. Il FAUT poser la variante
    // avant de toucher au plateau : les tables geometriques (voisins, lignes,
    // colonnes) en dependent entierement.
    if (s_cfg.variant >= VAR_COUNT) s_cfg.variant = VAR_INTERNATIONAL;
    dames::set_variant((VariantId)s_cfg.variant);

    if (s_cfg.language >= i18n::LANG_COUNT) s_cfg.language = 0;
    i18n::set_lang((i18n::Lang)s_cfg.language);

    dames3d::set_fill_triangle(fill_tri_bridge);
    dames3d::set_viewport(0, MID_Y, SCR_W, MID_H);
    if (!dames3d::init()) s_cfg.view_3d = 0;   // pas de 3D : on reste en 2D

    s_board.set_startpos();
    s_start  = s_board;
    s_cursor = 0;
    update_eval();
    s_state  = State::Title;
}

void update(uint32_t now) {
    s_now = now;
    audio_music_tick(now);

    switch (s_state) {
        case State::Title:       update_title(now);      break;
        case State::MainMenu:    update_main_menu(now);  break;
        case State::LevelSelect: update_level(now);      break;
        case State::Playing:     update_playing(now);    break;
        case State::InGameMenu:  update_ingame(now);     break;
        case State::Options:     update_options(now);    break;
        case State::GameOver:    update_over(now);       break;
        case State::ConfirmQuit: update_confirm_quit(now); break;
    }
}

void draw() {
    const uint32_t now = s_now;

    if (s_state == State::Title) {
        graphics_draw_fullscreen565((const uint16_t*)title_bin_start);
        graphics_draw_text_center_raw(SCR_H - 14, i18n::T(i18n::STR_PRESS_A), C_TEXT);
        return;
    }

    graphics_clear(core::Color::Black);
    graphics_fill_rect_raw(0, 0, SCR_W, SCR_H, C_BG);

    const bool in_game = (s_state != State::MainMenu && s_state != State::LevelSelect
                       && s_state != State::ConfirmQuit);

    // Un menu est ouvert par-dessus le damier : les boutons changent de sens, la
    // barre d'aide doit le dire.
    const bool in_menu = (s_state == State::InGameMenu || s_state == State::Options
                       || s_state == State::GameOver);

    if (in_game) {
        if (s_cfg.view_3d) draw_board_3d();
        else { draw_board_2d(now); draw_panel(); }
        draw_top_bar();
        draw_bottom_bar(now, in_menu);
    }

    switch (s_state) {
        case State::MainMenu: {
            MenuDef m { "mAKAdames", {}, 0 };
            m.items[m.count++] = i18n::T(i18n::STR_NEW_GAME);
            if (save::game_exists()) m.items[m.count++] = i18n::T(i18n::STR_CONTINUE);
            m.items[m.count++] = i18n::T(i18n::STR_OPTIONS);
            m.items[m.count++] = i18n::T(i18n::STR_QUIT);
            draw_menu(m, s_menu);
            break;
        }
        case State::LevelSelect: {
            MenuDef m { i18n::T(i18n::STR_LEVEL), {}, 0 };
            for (int i = 0; i < DIFF_COUNT; ++i)
                m.items[m.count++] = level_name((Difficulty)i);
            m.items[m.count++] = i18n::T(s_cfg.player_white ? i18n::STR_I_PLAY_WHITE
                                                            : i18n::STR_I_PLAY_BLACK);
            m.count = DIFF_COUNT + 1;
            draw_menu(m, s_menu);
            break;
        }
        case State::InGameMenu: {
            const MenuDef m { i18n::T(i18n::STR_MENU),
                { i18n::T(i18n::STR_RESUME),     i18n::T(i18n::STR_SAVE),
                  i18n::T(i18n::STR_SCREENSHOT), i18n::T(i18n::STR_OPTIONS),
                  i18n::T(i18n::STR_NEW_GAME),   i18n::T(i18n::STR_MAIN_MENU) }, 6 };
            draw_menu(m, s_menu);
            break;
        }
        case State::ConfirmQuit: {
            const MenuDef m { i18n::T(i18n::STR_QUIT_CONFIRM),
                { i18n::T(i18n::STR_YES), i18n::T(i18n::STR_NO) }, 2 };
            draw_menu(m, s_menu);
            break;
        }
        case State::Options: {
            static char l[6][40];
            snprintf(l[0], 40, "%-10s %s", i18n::T(i18n::STR_OPT_VARIANT),
                     i18n::T(s_cfg.variant == VAR_ENGLISH ? i18n::STR_VAR_ENG
                                                          : i18n::STR_VAR_INTL));
            snprintf(l[1], 40, "%-10s %s", i18n::T(i18n::STR_OPT_LANG),
                     i18n::lang_name((i18n::Lang)s_cfg.language));
            snprintf(l[2], 40, "%-10s %s",  i18n::T(i18n::STR_OPT_VIEW),
                     s_cfg.view_3d ? "3D" : "2D");
            snprintf(l[3], 40, "%-10s %d%%", i18n::T(i18n::STR_OPT_MUSIC), s_cfg.music_vol);
            snprintf(l[4], 40, "%-10s %d%%", i18n::T(i18n::STR_OPT_SFX),   s_cfg.sfx_vol);
            snprintf(l[5], 40, "%-10s %s",  i18n::T(i18n::STR_OPT_HELP),
                     i18n::T(s_cfg.show_hints ? i18n::STR_YES : i18n::STR_NO));
            const MenuDef m { i18n::T(i18n::STR_OPTIONS),
                { l[0], l[1], l[2], l[3], l[4], l[5], i18n::T(i18n::STR_OPT_CALIB) }, 7 };
            draw_menu(m, s_menu);
            break;
        }
        case State::GameOver: {
            const char* t = i18n::T(i18n::STR_DRAW);
            if (s_result == RESULT_LOSS)
                t = i18n::T(human_turn() ? i18n::STR_LOST : i18n::STR_WON);
            const MenuDef m { t, { i18n::T(i18n::STR_BACK_TO_MENU) }, 1 };
            draw_menu(m, 0);
            break;
        }
        default: break;
    }
}

bool wants_exit() { return s_exit; }

} // namespace game
