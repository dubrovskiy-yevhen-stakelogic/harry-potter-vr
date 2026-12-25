# Headless playthrough simulator. Included from
# src/quest/CMakeLists.txt; keeps the shared target list untouched.
add_library(hpvr_quest_playthrough STATIC
    src/quest_playthrough_sim.cpp
    src/quest_playthrough_routes.cpp
    src/quest_playthrough_inc_b.cpp  # map 7
    src/quest_playthrough_map8.cpp   # map 8
    src/quest_playthrough_remchase.cpp  # map 9
    src/quest_playthrough_map10.cpp  # map 10
    src/quest_playthrough_fire2.cpp  # map 11
    src/quest_playthrough_fire1.cpp  # map 12
    src/quest_playthrough_quid1.cpp  # map 13 runtime plug-in
    src/quest_playthrough_lev3_intro.cpp  # map 14
    src/quest_playthrough_lev3_lumos.cpp  # map 15
    src/quest_playthrough_map16.cpp  # map 16
    src/quest_playthrough_dungeon.cpp  # dungeon::Runtime gameplay controller (map 17)
    src/quest_playthrough_dungeonb.cpp  # map 18
    src/quest_playthrough_map19.cpp  # map 19
    src/quest_playthrough_troll.cpp  # map 20
    src/quest_playthrough_lev3_quid2.cpp  # map 21
    src/quest_playthrough_map22.cpp  # map 22
    src/quest_playthrough_sneak2.cpp  # map 23
    src/quest_playthrough_fluffy.cpp  # map 24
    src/quest_playthrough_map25.cpp  # map 25
    src/quest_playthrough_lev5_flykeys.cpp  # map 26
    src/quest_playthrough_chess.cpp  # map 27
    src/quest_playthrough_lev5_final.cpp  # map 28
    src/quest_playthrough_snapes_office.cpp  # map 29
    src/quest_playthrough_proofs.cpp  # controller proofs for maps 2, 4, 6, 14, 16
    src/quest_playthrough_saves.cpp  # checkpoint coverage driver
)
target_link_libraries(hpvr_quest_playthrough PUBLIC hpvr_quest_lifecycle)
if(MSVC)
    target_compile_options(hpvr_quest_playthrough PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(hpvr_quest_playthrough PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

if(BUILD_TESTING AND NOT ANDROID)
    add_executable(hpvr_quest_playthrough_sim tools/quest_playthrough_sim.cpp)
    target_link_libraries(hpvr_quest_playthrough_sim PRIVATE hpvr_quest_playthrough)
    add_executable(hpvr_quest_playthrough_sim_tests tests/quest_playthrough_sim_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_sim_tests PRIVATE hpvr_quest_playthrough)
    # Portable checks; with an owned install the test also drives maps 0-6:
    #   hpvr_quest_playthrough_sim_tests "C:\Program Files\HP"
    add_test(NAME hpvr_quest_playthrough_sim_tests COMMAND hpvr_quest_playthrough_sim_tests)
    # Lev2_Inc_B plug-in; with an owned install (argument or HPVR_TEST_HP1_DATA_ROOT)
    # it drives map 7 through its shipped controllers to TriggerChangeLevel1.
    add_executable(hpvr_quest_playthrough_map7_tests tests/quest_playthrough_map7_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map7_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map7_tests COMMAND hpvr_quest_playthrough_map7_tests)
    # Lev2_HogFront_2 plug-in; with an owned install it drives map 8 to its exit.
    add_executable(hpvr_quest_playthrough_map8_tests tests/quest_playthrough_map8_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map8_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map8_tests COMMAND hpvr_quest_playthrough_map8_tests)
    # Lev2_HogFront_3 plug-in; with an owned install it drives map 10 to its exit.
    add_executable(hpvr_quest_playthrough_map10_tests tests/quest_playthrough_map10_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map10_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map10_tests COMMAND hpvr_quest_playthrough_map10_tests)
    # Lev2_fire1 plug-in with the fire1::Level session runtime.
    add_executable(hpvr_quest_playthrough_map12_tests tests/quest_playthrough_map12_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map12_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map12_tests COMMAND hpvr_quest_playthrough_map12_tests)
    # Lev3_Lumos plug-in through lumos::Director.
    add_executable(hpvr_quest_playthrough_lev3_lumos_tests tests/quest_playthrough_lev3_lumos_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_lev3_lumos_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_lev3_lumos_tests COMMAND hpvr_quest_playthrough_lev3_lumos_tests)
    if(EXISTS "C:/Program Files/HP/Maps/Lev3_Lumos.unr")
        add_test(NAME hpvr_quest_playthrough_lev3_lumos_owned_tests
            COMMAND hpvr_quest_playthrough_lev3_lumos_tests "C:/Program Files/HP")
    endif()
    # Lev3_PreDungeon route proof and map-controller cross-checks
    # (owned run with HPVR_TEST_HP1_DATA_ROOT or an install argument).
    add_executable(hpvr_quest_playthrough_map16_tests tests/quest_playthrough_map16_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map16_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map16_tests COMMAND hpvr_quest_playthrough_map16_tests)
    # Lev3_DungeonB (map 18) route proof with dungeonb::Director as the tick controller.
    add_executable(hpvr_quest_playthrough_map18_tests tests/quest_playthrough_map18_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map18_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map18_tests COMMAND hpvr_quest_playthrough_map18_tests)
    # Lev3_PreTroll route + troll::PreTrollGate over the sim trace.
    add_executable(hpvr_quest_playthrough_map19_tests tests/quest_playthrough_map19_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map19_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map19_tests COMMAND hpvr_quest_playthrough_map19_tests)
    # Lev3_Quid2 (map 21) plug-in.
    add_executable(hpvr_quest_playthrough_lev3_quid2_tests tests/quest_playthrough_lev3_quid2_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_lev3_quid2_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_lev3_quid2_tests COMMAND hpvr_quest_playthrough_lev3_quid2_tests)
    # Lev4_Sneak (map 22) route proof and map-controller cross-checks.
    add_executable(hpvr_quest_playthrough_map22_tests tests/quest_playthrough_map22_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map22_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map22_tests COMMAND hpvr_quest_playthrough_map22_tests)
    # Lev5_fluffy (map 24) route with the fluffy_level controller.
    add_executable(hpvr_quest_playthrough_fluffy_tests tests/quest_playthrough_fluffy_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_fluffy_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_fluffy_tests COMMAND hpvr_quest_playthrough_fluffy_tests)
    # Lev5_Snare (map 25) through snare::SnareRoom.
    add_executable(hpvr_quest_playthrough_map25_tests tests/quest_playthrough_map25_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map25_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map25_tests COMMAND hpvr_quest_playthrough_map25_tests)
    # Map 26 Lev5_FlyKeys route, explorer and the real flykeys controller won end to end.
    # controller proofs behind the dispatch steps of maps 2, 4, 6, 9, 14 and 16
    # (owned run with HPVR_TEST_HP1_DATA_ROOT or an install argument).
    add_executable(hpvr_quest_playthrough_proofs_tests tests/quest_playthrough_proofs_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_proofs_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_proofs_tests COMMAND hpvr_quest_playthrough_proofs_tests)
    add_executable(hpvr_quest_playthrough_lev5_flykeys_tests tests/quest_playthrough_lev5_flykeys_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_lev5_flykeys_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_lev5_flykeys_tests COMMAND hpvr_quest_playthrough_lev5_flykeys_tests)
    # Map 27 Lev5_Chess (owned part with HPVR_TEST_HP1_DATA_ROOT or an install argument).
    add_executable(hpvr_quest_playthrough_map27_tests tests/quest_playthrough_map27_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_map27_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_map27_tests COMMAND hpvr_quest_playthrough_map27_tests)
    # Map 28 Lev5_Final route driven by the real finale controllers.
    add_executable(hpvr_quest_playthrough_lev5_final_tests tests/quest_playthrough_lev5_final_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_lev5_final_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_lev5_final_tests COMMAND hpvr_quest_playthrough_lev5_final_tests)
    # Map 29 Snapes_Office: ending module, scene glue, end-game front end, plug-in.
    add_executable(hpvr_quest_snapes_office_tests tests/quest_snapes_office_tests.cpp)
    target_link_libraries(hpvr_quest_snapes_office_tests PRIVATE hpvr_quest_playthrough)
    if(MSVC)
        target_compile_options(hpvr_quest_snapes_office_tests PRIVATE /bigobj)
    endif()
    add_test(NAME hpvr_quest_snapes_office_tests COMMAND hpvr_quest_snapes_office_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Snapes_Office.unr")
        add_test(NAME hpvr_quest_snapes_office_owned_tests COMMAND hpvr_quest_snapes_office_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # Quest 3 budget at the worst simulator-route point (tool; needs private cooks).
    add_executable(hpvr_quest_perf_budget tools/quest_perf_budget.cpp)
    target_link_libraries(hpvr_quest_perf_budget PRIVATE hpvr_quest_playthrough)
    if(EXISTS "C:/Program Files/HP/Maps/Lev5_fluffy.unr")
        add_test(NAME hpvr_quest_playthrough_fluffy_owned_tests
                 COMMAND hpvr_quest_playthrough_fluffy_tests "C:/Program Files/HP")
    endif()
    # Checkpoint coverage: portable checks, then (owned install) one
    # entry per campaign map 6-28 that saves at every checkpoint of its route,
    # restores and finishes it, plus the travel-inventory chain over 6-28.
    add_executable(hpvr_quest_playthrough_saves_tests tests/quest_playthrough_saves_tests.cpp)
    target_link_libraries(hpvr_quest_playthrough_saves_tests PRIVATE hpvr_quest_playthrough)
    add_test(NAME hpvr_quest_playthrough_saves_tests COMMAND hpvr_quest_playthrough_saves_tests --portable)
    set(hpvr_saves_root "$ENV{HPVR_TEST_HP1_DATA_ROOT}")
    if(NOT hpvr_saves_root AND EXISTS "C:/Program Files/HP/Maps/Lev2_Inc_A.unr")
        set(hpvr_saves_root "C:/Program Files/HP")
    endif()
    if(hpvr_saves_root AND EXISTS "${hpvr_saves_root}/Maps/Lev2_Inc_A.unr")
        foreach(hpvr_saves_map RANGE 6 28)
            add_test(NAME hpvr_quest_playthrough_saves_map${hpvr_saves_map}_owned
                     COMMAND hpvr_quest_playthrough_saves_tests "${hpvr_saves_root}" --map ${hpvr_saves_map})
        endforeach()
        add_test(NAME hpvr_quest_playthrough_saves_chain_owned
                 COMMAND hpvr_quest_playthrough_saves_tests "${hpvr_saves_root}" --chain)
    endif()
endif()
