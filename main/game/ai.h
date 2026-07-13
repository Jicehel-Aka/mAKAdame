/*
===============================================================================
  ai.h — L'IA dans sa propre tâche (AKA Chess)
-------------------------------------------------------------------------------
  POURQUOI UNE TÂCHE DÉDIÉE

  Au niveau Maître, la recherche peut tourner 3,5 secondes. Si on l'appelle
  depuis la boucle de jeu, la console est FIGÉE pendant tout ce temps : plus
  d'affichage, plus de son, le combo de retour au loader ne répond plus. C'est
  inacceptable sur une console portable — on croirait à un plantage.

  L'IA tourne donc dans sa propre tâche FreeRTOS, épinglée sur le CPU 0 (avec
  le mixeur audio, qui ne consomme presque rien), pendant que la boucle de jeu
  garde le CPU 1 pour afficher, animer un indicateur de réflexion, et rester
  réactive. Un drapeau `stop` permet d'interrompre la recherche instantanément
  si le joueur ouvre le menu ou quitte.
===============================================================================
*/
#pragma once
#include "draughts_board.h"
#include "draughts_search.h"

namespace ai {

void init();

// Lance une recherche. La position est COPIÉE : la tâche de jeu peut continuer
// à modifier la sienne sans risque de course.
void request_move(const dames::Board& b, dames::Difficulty d);

// Recherche d'indice : toujours à pleine force, sans bruit ni gaffe — un indice
// qui pend une pièce ne serait pas un indice.
void request_hint(const dames::Board& b);

bool busy();

// Récupère le résultat UNE seule fois (retourne false si rien de prêt).
bool take_result(dames::SearchResult& out, bool* was_hint = nullptr);

// Interrompt la recherche en cours. Retour immédiat : le drapeau est testé
// toutes les 2048 nœuds par la recherche.
void abort();

} // namespace ai
