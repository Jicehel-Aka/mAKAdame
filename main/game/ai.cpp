/*
===============================================================================
  ai.cpp — Tâche de recherche (AKA Chess)
===============================================================================
*/
#include "ai.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "gb_core.h"

extern gb_core g_core;

namespace ai {

using namespace dames;

static const char* TAG = "ai";

// La position de travail de l'IA. Une Board fait ~4,3 Ko (dont l'historique des
// clés Zobrist pour la répétition) : trop pour une pile de tâche, donc statique.
static Board          s_board;
static Difficulty     s_diff      = DIFF_AMATEUR;
static bool           s_is_hint   = false;

static volatile bool  s_request   = false;   // le jeu demande une recherche
static volatile bool  s_ready     = false;   // un résultat attend d'être lu
static volatile bool  s_busy      = false;
static volatile bool  s_stop      = false;   // interruption

static SearchResult   s_result;

// L'horloge du moteur : la recherche est portable et ne connaît pas l'ESP-IDF,
// on lui injecte donc la nôtre.
static uint32_t clock_ms() { return g_core.get_millis(); }

static void ai_task(void*) {
    while (true) {
        if (!s_request) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        s_request = false;
        s_busy    = true;
        s_stop    = false;

        SearchResult r;
        if (s_is_hint) r = search_analyze(s_board, 10, 2500, &s_stop);
        else           r = search_best_move(s_board, s_diff, &s_stop);

        s_result = r;
        s_busy   = false;
        s_ready  = true;
    }
}

void init() {
    search_set_clock(clock_ms);
    search_seed((uint32_t)g_core.get_micros() ^ 0xA5A5F00Du);

    // --- 1. Espace de travail de la recherche (~64 Ko) : OBLIGATOIRE ----------
    // Il était auparavant en BSS, donc en SRAM. Intenable : la SRAM ne fait que
    // 512 Ko et le framebuffer en prend déjà 150. En PSRAM, il ne coûte rien.
    const uint32_t ws_bytes = search_workspace_size();
    void* ws = heap_caps_malloc(ws_bytes, MALLOC_CAP_SPIRAM);
    if (!ws) {
        ESP_LOGW(TAG, "PSRAM refusee pour l'espace de travail : repli sur la SRAM");
        ws = heap_caps_malloc(ws_bytes, MALLOC_CAP_INTERNAL);
    }
    if (ws) {
        search_set_workspace(ws);
        ESP_LOGI(TAG, "Espace de travail : %u Ko", (unsigned)(ws_bytes / 1024));
    } else {
        // Le moteur ne plantera pas : il jouera des coups légaux au hasard.
        // Mieux vaut un jeu médiocre qu'une console qui redémarre en boucle.
        ESP_LOGE(TAG, "AUCUNE memoire pour l'espace de travail : IA degradee");
    }

    // --- 2. Table de transposition : optionnelle, on dégrade par paliers ------
    // Sans elle le moteur fonctionne, simplement plus lentement. Inutile donc
    // de tout refuser si les 768 Ko ne passent pas : on redescend.
    static const uint32_t TRY_ENTRIES[] = { 1u << 16, 1u << 14, 1u << 12, 0 };
    for (int i = 0; TRY_ENTRIES[i] != 0; ++i) {
        const uint32_t entries = TRY_ENTRIES[i];
        const size_t   bytes   = (size_t)entries * search_tt_entry_size();
        void* tt = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
        if (tt) {
            search_set_tt(tt, entries);
            ESP_LOGI(TAG, "Table de transposition : %u Ko en PSRAM (%u entrees)",
                     (unsigned)(bytes / 1024), (unsigned)entries);
            break;
        }
        ESP_LOGW(TAG, "PSRAM insuffisante pour %u Ko de table, on reduit",
                 (unsigned)(bytes / 1024));
        if (TRY_ENTRIES[i + 1] == 0) {
            search_set_tt(nullptr, 0);
            ESP_LOGW(TAG, "Recherche sans table de transposition");
        }
    }

    // CPU 0, priorité 4 : le mixeur audio (priorité 5, même cœur) reste
    // prioritaire — il ne consomme que quelques % mais ne doit JAMAIS être
    // retardé, sous peine de craquements. Tout le reste du CPU 0 est pour l'IA.
    // La boucle de jeu, elle, garde le CPU 1 pour rester fluide.
    //
    // Pile : 8 Ko suffisent car la recherche ne met RIEN de volumineux sur la
    // pile (listes de coups en arène statique, cf. chess_search.cpp).
    // 16 Ko de pile, et non 8. La recherche ne met plus rien de volumineux sur la
    // pile (arene en PSRAM, has_capture() sans allocation), mais la RECURSION
    // elle-meme, a 64 plies, consomme quelques kilo-octets de frames. On garde de
    // la marge : un debordement de pile sur une console, c est un redemarrage.
    xTaskCreatePinnedToCore(ai_task, "AiTask", 16384, nullptr, 4, nullptr, 0);
}

void request_move(const Board& b, Difficulty d) {
    if (s_busy) return;
    s_board   = b;              // copie : le jeu peut continuer sans risque
    s_diff    = d;
    s_is_hint = false;
    s_ready   = false;
    s_request = true;
}

void request_hint(const Board& b) {
    if (s_busy) return;
    s_board   = b;
    s_is_hint = true;
    s_ready   = false;
    s_request = true;
}

bool busy() { return s_busy || s_request; }

bool take_result(SearchResult& out, bool* was_hint) {
    if (!s_ready) return false;
    out     = s_result;
    if (was_hint) *was_hint = s_is_hint;
    s_ready = false;
    return true;
}

void abort() {
    s_stop    = true;
    s_request = false;
}

} // namespace ai
