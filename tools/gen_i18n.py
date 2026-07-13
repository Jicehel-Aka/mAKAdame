#!/usr/bin/env python3
"""
 gen_i18n.py — Genere la table des chaines traduites (mAKAdames)

 Cinq langues latines : francais, anglais, allemand, espagnol, italien.
 (Pas de japonais : les kanji sont physiquement illisibles en 8x8. Il faudrait une
 police 12x12 et un nouveau moteur de texte — c'est un autre projet.)

 Les chaines sont ecrites en UTF-8 directement dans ce fichier ; le moteur de
 texte les decode. Les accents ne sont disponibles que sur les MINUSCULES (cf.
 tools/gen_font.py) : les titres en capitales s'ecrivent donc sans accent, ce qui
 est de toute facon l'usage typographique courant.
"""
import os, sys

LANGS = ['fr', 'en', 'de', 'es', 'it']
LANG_NAMES = ['Français', 'English', 'Deutsch', 'Español', 'Italiano']

# id                 fr                          en                        de                          es                          it
S = [
 ('NEW_GAME',       "Nouvelle partie",          "New game",               "Neues Spiel",              "Nueva partida",            "Nuova partita"),
 ('CONTINUE',       "Continuer",                "Continue",               "Fortsetzen",               "Continuar",                "Continua"),
 ('OPTIONS',        "Options",                  "Options",                "Optionen",                 "Opciones",                 "Opzioni"),
 ('QUIT',           "Quitter",                  "Quit",                   "Beenden",                  "Salir",                    "Esci"),
 ('PRESS_A',        "Appuyez sur A",            "Press A",                "Drücke A",                 "Pulsa A",                  "Premi A"),

 ('LEVEL',          "NIVEAU",                   "LEVEL",                  "STUFE",                    "NIVEL",                    "LIVELLO"),
 ('LVL_1',          "Débutant",                 "Beginner",               "Anfänger",                 "Principiante",             "Principiante"),
 ('LVL_2',          "Amateur",                  "Amateur",                "Fortgeschritten",          "Aficionado",               "Amatore"),
 ('LVL_3',          "Confirmé",                 "Advanced",               "Erfahren",                 "Avanzado",                 "Esperto"),
 ('LVL_4',          "Maître",                   "Master",                 "Meister",                  "Maestro",                  "Maestro"),

 ('I_PLAY_WHITE',   "Je joue : BLANCS",         "I play: WHITE",          "Ich spiele: WEISS",        "Juego: BLANCAS",           "Gioco: BIANCHI"),
 ('I_PLAY_BLACK',   "Je joue : NOIRS",          "I play: BLACK",          "Ich spiele: SCHWARZ",      "Juego: NEGRAS",            "Gioco: NERI"),

 ('MENU',           "MENU",                     "MENU",                   "MENU",                     "MENU",                     "MENU"),
 ('RESUME',         "Reprendre",                "Resume",                 "Weiter",                   "Reanudar",                 "Riprendi"),
 ('SAVE',           "Sauvegarder",              "Save",                   "Speichern",                "Guardar",                  "Salva"),
 ('MAIN_MENU',      "Menu principal",           "Main menu",              "Hauptmenü",                "Menú principal",           "Menu principale"),

 ('OPT_VIEW',       "Vue",                      "View",                   "Ansicht",                  "Vista",                    "Vista"),
 ('OPT_MUSIC',      "Musique",                  "Music",                  "Musik",                    "Música",                   "Musica"),
 ('OPT_SFX',        "Effets",                   "Effects",                "Effekte",                  "Efectos",                  "Effetti"),
 ('OPT_HELP',       "Aide coups",               "Move hints",             "Zughilfe",                 "Ayuda",                    "Aiuto mosse"),
 ('OPT_VARIANT',    "Variante",                 "Variant",                "Variante",                 "Variante",                 "Variante"),
 ('OPT_LANG',       "Langue",                   "Language",               "Sprache",                  "Idioma",                   "Lingua"),
 ('OPT_CALIB',      "Recalibrer le joystick",   "Recalibrate joystick",   "Joystick kalibrieren",     "Calibrar joystick",        "Calibra joystick"),

 ('VAR_INTL',       "Internationales",          "International",          "International",            "Internacionales",          "Internazionale"),
 ('VAR_ENG',        "Anglaises",                "English",                "Englisch",                 "Inglesas",                 "Inglese"),

 ('YES',            "OUI",                      "YES",                    "JA",                       "SI",                       "SI"),
 ('NO',             "NON",                      "NO",                     "NEIN",                     "NO",                       "NO"),

 ('TURN',           "Trait",                    "Turn",                   "Zug",                      "Turno",                    "Turno"),
 ('WHITE',          "BLANCS",                   "WHITE",                  "WEISS",                    "BLANCAS",                  "BIANCHI"),
 ('BLACK',          "NOIRS",                    "BLACK",                  "SCHWARZ",                  "NEGRAS",                   "NERI"),
 ('THINKING',       "REFLEXION",                "THINKING",               "DENKT",                    "PENSANDO",                 "PENSA"),

 ('EVAL',           "Eval",                     "Eval",                   "Eval",                     "Eval",                     "Eval"),
 ('WHITES',         "Blancs",                   "White",                  "Weiß",                     "Blancas",                  "Bianchi"),
 ('BLACKS',         "Noirs",                    "Black",                  "Schwarz",                   "Negras",                  "Neri"),
 ('LAST',           "Dernier",                  "Last",                   "Letzter",                  "Última",                   "Ultima"),

 # La barre du bas fait 40 caracteres MAXIMUM (320 px / 8 px). La liste complete
 # des commandes en fait 47 : elle ne rentre pas. On l'ALTERNE en deux moities
 # plutot que de la tronquer.
 ('HELP_1',         "A:jouer  B:annul  C:aide  D:defaire",
                    "A:play  B:cancel  C:hint  D:undo",
                    "A:Zug  B:Abbr.  C:Tipp  D:zurück",
                    "A:jugar  B:anular  C:pista  D:deshacer",
                    "A:gioca  B:annulla  C:aiuto  D:annulla"),
 ('HELP_2',         "L1:2D/3D   R1:refaire   MENU:menu",
                    "L1:2D/3D   R1:redo   MENU:menu",
                    "L1:2D/3D   R1:wiederh.   MENU:Menü",
                    "L1:2D/3D   R1:rehacer   MENU:menú",
                    "L1:2D/3D   R1:ripeti   MENU:menu"),
 # Dans un MENU, les boutons ne font pas la meme chose. Afficher l'aide du jeu
 # pendant qu'on navigue dans les options est trompeur — c'est le bug signale.
 ('HELP_MENU',      "A: valider     B: retour",
                    "A: confirm     B: back",
                    "A: bestätigen  B: zurück",
                    "A: aceptar     B: volver",
                    "A: conferma    B: indietro"),
 ('SCREENSHOT',     "Capture d'écran",         "Screenshot",             "Screenshot",               "Captura de pantalla",      "Screenshot"),
 ('QUIT_CONFIRM',   "Quitter le jeu ?",        "Quit the game?",         "Spiel beenden?",           "¿Salir del juego?",        "Uscire dal gioco?"),
 ('MSG_REDONE',     "Coup rejoué",             "Move redone",            "Zug wiederholt",           "Jugada rehecha",           "Mossa ripetuta"),

 ('MUST_CAPTURE',   "PRISE OBLIGATOIRE",        "CAPTURE IS MANDATORY",   "SCHLAGZWANG",              "CAPTURA OBLIGATORIA",      "PRESA OBBLIGATORIA"),
 ('MUST_CAPTURE_MAX', "PRISE OBLIGATOIRE (rafle maximale)",
                      "CAPTURE IS MANDATORY (maximum)",
                      "SCHLAGZWANG (Mehrheitsregel)",
                      "CAPTURA OBLIGATORIA (máxima)",
                      "PRESA OBBLIGATORIA (massima)"),

 ('MSG_RESUMED',    "Partie reprise",           "Game resumed",           "Spiel fortgesetzt",        "Partida reanudada",        "Partita ripresa"),
 ('MSG_BAD_SAVE',   "Sauvegarde illisible",     "Save file unreadable",   "Speicherstand defekt",     "Guardado ilegible",        "Salvataggio illeggibile"),
 ('MSG_GOOD_GAME',  "Bonne partie !",           "Good game!",             "Viel Erfolg!",             "¡Buena partida!",          "Buona partita!"),
 ('MSG_SAVED',      "Partie sauvegardée",       "Game saved",             "Spiel gespeichert",        "Partida guardada",         "Partita salvata"),
 ('MSG_SAVE_FAIL',  "Sauvegarde impossible",    "Save failed",            "Speichern fehlgeschlagen", "Error al guardar",         "Salvataggio fallito"),
 ('MSG_UNDONE',     "Coup annulé",              "Move undone",            "Zug zurückgenommen",       "Jugada anulada",           "Mossa annullata"),
 ('MSG_HINT_WAIT',  "Recherche d'un indice...", "Looking for a hint...",  "Suche einen Tipp...",      "Buscando una pista...",    "Cerco un aiuto..."),
 ('MSG_HINT',       "Indice",                   "Hint",                   "Tipp",                     "Pista",                    "Aiuto"),
 ('MSG_CALIB',      "Ne touchez pas au joystick...",
                    "Do not touch the joystick...",
                    "Joystick nicht berühren...",
                    "No toques el joystick...",
                    "Non toccare il joystick..."),
 ('MSG_ILLEGAL',    "Coup impossible",          "Illegal move",           "Ungültiger Zug",           "Jugada ilegal",            "Mossa illegale"),
 ('MSG_CANT_PLAY',  "Ce pion ne peut pas jouer","This piece cannot move", "Dieser Stein kann nicht",  "Esta pieza no puede",      "Questo pezzo non può"),
 ('MSG_CAP_ELSE',   "Prise obligatoire ailleurs","Must capture elsewhere","Schlagzwang anderswo",     "Captura obligatoria",      "Presa altrove"),
 ('MSG_MULTI',      "RAFLE DE",                 "MULTI-CAPTURE",          "MEHRFACHSCHLAG",           "CAPTURA MÚLTIPLE",         "PRESA MULTIPLA"),
 ('MSG_NO_3D',      "3D indisponible (mémoire)","3D unavailable (memory)","3D nicht verfügbar",       "3D no disponible",         "3D non disponibile"),
 ('MSG_SHOT_FAIL',  "Capture impossible",       "Screenshot failed",      "Screenshot fehlgeschlagen","Captura fallida",          "Screenshot fallito"),

 ('LOST',           "VOUS PERDEZ",              "YOU LOSE",               "DU VERLIERST",             "PIERDES",                  "HAI PERSO"),
 ('WON',            "VOUS GAGNEZ !",            "YOU WIN!",               "DU GEWINNST!",             "¡GANAS!",                  "HAI VINTO!"),
 ('DRAW',           "PARTIE NULLE",             "DRAW",                   "UNENTSCHIEDEN",            "TABLAS",                   "PATTA"),
 ('BLOCKED',        "BLOQUE - VOUS PERDEZ",     "BLOCKED - YOU LOSE",     "BLOCKIERT - VERLOREN",     "BLOQUEADO - PIERDES",      "BLOCCATO - HAI PERSO"),
 ('BACK_TO_MENU',   "Retour au menu",           "Back to menu",           "Zurück zum Menü",          "Volver al menú",           "Torna al menu"),
]


def esc(s):
    return s.replace('\\', '\\\\').replace('"', '\\"')


def main(out):
    os.makedirs(out, exist_ok=True)

    with open(os.path.join(out, 'i18n.h'), 'w', encoding='utf-8') as f:
        f.write("""/*
  i18n.h — Traductions (GENERE par tools/gen_i18n.py, ne pas editer)

  Cinq langues latines. Les chaines sont en UTF-8 ; le moteur de texte les decode
  (cf. core/graphics.cpp) et pioche les accents dans font_accents.h.

  PAS DE JAPONAIS : les kanji sont physiquement illisibles en 8x8 — les traits
  n'y rentrent pas. Il faudrait une police 12x12 et un nouveau moteur de texte.
  Et les accents ne sont disponibles que sur les MINUSCULES (une majuscule occupe
  deja les 8 rangees) : les titres en capitales s'ecrivent donc sans accent.
*/
#pragma once
#include <cstdint>

namespace i18n {

enum Lang : uint8_t {
""")
        for i, l in enumerate(LANGS):
            f.write(f"    LANG_{l.upper()} = {i},\n")
        f.write("    LANG_COUNT\n};\n\nenum StrId : uint16_t {\n")
        for k, *_ in S:
            f.write(f"    STR_{k},\n")
        f.write("    STR_COUNT\n};\n\n")
        f.write("void  set_lang(Lang l);\nLang  lang();\n"
                "const char* T(StrId id);          // chaine dans la langue courante\n"
                "const char* lang_name(Lang l);    // nom de la langue, dans SA langue\n\n"
                "} // namespace i18n\n")

    with open(os.path.join(out, 'i18n.cpp'), 'w', encoding='utf-8') as f:
        f.write('#include "i18n.h"\n\nnamespace i18n {\n\n')
        f.write("static const char* const NAMES[LANG_COUNT] = {\n")
        for n in LANG_NAMES:
            f.write(f'    "{esc(n)}",\n')
        f.write("};\n\n")
        f.write("static const char* const TABLE[LANG_COUNT][STR_COUNT] = {\n")
        for li in range(len(LANGS)):
            f.write(f"    // --- {LANG_NAMES[li]} ---\n    {{\n")
            for row in S:
                f.write(f'        "{esc(row[1 + li])}",\n')
            f.write("    },\n")
        f.write("};\n\n")
        f.write("""static Lang g_lang = LANG_FR;

void set_lang(Lang l) { if (l < LANG_COUNT) g_lang = l; }
Lang lang()           { return g_lang; }

const char* T(StrId id) {
    if (id >= STR_COUNT) return "?";
    return TABLE[g_lang][id];
}

const char* lang_name(Lang l) {
    return (l < LANG_COUNT) ? NAMES[l] : "?";
}

} // namespace i18n
""")
    print(f"genere -> {out}/i18n.{{h,cpp}}  ({len(S)} chaines x {len(LANGS)} langues)")


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'main/game')
