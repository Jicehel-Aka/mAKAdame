# mAKAdames

**Deux jeux de dames** pour la console **Gamebuino AKA** (ESP32-S3, 320×240) :

- **Dames internationales 10×10** (le « jeu de dames » français)
- **Dames anglaises 8×8** (checkers)

Vue 2D **et** 3D, quatre niveaux, **cinq langues**, sauvegarde SD, son et musique
entièrement synthétisés, retour au loader par RUN+MENU.

---

## Deux variantes, un seul moteur — et ce ne sont pas les mêmes règles

L'erreur serait de croire que les anglaises sont « les internationales sur un
plateau plus petit ». **Les quatre règles qui font l'identité des internationales
s'inversent toutes** :

| | Internationales | Anglaises |
|---|---|---|
| Le pion capture… | dans les **4 directions** | **en avant seulement** |
| La dame… | est **volante** (portée illimitée) | avance d'**une case** |
| La prise… | doit être **maximale** | est **libre** (obligatoire, mais pas maximale) |
| Un pion qui atteint la dernière rangée **en pleine rafle**… | ne promeut **pas**, il continue en pion | **promeut**, et le coup **s'arrête** |
| Qui commence | les **blancs** | les **noirs** |

Une seule règle est commune — et c'est heureusement la plus subtile : le **coup
turc**. Dans les deux variantes, les pions capturés ne sont retirés qu'à la *fin*
de la rafle : ils bloquent donc le passage et ne peuvent être sautés deux fois.

**Les deux variantes sont validées par perft**, contre les valeurs publiées.
Paramétrer un moteur prouvé sans le *reprouver*, c'est perdre la preuve.

---

## Les règles piégeuses des internationales

**1. Rafle maximale obligatoire.** On n'a pas le choix de la prise : il faut
jouer la séquence qui capture le **plus de pions**. Il faut donc explorer
*toutes* les rafles avant de savoir lesquelles sont seulement légales.

**2. Coup turc.** Les pions capturés ne sont retirés qu'à la **fin** de la rafle.
Ils continuent donc de **bloquer le passage**, et ne peuvent pas être sautés deux
fois. Sans cette règle, le moteur trouve des rafles qui n'existent pas.

**3. Promotion à l'arrêt seulement.** Un pion devient dame s'il **s'arrête** sur
la dernière rangée. S'il ne fait que la **traverser** en pleine rafle, il reste
pion — et poursuit sa rafle en pion.

Et aussi : le pion **capture en arrière**, la dame est **volante** (portée
illimitée, prise à distance), et **être bloqué, c'est avoir perdu** — il n'y a
pas de pat nul.

---
## Multilingue — et le mur des 8×8 pixels

**Cinq langues** : français, anglais, allemand, espagnol, italien.

Le SDK ne fournit que `font8x8_basic` : **128 glyphes, ASCII pur, pas un accent**.
On ne la touche pas — `tools/gen_font.py` génère une **table complémentaire** et
le moteur de texte décode l'UTF-8 pour y piocher. Les sources restent lisibles :
on écrit `"Débutant"` dans le code, pas `"D\xC3\xA9butant"`.

Mais 8×8 pixels, c'est 8×8 pixels. Métriques **mesurées** dans la police du SDK :

- **minuscules** : rangées 2 à 6 → les rangées 0 et 1 sont **libres**, l'accent y
  tient sans rien écraser ;
- **majuscules** : rangées 0 à 6 → **aucune place**.

D'où deux décisions assumées :

1. **Accents sur les minuscules seulement.** Comprimer une majuscule de 7 rangées
   dans 5 pour dégager l'accent donne une bouillie illisible (essayé, regardé,
   jeté). L'interface est donc en casse mixte — « Débutant », « Español »,
   « Königin » — et les titres en capitales restent sans accent, ce qui est de
   toute façon l'usage typographique courant.
2. **Le `i` perd son point sous accent.** Le point du `i` occupe déjà la rangée 0
   et fusionnait avec l'accent : « Difícil » devenait une tache. Toutes les vraies
   polices résolvent ça pareil — le *i sans point*.

---

## Commandes

| Touche | Action |
|---|---|
| D-Pad / joystick | Curseur (dans la **grille des cases jouables**) |
| **A** | Sélectionner / valider **chaque étape** d'une rafle |
| **B** | Annuler la sélection |
| **C** | Indice |
| **D** | **Défaire** (annule son coup *et* la réponse de l'IA) |
| **R1** | **Refaire** (l'inverse exact de D) |
| **L1** | 2D ↔ 3D |
| **MENU** | Menu en partie (dont la capture d'écran) |
| **RUN + MENU** (500 ms) | Retour au loader |

Dans les **menus**, A valide et B revient en arrière — et la barre du bas le dit :
elle est **contextuelle**. Afficher l'aide du jeu pendant qu'on navigue dans les
options était trompeur.

La barre fait **40 caractères maximum** (320 px ÷ 8 px). La liste complète des
commandes en fait 47 : elle ne rentre pas, dans aucune langue. Elle **alterne**
donc entre deux moitiés toutes les 4 s, plutôt que d'être tronquée. Et le moteur
de texte **découpe au bord de l'écran** : sans ça, un texte trop long continuait
de dessiner hors cadre et `safe_coord()` empilait tous les pixels sur la colonne
319.

### Saisie des rafles, étape par étape

Une rafle peut être **ambiguë** : deux séquences différentes peuvent partir de la
même case, arriver à la même case, et pourtant capturer des pions **différents**.
Le couple (départ, arrivée) ne désigne donc pas un coup.

On fait donc désigner **chaque étape**, exactement comme sur un vrai damier. Les
étapes possibles sont surlignées en bleu, le chemin déjà parcouru en orange. Tant
que la rafle peut continuer, elle **doit** continuer.

---

## Architecture

```
main/
  app_main.cpp          init materiel, calibrage joystick, topologie des taches
  core/                 graphics / input / audio     (repris d'AKA Chess)
  game/
    draughts_types.h    50 cases, masque de capture 64 bits
    draughts_board.*    regles completes            [valide perft + tests cibles]
    draughts_eval.*     materiel, avancement, rangee de fond
    draughts_search.*   alpha-beta, TT, quiescence, LMR, niveaux
    draughts3d.*        lathe, painter's algorithm (sans z-buffer)
    draughts_game.*     etats, rendu 2D/3D, saisie des rafles
    ai.*                la recherche dans SA PROPRE TACHE (CPU 0)
    save.*              carte SD, noms 8.3
  tasks/
    task_system.cpp     SEUL proprietaire du materiel (CPU 0, prio 6)
    task_dames.cpp      boucle 30 fps (CPU 1)
    i18n.*              5 langues (genere par tools/gen_i18n.py)
tools/
  gen_pieces.py         sprites 2D   -> assets/gfx/draughts_pieces.{h,cpp}
  gen_font.py           accents 8x8  -> assets/gfx/font_accents.{h,cpp}
  gen_i18n.py           traductions  -> game/i18n.{h,cpp}
  gen_title.py          ecran-titre  -> assets/title.bin
```

### Répartition des tâches

```
CPU 0                                   CPU 1
------------------------------------    ------------------------------
SysTask   prio 6   toutes les 10 ms     DamesTask  prio 5   30 fps
  -> SEUL a appeler g_core.pool()          -> entrees (lecture du cache)
  -> recalibrage du joystick                -> logique
  -> combo RUN+MENU                         -> rendu 2D / 3D
AudioTask prio 5   toutes les 2 ms
AiTask    prio 4   recherche
```

Deux règles, apprises à la dure sur AKA Chess :

1. **`SysTask` est AU-DESSUS de l'IA (6 > 4).** Au niveau Maître, la recherche
   occupe le CPU 0 pendant 4 s. Toute tâche de priorité inférieure sur ce cœur
   serait affamée — plus de boutons, et RUN+MENU ne répondrait plus.
2. **Un seul propriétaire du matériel.** `g_core.pool()` lit le bus I2C et l'ADC,
   non protégés contre les accès concurrents. Le recalibrage du joystick
   (`calibrate_center()` = 2000 lectures ADC en attente active) passe par une
   *demande* asynchrone que `SysTask` honore. L'appeler directement depuis la
   tâche de jeu faisait paniquer la console.

### Pas de z-buffer

Il coûterait 150 Ko de SRAM, autant que le framebuffer. On s'en passe : les cases
sont coplanaires (aucune ne masque un pion), les pions sont triés du plus lointain
au plus proche, et chacun étant un solide de révolution, un tri de ses triangles +
un back-face culling suffisent.

**Attention au repère.** Dans un repère direct avec y vers le haut, une caméra en
z négatif regardant vers +z a son « droite » qui pointe vers **−x**, et les lignes
hautes vers le **fond**. Un mapping naïf met le damier **en miroir** et place les
blancs **derrière les noirs**. Les deux bugs ont été réellement rencontrés sur AKA
Chess, et sont **invisibles sur une position symétrique** — il faut un pion isolé
sur une bande pour les voir. D'où `world_x()` et `world_z()`, tous deux inversés.

---

## Mémoire

Rien de volumineux ne vit en SRAM (512 Ko, dont 150 déjà pris par le framebuffer).

| Poste | Taille | Où |
|---|---|---|
| Framebuffer | 150 Ko | SRAM |
| Table de transposition | 768 Ko | **PSRAM** |
| Espace de travail de la recherche | ~305 Ko | **PSRAM** |
| Maillages 3D | ~6 Ko | **PSRAM** |
| Sprites | 2,5 Ko | flash |
| Écran-titre | 150 Ko | flash |

**Aucune allocation ratée ne fait planter le jeu.** La table de transposition
descend par paliers ; si les maillages 3D ne passent pas, la 3D se désactive et
le jeu reste en 2D ; si même l'espace de travail manque, le moteur joue des coups
légaux au hasard. **Jamais d'`abort()`** : sur une console, c'est un redémarrage
en boucle.

`app_main` affiche SRAM et PSRAM libres au boot, puis toutes les 5 s.

---

## Compilation

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p COMx flash monitor
```

**Rappel CMake** : les composants — `gamebuino`, `nvs_flash`, `app_update`,
`esp_partition`, `esp_system`, `fatfs` — vont dans **`REQUIRES`**, jamais dans
`INCLUDE_DIRS`.

**ESP-IDF compile en `-Werror`.** Tous les modules portables sont donc recompilés
en natif avec `-Werror=misleading-indentation` avant livraison : un `if` doublé
sur une ligne passe en avertissement sur PC et **casse le build** sur la console.

---

## Régénérer les assets

```bash
python3 tools/gen_pieces.py main/assets/gfx     # sprites 2D (apercu -> /tmp/dames_preview.png)
python3 tools/gen_title.py  mon_titre.png main/assets/title.bin
```

Tout est **généré** : les jetons 2D (disques + couronne gravée), les jetons 3D
(cylindres — une dame, c'est *littéralement* deux jetons empilés), la musique et
les effets sonores (synthétisés sur les oscillateurs du SDK, aucun sample). Seul
l'écran-titre est fourni.

Note sur la couronne 2D : la première version avait trois pointes **fines**. À
18 px, après seuillage, ça donnait une tache dorée informe — en pixel-art, un
trait de moins de 2 px ne survit pas. La version livrée a un socle épais et des
pointes larges. C'est laid en vectoriel, c'est net à l'écran.
