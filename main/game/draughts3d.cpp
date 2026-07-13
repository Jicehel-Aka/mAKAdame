/*
===============================================================================
  draughts3d.cpp — Rendu 3D (mAKAdames)
===============================================================================
*/
#include "draughts3d.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include "esp_heap_caps.h"

namespace dames3d {

using namespace dames;

// =============================================================================
//  Utilitaires
// =============================================================================
struct Vec3 { float x, y, z; };

static inline Vec3 sub(const Vec3& a, const Vec3& b) { return { a.x-b.x, a.y-b.y, a.z-b.z }; }
static inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return { a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x };
}
static inline float dot(const Vec3& a, const Vec3& b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline Vec3 norm(const Vec3& a) {
    const float l = sqrtf(dot(a, a));
    if (l < 1e-6f) return { 0, 1, 0 };
    return { a.x/l, a.y/l, a.z/l };
}

// L'ecran de la AKA est en BGR565 : rouge sur les bits BAS, bleu sur les hauts.
static inline uint16_t bgr565(int r, int g, int b) {
    r = std::clamp(r, 0, 255);
    g = std::clamp(g, 0, 255);
    b = std::clamp(b, 0, 255);
    return (uint16_t)(((b & 0xF8) << 8) | ((g & 0xFC) << 3) | (r >> 3));
}

// =============================================================================
//  Maillages
// =============================================================================
// Le plateau fait 10x10 : il y a 2,5 fois plus de cases qu'aux echecs, et jusqu'a
// 40 pions. On reduit donc le nombre de secteurs (10 -> 8 aux echecs, 8 ici) et
// surtout les profils sont TRES courts : un jeton, c'est un cylindre.
constexpr int SECTORS   = 8;
constexpr int MAX_VERTS = 64;
constexpr int MAX_TRIS  = 96;

constexpr float SCALE_R = 0.98f;   // rayon : ~0.82 case de diametre
constexpr float SCALE_Y = 1.00f;

struct Tri  { uint16_t a, b, c; };
struct Mesh {
    Vec3 v[MAX_VERTS];
    Tri  t[MAX_TRIS];
    int  nv, nt;

    int add_vert(float x, float y, float z) {
        if (nv >= MAX_VERTS) return nv - 1;
        v[nv] = { x, y, z };
        return nv++;
    }
    void add_tri(int a, int b, int c) {
        if (nt >= MAX_TRIS) return;
        if (a == b || b == c || a == c) return;   // degenere (poles)
        t[nt++] = { (uint16_t)a, (uint16_t)b, (uint16_t)c };
    }
};

static Mesh* g_mesh = nullptr;      // [0] = pion, [1] = dame

struct P2 { float r, y; };

// Pion : un simple jeton, legerement biseaute sur le dessus.
static const P2 PROF_MAN[] = {
    {0.00f, 0.00f}, {0.42f, 0.00f}, {0.42f, 0.13f},
    {0.38f, 0.17f}, {0.30f, 0.19f}, {0.00f, 0.19f},
};

// Dame : deux jetons empiles. C'est LITTERALEMENT ce qu'on fait sur un vrai
// damier — inutile d'inventer une couronne 3D, la forme parle d'elle-meme.
static const P2 PROF_KING[] = {
    {0.00f, 0.00f}, {0.42f, 0.00f}, {0.42f, 0.13f},
    {0.39f, 0.15f}, {0.39f, 0.17f},          // rainure entre les deux jetons
    {0.42f, 0.19f}, {0.42f, 0.30f},
    {0.38f, 0.34f}, {0.30f, 0.36f}, {0.00f, 0.36f},
};

static void lathe(Mesh& m, const P2* prof, int n) {
    const float TWO_PI = 6.28318530718f;
    int ring[16][SECTORS];

    for (int i = 0; i < n; ++i)
        for (int s = 0; s < SECTORS; ++s) {
            const float a = TWO_PI * s / SECTORS;
            ring[i][s] = m.add_vert(prof[i].r * cosf(a), prof[i].y, prof[i].r * sinf(a));
        }

    for (int i = 0; i + 1 < n; ++i)
        for (int s = 0; s < SECTORS; ++s) {
            const int s2 = (s + 1) % SECTORS;
            m.add_tri(ring[i][s], ring[i][s2], ring[i+1][s2]);
            m.add_tri(ring[i][s], ring[i+1][s2], ring[i+1][s]);
        }
}

// =============================================================================
//  Camera
// =============================================================================
static int   g_vx = 0, g_vy = 0, g_vw = 320, g_vh = 208;
// Plateau 10x10 : il faut reculer davantage qu'aux echecs pour tout cadrer.
static float g_yaw = 0.0f, g_pitch = 54.0f, g_dist = 17.8f;

static FillTriangleFn g_fill = nullptr;
static int  g_tri_count = 0;
static bool g_available = false;

void set_fill_triangle(FillTriangleFn fn) { g_fill = fn; }
void set_viewport(int x, int y, int w, int h) { g_vx = x; g_vy = y; g_vw = w; g_vh = h; }
int  last_triangle_count() { return g_tri_count; }
bool available()           { return g_available; }

// -----------------------------------------------------------------------------
// LE PIEGE DU REPERE DIRECT (bug reellement rencontre sur AKA Chess).
// Repere direct, y vers le haut, camera en z negatif regardant vers +z : l'axe
// +x pointe alors vers la GAUCHE de l'ecran (x ^ y = z). Mapper naivement
// "colonne 0 -> x = -4.5" placerait la colonne 0 a DROITE, tout le plateau
// serait en miroir, et le curseur partirait a gauche quand on appuie a droite.
// Invisible sur une position symetrique : il faut un pion isole sur une bande.
// -----------------------------------------------------------------------------
//
// MEME PIEGE SUR L'AXE Z. La camera est derriere les BLANCS, qui occupent les
// lignes 6 a 9 (le bas du damier). Ces lignes doivent donc etre PRES de la
// camera, c'est-a-dire en z NEGATIF. Un mapping naif (z = row - 4.5) envoie la
// ligne 9 en z = +4.5, soit tout au fond : on se retrouve a jouer les blancs...
// vus de derriere les noirs.
//
// Le centre depend de la taille : 4.5 en 10x10, 3.5 en 8x8.
static inline float half() { return (variant().size - 1) * 0.5f; }
static inline float world_x(int col) { return half() - (float)col; }
static inline float world_z(int row) { return half() - (float)row; }

struct Camera { Vec3 eye, right, up, fwd; float focal; };

static Camera build_camera() {
    Camera c;
    const float DEG = 3.14159265f / 180.0f;
    const float cy = cosf(g_yaw * DEG),   sy = sinf(g_yaw * DEG);
    const float cp = cosf(g_pitch * DEG), sp = sinf(g_pitch * DEG);

    const Vec3 target = { 0.0f, 0.25f, 0.0f };
    c.eye = { target.x + g_dist * cp * sy,
              target.y + g_dist * sp,
              target.z - g_dist * cp * cy };

    c.fwd = norm(sub(target, c.eye));
    const Vec3 wup = { 0.0f, 1.0f, 0.0f };
    c.right = norm(cross(c.fwd, wup));
    c.up    = cross(c.right, c.fwd);

    // Champ etroit (30 deg) : un grand angle ferait diverger les verticales et
    // les pions des bords sembleraient pencher.
    c.focal = (g_vh * 0.5f) / tanf(15.0f * DEG);
    return c;
}

struct SV { float sx, sy, cz; };

static inline SV project(const Camera& c, const Vec3& p) {
    const Vec3 d = sub(p, c.eye);
    SV s;
    s.cz = dot(d, c.fwd);
    if (s.cz < 0.05f) s.cz = 0.05f;
    const float inv = c.focal / s.cz;
    s.sx = g_vx + g_vw * 0.5f + dot(d, c.right) * inv;
    s.sy = g_vy + g_vh * 0.5f - dot(d, c.up)    * inv;
    return s;
}

// =============================================================================
//  Couleurs
// =============================================================================
struct RGB { int r, g, b; };
static const RGB COL_WHITE_P = { 236, 230, 214 };
static const RGB COL_BLACK_P = {  70,  66,  76 };
static const RGB COL_LIGHT   = { 228, 202, 168 };
static const RGB COL_DARK    = { 166, 122,  86 };   // eclairci : un pion noir se noyait sur (120,80,56)
static const RGB COL_SEL     = {  96, 196, 108 };
static const RGB COL_TARGET  = {  96, 158, 214 };
static const RGB COL_CURSOR  = { 244, 214,  92 };
static const RGB COL_PATH    = { 220, 130,  60 };

static const Vec3 LIGHT = { -0.45f, 0.80f, -0.40f };

static inline uint16_t shade(const RGB& base, const Vec3& n) {
    static const Vec3 L = norm(LIGHT);
    float d = dot(n, L);
    if (d < 0.0f) d = 0.0f;
    const float k = 0.36f + 0.64f * d;    // ambiant 36 % : sur un ecran de
                                          // console, un noir pur mange les details
    return bgr565((int)(base.r * k), (int)(base.g * k), (int)(base.b * k));
}

// =============================================================================
//  Rendu
// =============================================================================
static SV*   g_sv = nullptr;
static Vec3* g_wv = nullptr;
struct DrawTri { int idx; float depth; };
static DrawTri* g_order = nullptr;

static void* alloc3d(size_t n) {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    if (!p) p = heap_caps_malloc(n, MALLOC_CAP_INTERNAL);
    return p;
}

bool init() {
    g_available = false;

    g_sv    = (SV*)      alloc3d(sizeof(SV)      * MAX_VERTS);
    g_wv    = (Vec3*)    alloc3d(sizeof(Vec3)    * MAX_VERTS);
    g_order = (DrawTri*) alloc3d(sizeof(DrawTri) * MAX_TRIS);
    g_mesh  = (Mesh*)    alloc3d(sizeof(Mesh)    * 2);

    if (!g_sv || !g_wv || !g_order || !g_mesh) {
        printf("[dames3d] memoire insuffisante : 3D desactivee, repli en 2D\n");
        free(g_sv); free(g_wv); free(g_order); free(g_mesh);
        g_sv = nullptr; g_wv = nullptr; g_order = nullptr; g_mesh = nullptr;
        return false;
    }

    for (int i = 0; i < 2; ++i) { g_mesh[i].nv = 0; g_mesh[i].nt = 0; }
    lathe(g_mesh[0], PROF_MAN,  (int)(sizeof(PROF_MAN)  / sizeof(P2)));
    lathe(g_mesh[1], PROF_KING, (int)(sizeof(PROF_KING) / sizeof(P2)));

    g_available = true;
    return true;
}

static void draw_piece(const Camera& cam, const Mesh& m, float wx, float wz, const RGB& col) {
    for (int i = 0; i < m.nv; ++i) {
        g_wv[i] = { wx + m.v[i].x * SCALE_R,
                         m.v[i].y * SCALE_Y,
                    wz + m.v[i].z * SCALE_R };
        g_sv[i] = project(cam, g_wv[i]);
    }

    // Tri des triangles du plus lointain au plus proche. Ce tri + le back-face
    // culling remplacent completement un z-buffer (qui couterait 150 Ko).
    for (int t = 0; t < m.nt; ++t) {
        const Tri& tr = m.t[t];
        g_order[t].idx   = t;
        g_order[t].depth = (g_sv[tr.a].cz + g_sv[tr.b].cz + g_sv[tr.c].cz) / 3.0f;
    }
    for (int i = 1; i < m.nt; ++i) {
        DrawTri k = g_order[i];
        int j = i - 1;
        while (j >= 0 && g_order[j].depth < k.depth) { g_order[j + 1] = g_order[j]; j--; }
        g_order[j + 1] = k;
    }

    for (int k = 0; k < m.nt; ++k) {
        const Tri& tr = m.t[g_order[k].idx];
        const SV& A = g_sv[tr.a];
        const SV& B = g_sv[tr.b];
        const SV& C = g_sv[tr.c];

        // Back-face culling par l'aire signee : la moitie des triangles eliminee
        // pour trois multiplications.
        const float area = (B.sx - A.sx) * (C.sy - A.sy) - (C.sx - A.sx) * (B.sy - A.sy);
        if (area >= 0.0f) continue;

        const Vec3 n = norm(cross(sub(g_wv[tr.b], g_wv[tr.a]),
                                  sub(g_wv[tr.c], g_wv[tr.a])));
        g_fill((int)A.sx, (int)A.sy, (int)B.sx, (int)B.sy, (int)C.sx, (int)C.sy,
               shade(col, n));
        g_tri_count++;
    }
}

static void draw_cell(const Camera& cam, int row, int col, const RGB& c) {
    const float x0 = world_x(col) - 0.5f, x1 = world_x(col) + 0.5f;
    const float z0 = world_z(row) - 0.5f, z1 = world_z(row) + 0.5f;

    const SV a = project(cam, { x0, 0, z0 });
    const SV b = project(cam, { x1, 0, z0 });
    const SV d = project(cam, { x1, 0, z1 });
    const SV e = project(cam, { x0, 0, z1 });

    const uint16_t col565 = bgr565(c.r, c.g, c.b);
    g_fill((int)a.sx, (int)a.sy, (int)b.sx, (int)b.sy, (int)d.sx, (int)d.sy, col565);
    g_fill((int)a.sx, (int)a.sy, (int)d.sx, (int)d.sy, (int)e.sx, (int)e.sy, col565);
    g_tri_count += 2;
}

struct DP { int sq; Piece pc; float depth; };

void draw_board(const uint8_t* pieces, int sel, int cursor,
                const bool* targets, const bool* path, bool flip) {
    if (!g_fill || !g_available) return;
    g_tri_count = 0;

    g_yaw = flip ? 180.0f : 0.0f;
    // Le damier anglais est plus petit : on se rapproche, sinon il flotte au
    // milieu d'un ecran vide.
    g_dist = (variant().size == 10) ? 17.8f : 14.6f;
    const Camera cam = build_camera();

    // --- 1. Les 100 cases ---------------------------------------------------
    // Coplanaires : aucune ne peut en masquer une autre, ni masquer un pion (elles
    // sont a plat au sol). L'ordre n'a donc aucune importance.
    const int SZ = variant().size;              // 8 ou 10
    for (int r = 0; r < SZ; ++r) {
        for (int c = 0; c < SZ; ++c) {
            const bool playable = ((r + c) & 1);
            RGB col = playable ? COL_DARK : COL_LIGHT;

            if (playable) {
                const int sq = rc_to_sq(r, c);
                if (path && path[sq])       col = COL_PATH;
                if (targets && targets[sq]) col = COL_TARGET;
                if (sq == sel)              col = COL_SEL;
                if (sq == cursor)           col = COL_CURSOR;
            }
            draw_cell(cam, r, c, col);
        }
    }

    // --- 2. Les pions, du plus lointain au plus proche ------------------------
    DP list[40];
    int n = 0;
    for (int sq = 0; sq < nsq() && n < 40; ++sq) {
        const Piece p = pieces[sq];
        if (is_empty(p)) continue;
        const Vec3 w = { world_x(sq_col(sq)), 0.0f, world_z(sq_row(sq)) };
        list[n].sq    = sq;
        list[n].pc    = p;
        list[n].depth = dot(sub(w, cam.eye), cam.fwd);
        n++;
    }
    for (int i = 1; i < n; ++i) {
        DP k = list[i];
        int j = i - 1;
        while (j >= 0 && list[j].depth < k.depth) { list[j + 1] = list[j]; j--; }
        list[j + 1] = k;
    }

    for (int i = 0; i < n; ++i) {
        const Piece p = list[i].pc;
        draw_piece(cam,
                   g_mesh[is_king(p) ? 1 : 0],
                   world_x(sq_col(list[i].sq)),
                   world_z(sq_row(list[i].sq)),
                   (color_of(p) == WHITE) ? COL_WHITE_P : COL_BLACK_P);
    }
}

} // namespace dames3d
