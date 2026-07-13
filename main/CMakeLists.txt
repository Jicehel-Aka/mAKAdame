idf_component_register(
    SRCS
        app_main.cpp

        core/graphics.cpp
        core/input.cpp
        core/audio.cpp

        game/draughts_board.cpp
        game/draughts_eval.cpp
        game/draughts_search.cpp
        game/draughts3d.cpp
        game/draughts_game.cpp
        game/ai.cpp
        game/save.cpp
        game/i18n.cpp

        tasks/task_dames.cpp
        tasks/task_system.cpp

        assets/gfx/draughts_pieces.cpp
        assets/gfx/font_accents.cpp

    INCLUDE_DIRS
        .
        core
        game
        tasks
        assets/gfx

    # Ecran-titre embarque en binaire brut (BGR565, 153 600 octets) plutot qu'en
    # tableau C : un tableau ferait ~1,2 Mo de source.
    EMBED_FILES
        assets/title.bin

    # RAPPEL : les composants vont dans REQUIRES, PAS dans INCLUDE_DIRS.
    REQUIRES
        gamebuino
        nvs_flash
        app_update
        esp_partition
        esp_system
        fatfs
)
