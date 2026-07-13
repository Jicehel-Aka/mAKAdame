/*
===============================================================================
  draughts3d.h — Rendu 3D (mAKAdames)
-------------------------------------------------------------------------------
  Repris du moteur 3D d'AKA Chess, et NETTEMENT plus simple : un pion de dames
  EST un solide de revolution. Pas de cavalier a extruder, pas de triangulation
  par decoupe d'oreilles. Deux profils suffisent (pion, dame).

  On garde les deux acquis essentiels :

    - PAS DE Z-BUFFER. Il couterait 150 Ko de SRAM, autant que le framebuffer.
      Les cases sont coplanaires (aucune ne masque un pion), les pions sont
      tries du plus lointain au plus proche, et chacun etant convexe autour de
      son axe, un tri de ses triangles + un back-face culling suffisent.

    - LE MAPPING DES COLONNES EST INVERSE (cf. world_x). Dans un repere direct
      avec y vers le haut, une camera en z negatif regardant vers +z a son
      "droite" qui pointe vers -x. Mapper naivement placerait la colonne a a
      DROITE : tout le plateau serait en miroir et le curseur partirait a gauche
      quand on appuie a droite. Bug reellement rencontre sur AKA Chess, invisible
      sur une position symetrique.
===============================================================================
*/
#pragma once
#include <stdint.h>
#include "draughts_types.h"

namespace dames3d {

typedef void (*FillTriangleFn)(int x0, int y0, int x1, int y1, int x2, int y2,
                               uint16_t color_bgr565);

void set_fill_triangle(FillTriangleFn fn);
void set_viewport(int x, int y, int w, int h);

// Retourne false si la memoire manque : la 3D est alors indisponible et le jeu
// reste en 2D. On ne plante JAMAIS pour ca (un abort() = redemarrage en boucle).
bool init();
bool available();
int  last_triangle_count();

// pieces[50] : cases jouables, index 0..49 (0 = vide, sinon dames::Piece).
// sel / cursor : cases surlignees (-1 = aucune).
// targets[50]  : cases atteignables.
// path[50]     : cases d'une rafle en cours de saisie (surlignage special).
void draw_board(const uint8_t* pieces, int sel, int cursor,
                const bool* targets, const bool* path, bool flip);

} // namespace dames3d
