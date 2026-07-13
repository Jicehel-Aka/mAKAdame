/*
===============================================================================
  save.cpp — Sauvegarde sur carte SD (AKA Chess)
===============================================================================
*/
#include "save.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "esp_log.h"

namespace save {

using namespace dames;

static const char* TAG  = "save";
static const char* kDir = "/sdcard/MAKADAME";
static const char* kCfg = "/sdcard/MAKADAME/CFG.DAT";
static const char* kGam = "/sdcard/MAKADAME/GAME.DAT";

constexpr uint32_t MAGIC_CFG  = 0x4D444347u;   // "ACFG"
constexpr uint32_t MAGIC_GAME = 0x4D44474du;   // "ACGM"
constexpr uint16_t VERSION    = 1;

bool ensure_dir() {
    // mkdir échoue si le dossier existe déjà : ce n'est pas une erreur, on
    // vérifie donc l'existence plutôt que le code de retour.
    struct stat st;
    if (stat(kDir, &st) == 0) return true;
    if (mkdir(kDir, 0777) == 0) return true;
    return stat(kDir, &st) == 0;
}

// -----------------------------------------------------------------------------
// Réglages
// -----------------------------------------------------------------------------
struct CfgFile {
    uint32_t magic;
    uint16_t version;
    Config   cfg;
};

bool config_save(const Config& cfg) {
    if (!ensure_dir()) return false;
    FILE* f = fopen(kCfg, "wb");
    if (!f) { ESP_LOGW(TAG, "ecriture CFG.DAT impossible"); return false; }

    CfgFile cf { MAGIC_CFG, VERSION, cfg };
    const bool ok = fwrite(&cf, sizeof(cf), 1, f) == 1;
    fclose(f);
    return ok;
}

bool config_load(Config& cfg) {
    FILE* f = fopen(kCfg, "rb");
    if (!f) return false;

    CfgFile cf {};
    const bool ok = fread(&cf, sizeof(cf), 1, f) == 1;
    fclose(f);

    if (!ok || cf.magic != MAGIC_CFG || cf.version != VERSION) return false;
    cfg = cf.cfg;

    // Garde-fou : un fichier corrompu ne doit pas produire un niveau inexistant
    // (index hors bornes = plantage à la première recherche).
    if (cfg.difficulty >= DIFF_COUNT) cfg.difficulty = DIFF_AMATEUR;
    if (cfg.music_vol > 100) cfg.music_vol = 34;
    if (cfg.sfx_vol   > 100) cfg.sfx_vol   = 85;
    return true;
}

// -----------------------------------------------------------------------------
// Partie
// -----------------------------------------------------------------------------
struct GameHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t move_count;
    Config   cfg;
    // 192 octets, et non 96 comme pour les echecs : la FEN des dames est bien
    // plus longue (114 caracteres rien que pour la position de depart, contre 60
    // aux echecs). Avec 96, elle etait TRONQUEE a l'ecriture, set_fen echouait a
    // la relecture, et "Continuer" ne fonctionnait jamais. Bug silencieux :
    // invisible tant qu'on ne recharge pas une partie.
    char     start_fen[192];
};

bool game_save(const Board& start, const Move* moves, int count, const Config& cfg) {
    if (!ensure_dir()) return false;
    if (count > MAX_SAVED_MOVES) count = MAX_SAVED_MOVES;

    GameHeader h {};
    h.magic      = MAGIC_GAME;
    h.version    = VERSION;
    h.move_count = (uint16_t)count;
    h.cfg        = cfg;
    start.to_fen(h.start_fen, sizeof(h.start_fen));

    FILE* f = fopen(kGam, "wb");
    if (!f) { ESP_LOGW(TAG, "ecriture GAME.DAT impossible"); return false; }

    bool ok = fwrite(&h, sizeof(h), 1, f) == 1;
    if (ok && count > 0)
        ok = (int)fwrite(moves, sizeof(Move), count, f) == count;
    fclose(f);

    if (!ok) ESP_LOGW(TAG, "sauvegarde incomplete");
    return ok;
}

bool game_load(Board& out, Move* moves, int& count, Config& cfg) {
    FILE* f = fopen(kGam, "rb");
    if (!f) return false;

    GameHeader h {};
    if (fread(&h, sizeof(h), 1, f) != 1) { fclose(f); return false; }
    if (h.magic != MAGIC_GAME || h.version != VERSION) { fclose(f); return false; }
    if (h.move_count > MAX_SAVED_MOVES)               { fclose(f); return false; }

    h.start_fen[sizeof(h.start_fen) - 1] = '\0';
    if (!out.set_fen(h.start_fen)) { fclose(f); return false; }

    count = h.move_count;
    if (count > 0 && (int)fread(moves, sizeof(Move), count, f) != count) {
        fclose(f);
        return false;
    }
    fclose(f);

    cfg = h.cfg;
    if (cfg.difficulty >= DIFF_COUNT) cfg.difficulty = DIFF_AMATEUR;

    // Rejoue les coups : c'est ce qui reconstruit l'historique Zobrist, donc la
    // détection de répétition. Si un coup est refusé, le fichier est corrompu —
    // on préfère refuser la partie que charger une position incohérente.
    // On rejoue les coups : c'est ce qui reconstruit l'historique Zobrist, donc
    // la detection de repetition. On VERIFIE au passage que chaque coup est bien
    // legal dans la position courante — un fichier corrompu ne doit pas produire
    // une position incoherente.
    UndoInfo u;
    MoveList legal;
    for (int i = 0; i < count; ++i) {
        out.generate_moves(legal);
        bool ok = false;
        for (int k = 0; k < legal.count; ++k)
            if (legal[k] == moves[i]) { ok = true; break; }
        if (!ok) {
            ESP_LOGW(TAG, "GAME.DAT corrompu (coup %d illegal)", i);
            return false;
        }
        out.make_move(moves[i], u);
    }
    return true;
}

bool game_exists() {
    FILE* f = fopen(kGam, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

void game_delete() { remove(kGam); }

} // namespace save
