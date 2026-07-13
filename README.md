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

## Validation

Rien n'a été jugé « à l'œil ». Tout est vérifié en natif, sur PC, avant tout
flashage.

### perft — les deux variantes, contre les valeurs publiées

```bash
g++ -O2 -std=c++17 -o test/perft test/perft.cpp main/game/draughts_board.cpp
./test/perft
```

| Profondeur | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| **Internationales** | 9 | 81 | 658 | 4 265 | 27 117 | 167 140 | 1 049 442 | **6 483 961** |
| **Anglaises** | 7 | 49 | 302 | 1 469 | 7 361 | 36 768 | 179 740 | **845 931** |

**8/8 exacts des deux côtés**, réversibilité make/unmake comprise. Un seul chiffre
faux = une règle fausse.

### …mais perft ne suffit PAS

Depuis la position de départ, **la première dame n'apparaît pas avant le coup
11**. `perft(8)` ne teste donc **aucune règle de la dame**. C'est exactement le
genre de faux sentiment de sécurité qui coule un projet.

D'où `test/rules.cpp`, sur des positions construites à la main dont la réponse
est calculable :

```bash
g++ -O2 -std=c++17 -o test/rules test/rules.cpp main/game/draughts_board.cpp
./test/rules
```

- Dame seule en 28 → **17 coups** (4+5+4+4, les quatre diagonales)
- Dame en 46 prenant le pion 41 → **8 arrivées** possibles (prise à distance)
- Deux prises disponibles → **un seul coup légal** (rafle maximale)
- **Promotion** : même pion, même départ — il **promeut** s'il s'arrête sur la
  dernière rangée (`11x2`), il **ne promeut pas** s'il la traverse (`11x13`)
- **Coup turc** : la dame trouve **3 prises, et non 4** — le pion déjà capturé
  bloque son retour
- Pion **bloqué** → défaite (pas de pat nul)

Et les **quatre règles inversées** de la variante anglaise, chacune vérifiée :

- dame **non volante** → 4 coups depuis le centre (et non une douzaine)
- pion qui **ne capture qu'en avant** → un pion adverse *derrière* n'est pas pris
- **rafle non maximale** → une prise simple *et* une prise double coexistent, et
  **les deux sont légales** (aux internationales, la simple serait éliminée)
- **promotion qui arrête le coup** → le pion promeut au lieu de poursuivre

### Moteur et niveaux

```bash
g++ -O2 -std=c++17 -o test/bench test/bench.cpp \
    main/game/draughts_board.cpp main/game/draughts_eval.cpp main/game/draughts_search.cpp
./test/bench
```

Tournoi auto-joué, **120 parties** : **0 % → 25 % → 40 % → 68 % → 80 % → 88 %**.

---

## Le bug qui envoyait la console au loader

**Symptôme :** appuyer sur **C** (indice) faisait redémarrer la console sur le
loader. Aux niveaux bas, tout allait bien.

**Cause :** `Board::has_capture()` construisait une `MoveList` complète pour ne
regarder que son compteur. Une `MoveList` pèse **4 104 octets**. Et cette fonction
est appelée à **chaque nœud** de la recherche (extension de rafle, entrée de
quiescence). La tâche IA n'a que **8 Ko de pile**.

À profondeur 2-4 (niveaux bas), ça passait de justesse. L'indice cherche à
**profondeur 10** : débordement de pile → panique → redémarrage → loader.

**Sur PC, avec 8 Mo de pile, rien ne se voyait.** C'est le même piège que sur AKA
Chess (les `MoveList` sur la pile de `negamax`), et je l'ai réintroduit ailleurs.

**Correctif :** `has_capture()` cherche la *première* prise et sort. Zéro
allocation, zéro pile. Et la pile de la tâche IA passe de 8 à 16 Ko.

---

## Le bug de navigation

La flèche gauche déplaçait le curseur **en bas à gauche**, et en bas de plateau on
ne pouvait plus aller à gauche du tout.

**Cause :** je raisonnais en cases de l'échiquier. Or, sur un damier, deux cases
jouables voisines sur la **même ligne** sont distantes de **deux colonnes** — une
case claire les sépare. « Une colonne à gauche » tombe donc sur une case claire,
et mon code « rattrapait » en descendant d'une ligne.

**Correctif :** les cases jouables forment **une grille à elles seules** (5 colonnes
par ligne en 10×10, 4 en 8×8). On navigue dans *cette* grille : gauche/droite =
±1 colonne jouable (soit deux colonnes à l'écran, c'est-à-dire bien « le pion juste
à gauche »), haut/bas = ±1 ligne.

---

## Le bug de conception le plus intéressant

**Symptôme :** le tournoi disait « Maître n'est pas plus fort qu'Expert ».
Premier réflexe : accuser le test (2 parties par paire, c'est peu). Vérification
par **match direct sur 16 parties** : **8,0 / 16. Exactement 50 %.** Les deux
niveaux étaient *réellement* de même force.

**Cause :** j'ai mesuré la profondeur réellement atteinte.

| Niveau | Plafond annoncé | **Réellement atteint** |
|---|---|---|
| Expert | 11 | **10** (coupé par le chronomètre) |
| Maître | 14 | **11** (coupé par le chronomètre) |

Les plafonds de profondeur étaient **décoratifs : jamais atteints**. Les deux
niveaux étaient limités par le *temps*, pas par la profondeur — un seul ply
d'écart.

**Et c'était pire sur la console.** Le S3 est ~30× plus lent qu'un x86 : la
profondeur 8 y coûte ~7,5 s. Difficile, Expert et Maître s'y seraient **tous
écrasés autour de la profondeur 6-7**. Toute la moitié haute de l'échelle se
serait effondrée *sur le vrai matériel*, sans que rien ne le signale — puisque
les tests tournent sur PC.

**Correctif :** la séparation des niveaux ne doit **pas dépendre de la puissance
de calcul**, sinon elle change avec le matériel. Expert conserve donc un bruit
d'évaluation résiduel (10 centièmes de pion) : il joue *presque* parfaitement,
hésitant parfois entre deux coups quasi équivalents. Maître, lui, ne se trompe
jamais dans les limites de ce qu'il voit. L'écart est identique sur PC et sur la
console — mesuré : **62,5 %** en match direct.

---

## Niveaux — quatre, et pas six

L'échelle à six crans avait deux gouffres en bas (100-0 et 100-0) : deux niveaux
pour rien. Quatre paliers bien espacés valent mieux.

| Niveau | Profondeur | Temps | Bruit | Gaffe |
|---|---|---|---|---|
| Débutant | 2 | 300 ms | ±140 | 30 % |
| Amateur | 4 | 600 ms | ±50 | 10 % |
| Confirmé | 7 | 1500 ms | ±15 | 2 % |
| Maître | 14 | 4000 ms | — | — |

Écarts **mesurés** entre niveaux voisins (20 parties chacun) :

| Paire | Score du plus fort | Écart |
|---|---|---|
| Amateur vs Débutant | 90,0 % | ~+382 Elo |
| Confirmé vs Amateur | 92,5 % | ~+436 Elo |
| Maître vs Confirmé | 90,0 % | ~+382 Elo |

Trois marches régulières d'environ 400 Elo. Chaque niveau se *sent*.

La **gaffe** rend les premiers niveaux réellement battables : le moteur choisit
franchement au hasard. Aux dames, c'est même plus honnête qu'aux échecs — la
prise étant obligatoire, un « coup au hasard » reste toujours un coup plausible.
C'est exactement l'erreur d'un débutant.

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

**Pas de japonais.** Les kanji sont *physiquement* illisibles en 8×8 : les traits
n'y rentrent pas. Il faudrait une police 12×12 et un nouveau moteur de texte — et
une police CJK sous licence, exactement la dépendance qu'on évite depuis le début.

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
