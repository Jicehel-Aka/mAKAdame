/*
===============================================================================
  app_main.cpp — Point d'entrée (mAKAdames, Gamebuino AKA)
-------------------------------------------------------------------------------
  RÉPARTITION DES TÂCHES — c'est le point délicat, et la première version était
  fausse.

    CPU 0                                  CPU 1
    -----------------------------------    ----------------------------
    SysTask   prio 6   toutes les 10 ms    DamesTask  prio 5   30 fps
      -> SEUL propriétaire de g_core.pool()   -> entrées (lecture du cache)
      -> recalibrage joystick                 -> logique
      -> combo RUN+MENU                       -> rendu 2D / 3D
    AudioTask prio 5   toutes les 2 ms
    AiTask    prio 4   recherche d'échecs

  Pourquoi SysTask doit être AU-DESSUS de l'IA (6 > 4) : au niveau Maître, la
  recherche occupe le CPU 0 pendant 3,5 secondes d'affilée. Dans la première
  version, la lecture des boutons vivait dans la boucle idle d'app_main
  (priorité 1) : elle était purement et simplement affamée pendant tout ce
  temps. Plus de boutons, et le combo de retour au loader ne répondait plus.

  Pourquoi un propriétaire UNIQUE du matériel : g_core.pool() lit le bus I2C et
  l'ADC, qui ne sont pas protégés contre les accès concurrents. L'appeler depuis
  deux tâches — ce que faisait la première version — est une course qui plante.
  Elle explosait franchement au recalibrage du joystick (2000 lectures ADC).

  app_main n'a donc plus rien à faire : il lance tout, puis se met en sommeil.
===============================================================================
*/
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "gb_core.h"
#include "core/input.h"
#include "core/audio.h"
#include "tasks/task_system.h"
#include "tasks/task_dames.h"

#include <esp_heap_caps.h>

gb_core g_core;

static void print_memory(const char* when) {
    printf("[mAKAdames] %-14s SRAM libre %7u o (plus gros bloc %6u) | "
           "PSRAM libre %8u o\n",
           when,
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

extern "C" void app_main(void) {
    printf("\n===============================================\n");
    printf("  mAKAdames - Dames internationales 10x10 pour Gamebuino AKA\n");
    printf("===============================================\n\n");

    g_core.init();
    print_memory("apres core");

    core::audio_init();

    // Calibrage initial du joystick. On le fait ICI, avant de lancer la moindre
    // tâche : on est encore seul sur l'ADC, donc aucune course possible. Le
    // joystick est supposé au repos au démarrage.
    core::input_service();          // un premier tour pour réveiller le bus
    core::input_request_calibration();
    core::input_service();          // exécute la demande, seul au monde

    print_memory("apres audio");

    // --- CPU 0 : matériel, priorité AU-DESSUS de l'IA ------------------------
    xTaskCreatePinnedToCore(tasks::task_system, "SysTask", 4096, nullptr, 6, nullptr, 0);

    // --- CPU 1 : jeu et rendu ------------------------------------------------
    // 12 Ko de pile : la recherche ne met plus rien de volumineux sur la pile
    // (arène en PSRAM), mais le rendu 3D et les MoveList de l'IHM en consomment
    // quelques kilo-octets. On garde de la marge.
    xTaskCreatePinnedToCore(tasks::task_dames,  "DamesTask", 12288, nullptr, 5, nullptr, 1);

    printf("[mAKAdames] Taches lancees. RUN+MENU (500 ms) = retour au loader.\n\n");

    // app_main n'a plus rien à faire : plus aucun accès matériel ici, sinon on
    // recréerait exactement la course qu'on vient de supprimer.
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        print_memory("en marche");
    }
}
