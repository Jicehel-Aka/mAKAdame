/*
===============================================================================
  task_dames.cpp — Boucle principale du jeu (mAKAdames)
-------------------------------------------------------------------------------
  Cadence fixe à 30 fps via vTaskDelayUntil. Pourquoi 30 et pas 60 :

    - le framebuffer est unique (ZERO_BUFFER_PSRAM), donc TOUT est redessiné à
      chaque image, y compris les ~2400 triangles du rendu 3D ;
    - un jeu d'échecs n'a rien qui bouge vite. 30 fps, c'est déjà du luxe, et ça
      laisse du CPU 1 disponible plutôt que de le brûler pour rien.

  La tâche tourne sur le CPU 1. L'IA et le mixeur audio sont sur le CPU 0 : la
  console reste donc parfaitement fluide même quand le moteur réfléchit
  plusieurs secondes.
===============================================================================
*/
#include "task_dames.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "gb_core.h"
#include "../core/graphics.h"
#include "../core/input.h"
#include "../game/draughts_game.h"
#include "../game/ai.h"

extern gb_core g_core;

namespace tasks {

constexpr int TARGET_FPS  = 30;
constexpr int FRAME_MS    = 1000 / TARGET_FPS;

void task_dames(void*) {
    core::graphics_init();
    ai::init();
    game::init();

    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        const uint32_t now = g_core.get_millis();

        core::input_poll(now);
        game::update(now);
        game::draw();

        // SANS CET APPEL, L'ÉCRAN RESTE NOIR. Le framebuffer n'est transféré à
        // la dalle que par graphics_present() (= g_gfx.update()). C'est
        // exactement le piège qui a déjà coûté une session de debug sur un
        // autre projet AKA : tout le code de rendu est juste, mais rien ne
        // s'affiche.
        core::graphics_present();

        if (game::wants_exit()) {
            // Le retour au loader est géré dans app_main (combo RUN+MENU). Ici,
            // on se contente de rendre la main : la boucle idle prend le relais.
            vTaskDelay(pdMS_TO_TICKS(100));
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(FRAME_MS));
    }
}

} // namespace tasks
