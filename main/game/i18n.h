/*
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
    LANG_FR = 0,
    LANG_EN = 1,
    LANG_DE = 2,
    LANG_ES = 3,
    LANG_IT = 4,
    LANG_COUNT
};

enum StrId : uint16_t {
    STR_NEW_GAME,
    STR_CONTINUE,
    STR_OPTIONS,
    STR_QUIT,
    STR_PRESS_A,
    STR_LEVEL,
    STR_LVL_1,
    STR_LVL_2,
    STR_LVL_3,
    STR_LVL_4,
    STR_I_PLAY_WHITE,
    STR_I_PLAY_BLACK,
    STR_MENU,
    STR_RESUME,
    STR_SAVE,
    STR_MAIN_MENU,
    STR_OPT_VIEW,
    STR_OPT_MUSIC,
    STR_OPT_SFX,
    STR_OPT_HELP,
    STR_OPT_VARIANT,
    STR_OPT_LANG,
    STR_OPT_CALIB,
    STR_VAR_INTL,
    STR_VAR_ENG,
    STR_YES,
    STR_NO,
    STR_TURN,
    STR_WHITE,
    STR_BLACK,
    STR_THINKING,
    STR_EVAL,
    STR_WHITES,
    STR_BLACKS,
    STR_LAST,
    STR_HELP_1,
    STR_HELP_2,
    STR_HELP_MENU,
    STR_SCREENSHOT,
    STR_QUIT_CONFIRM,
    STR_MSG_REDONE,
    STR_MUST_CAPTURE,
    STR_MUST_CAPTURE_MAX,
    STR_MSG_RESUMED,
    STR_MSG_BAD_SAVE,
    STR_MSG_GOOD_GAME,
    STR_MSG_SAVED,
    STR_MSG_SAVE_FAIL,
    STR_MSG_UNDONE,
    STR_MSG_HINT_WAIT,
    STR_MSG_HINT,
    STR_MSG_CALIB,
    STR_MSG_ILLEGAL,
    STR_MSG_CANT_PLAY,
    STR_MSG_CAP_ELSE,
    STR_MSG_MULTI,
    STR_MSG_NO_3D,
    STR_MSG_SHOT_FAIL,
    STR_LOST,
    STR_WON,
    STR_DRAW,
    STR_BLOCKED,
    STR_BACK_TO_MENU,
    STR_COUNT
};

void  set_lang(Lang l);
Lang  lang();
const char* T(StrId id);          // chaine dans la langue courante
const char* lang_name(Lang l);    // nom de la langue, dans SA langue

} // namespace i18n
