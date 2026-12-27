add_library(hpvr_quest_lifecycle STATIC
    src/quest_gesture.cpp
    src/quest_creature_director.cpp
    src/quest_snare_room.cpp
    src/quest_fire2.cpp
    src/quest_frontend.cpp
    src/quest_vr_menu.cpp
    src/quest_vr_panel.cpp
    src/quest_lev3_intro.cpp
    src/quest_final_level.cpp
    src/quest_frontend_flow.cpp
    src/quest_snapes_office.cpp
    src/quest_lighting.cpp
    src/quest_lumos.cpp
    src/quest_level_scan.cpp
    src/quest_level_select.cpp
    src/quest_lifecycle.cpp
    src/quest_lumos_challenge.cpp
    src/quest_map_events.cpp
    # Lev2_fire1 gameplay modules
    src/quest_fire_seeds.cpp
    src/quest_boulders.cpp
    src/quest_fire1_fire_crab.cpp
    src/quest_fire1_level.cpp
    src/quest_dungeon.cpp
    src/quest_dungeonb.cpp
    src/quest_fluffy_level.cpp
    src/quest_music_cache.cpp
    src/quest_particle_fx.cpp
    src/quest_world_fx.cpp
    src/quest_predungeon.cpp
    src/quest_sneak_ai.cpp
    src/quest_particle_render.cpp
    src/quest_spell_targets.cpp
    src/quest_view.cpp
    src/quest_world_audio.cpp
    src/quest_effect_mixer.cpp
    # Lev2_Inc_B controllers
    src/quest_tentacula.cpp
    src/quest_spiky_bush.cpp
    src/quest_inc_b.cpp
    src/quest_cutscene_reachability.cpp
    src/quest_hogfront3.cpp
    # troll chapter
    src/quest_troll_chapter.cpp
    # projectile/spawn/mesh-swap presentation
    src/quest_projectile_visuals.cpp
    src/quest_spawn_visuals.cpp
    src/quest_mesh_swap.cpp
    src/quest_ambient_audio_plan.cpp
    src/quest_gameplay_visuals.cpp
    src/quest_pawn_fx.cpp
)

target_include_directories(hpvr_quest_lifecycle PUBLIC include)
target_compile_features(hpvr_quest_lifecycle PUBLIC cxx_std_20)
target_link_libraries(hpvr_quest_lifecycle PUBLIC hpvr_wand)
# Quidditch runtime sources and tests (fenced include).
include(${CMAKE_CURRENT_LIST_DIR}/quidditch.cmake)

if(MSVC)
    target_compile_options(hpvr_quest_lifecycle PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(hpvr_quest_lifecycle PRIVATE
        -Wall -Wextra -Wpedantic -Werror)
endif()

# Campaign release switch: ON ships all 30 maps, OFF only maps 0-5 (quest_maps.h).
# The option always defines HPVR_SHIP_CAMPAIGN to 0 or 1, so the header fallback never
# decides a CMake build. android/app/src/main/cpp/CMakeLists.txt holds the same option
# for the APK (PCVR builds this directory); host tools and players must agree.
option(HPVR_SHIP_CAMPAIGN "Ship the full campaign (maps 6-29 as well as 0-5)" ON)
# Sources compiled into hpvr_quest_lifecycle so far, before any test variant is
# made from them (see hpvr_quest_lifecycle_flipped below).
get_target_property(hpvr_quest_lifecycle_sources hpvr_quest_lifecycle SOURCES)
target_compile_definitions(hpvr_quest_lifecycle PUBLIC HPVR_SHIP_CAMPAIGN=$<BOOL:${HPVR_SHIP_CAMPAIGN}>)

if(BUILD_TESTING AND NOT ANDROID)
    # Both switch states in one ctest run: the release library
    # as configured, plus a copy built with the other HPVR_SHIP_CAMPAIGN value. A
    # test that links the copy sees the flipped campaign table in every source.
    if(HPVR_SHIP_CAMPAIGN)
        set(hpvr_flipped_campaign 0)
    else()
        set(hpvr_flipped_campaign 1)
    endif()
    add_library(hpvr_quest_lifecycle_flipped STATIC ${hpvr_quest_lifecycle_sources})
    target_include_directories(hpvr_quest_lifecycle_flipped PUBLIC include)
    target_compile_features(hpvr_quest_lifecycle_flipped PUBLIC cxx_std_20)
    target_link_libraries(hpvr_quest_lifecycle_flipped PUBLIC hpvr_wand)
    target_compile_definitions(hpvr_quest_lifecycle_flipped PUBLIC HPVR_SHIP_CAMPAIGN=${hpvr_flipped_campaign})
    if(MSVC)
        target_compile_options(hpvr_quest_lifecycle_flipped PRIVATE /W4 /WX /permissive-)
    else()
        target_compile_options(hpvr_quest_lifecycle_flipped PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    foreach(variant IN ITEMS configured flipped)
        set(ship_target hpvr_quest_campaign_ship_${variant}_tests)
        add_executable(${ship_target} tests/quest_campaign_ship_tests.cpp)
        if(variant STREQUAL "configured")
            target_link_libraries(${ship_target} PRIVATE hpvr_quest_lifecycle)
        else()
            target_link_libraries(${ship_target} PRIVATE hpvr_quest_lifecycle_flipped)
        endif()
        if(MSVC)
            target_compile_options(${ship_target} PRIVATE /W4 /WX /permissive-)
        endif()
        add_test(NAME ${ship_target} COMMAND ${ship_target})
    endforeach()
    # The cook tool built on the flipped library: --shipped-maps for both states.
    add_executable(hpvr_quest_prepare_assets_flipped tools/quest_prepare_assets.cpp)
    target_link_libraries(hpvr_quest_prepare_assets_flipped PRIVATE hpvr_quest_lifecycle_flipped)
    target_compile_definitions(hpvr_quest_prepare_assets_flipped PRIVATE HPVR_ENABLE_QUIDDITCH_RUNTIME=1)
    if(MSVC)  # the cook tool (quest_scene.cpp + every verify pass) exceeds the COFF section limit
        target_compile_options(hpvr_quest_prepare_assets_flipped PRIVATE /bigobj)
    endif()
    add_test(NAME hpvr_quest_campaign_shipped_maps_configured COMMAND hpvr_quest_prepare_assets --shipped-maps)
    add_test(NAME hpvr_quest_campaign_shipped_maps_flipped COMMAND hpvr_quest_prepare_assets_flipped --shipped-maps)
    if(HPVR_SHIP_CAMPAIGN)
        set(hpvr_configured_maps "0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29")
        set(hpvr_flipped_maps "0,1,2,3,4,5")
    else()
        set(hpvr_configured_maps "0,1,2,3,4,5")
        set(hpvr_flipped_maps "0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29")
    endif()
    set_tests_properties(hpvr_quest_campaign_shipped_maps_configured PROPERTIES PASS_REGULAR_EXPRESSION "SHIPPED_MAPS=${hpvr_configured_maps}\n")
    set_tests_properties(hpvr_quest_campaign_shipped_maps_flipped PROPERTIES PASS_REGULAR_EXPRESSION "SHIPPED_MAPS=${hpvr_flipped_maps}\n")
    # Lev2_Inc_B tests (inc_b also takes the owned install root as argv[1])
    foreach(test_name IN ITEMS tentacula spiky_bush inc_b inc_b_scene)
        add_executable(hpvr_quest_${test_name}_tests tests/quest_${test_name}_tests.cpp)
        target_link_libraries(hpvr_quest_${test_name}_tests PRIVATE hpvr_quest_lifecycle)
        add_test(NAME hpvr_quest_${test_name}_tests COMMAND hpvr_quest_${test_name}_tests)
    endforeach()
    # Lev2_Inc_B against retail (NoThorns wither draws, 36 creature cues).
    add_executable(hpvr_quest_inc_b_fidelity_tests tests/quest_inc_b_fidelity_tests.cpp)
    target_link_libraries(hpvr_quest_inc_b_fidelity_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_inc_b_fidelity_tests COMMAND hpvr_quest_inc_b_fidelity_tests "")
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev2_Inc_B.unr")
        add_test(NAME hpvr_quest_inc_b_fidelity_owned_tests COMMAND hpvr_quest_inc_b_fidelity_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # Lev5_fluffy: boss, flute and level glue.
    add_executable(hpvr_quest_fluffy_tests tests/quest_fluffy_tests.cpp)
    target_link_libraries(hpvr_quest_fluffy_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_fluffy_tests COMMAND hpvr_quest_fluffy_tests)
    # BlockAll/BlockPlayer volumes, chests on every row, step height, broken sinks.
    add_executable(hpvr_quest_block_volumes_tests tests/quest_block_volumes_tests.cpp)
    target_link_libraries(hpvr_quest_block_volumes_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_block_volumes_tests COMMAND hpvr_quest_block_volumes_tests)
    if(EXISTS "C:/Program Files/HP/Maps/Lev2_HogFront.unr")
        add_test(NAME hpvr_quest_block_volumes_owned_tests COMMAND hpvr_quest_block_volumes_tests "C:/Program Files/HP")
    endif()
    add_executable(hpvr_quest_fluffy_scene_tests tests/quest_fluffy_scene_tests.cpp)
    target_link_libraries(hpvr_quest_fluffy_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_fluffy_scene_tests COMMAND hpvr_quest_fluffy_scene_tests)
    if(EXISTS "C:/Program Files/HP/Maps/Lev5_fluffy.unr")
        add_test(NAME hpvr_quest_fluffy_owned_tests COMMAND hpvr_quest_fluffy_tests "C:/Program Files/HP")
        add_test(NAME hpvr_quest_fluffy_scene_owned_tests COMMAND hpvr_quest_fluffy_scene_tests "C:/Program Files/HP")
    endif()
    # Wizard chess (Lev5_Chess) logic, VR input and presentation.
    add_executable(hpvr_quest_chess_tests tests/quest_chess_tests.cpp)
    target_link_libraries(hpvr_quest_chess_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_chess_tests COMMAND hpvr_quest_chess_tests)
    # Owned-data probe: run manually with the HP install root as argument.
    add_executable(hpvr_quest_chess_map_probe tools/quest_chess_map_probe.cpp)
    target_link_libraries(hpvr_quest_chess_map_probe PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_chess_map_probe COMMAND hpvr_quest_chess_map_probe)
    # Scene glue (quest_chess_scene.inl) and the campaign row; owned run with the HP root.
    add_executable(hpvr_quest_chess_scene_tests tests/quest_chess_scene_tests.cpp)
    target_link_libraries(hpvr_quest_chess_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_chess_scene_tests COMMAND hpvr_quest_chess_scene_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev5_Chess.unr")
        add_test(NAME hpvr_quest_chess_scene_owned_tests COMMAND hpvr_quest_chess_scene_tests "${HPVR_HP1_DATA_ROOT}")
        add_test(NAME hpvr_quest_chess_map_probe_owned COMMAND hpvr_quest_chess_map_probe "${HPVR_HP1_DATA_ROOT}")
    endif()
    # Lev5_Chess against retail (markers, ChessExplo/ChessTrail, Cut*Anim, music, bump line, kill zone).
    add_executable(hpvr_quest_chess_fidelity_tests tests/quest_chess_fidelity_tests.cpp)
    target_link_libraries(hpvr_quest_chess_fidelity_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_chess_fidelity_tests COMMAND hpvr_quest_chess_fidelity_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev5_Chess.unr")
        add_test(NAME hpvr_quest_chess_fidelity_owned_tests COMMAND hpvr_quest_chess_fidelity_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    foreach(chess_target IN ITEMS hpvr_quest_chess_tests hpvr_quest_chess_map_probe)
        if(MSVC)
            target_compile_options(${chess_target} PRIVATE /W4 /WX /permissive-)
        else()
            target_compile_options(${chess_target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
        endif()
    endforeach()
    # map-generic mover/ambient/music/SpecialEvent audio.
    add_executable(hpvr_quest_world_audio_tests tests/quest_world_audio_tests.cpp)
    target_link_libraries(hpvr_quest_world_audio_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_world_audio_tests COMMAND hpvr_quest_world_audio_tests)
    add_executable(hpvr_quest_world_audio_scene_tests tests/quest_world_audio_scene_tests.cpp)
    target_link_libraries(hpvr_quest_world_audio_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_world_audio_scene_tests COMMAND hpvr_quest_world_audio_scene_tests)
    # pooled effect mixer.
    add_executable(hpvr_quest_effect_mixer_tests tests/quest_effect_mixer_tests.cpp)
    target_link_libraries(hpvr_quest_effect_mixer_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_effect_mixer_tests COMMAND hpvr_quest_effect_mixer_tests)
    add_executable(hpvr_quest_effect_mix_scene_tests tests/quest_effect_mix_scene_tests.cpp)
    target_link_libraries(hpvr_quest_effect_mix_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_effect_mix_scene_tests COMMAND hpvr_quest_effect_mix_scene_tests)
    # Legacy one-shot sources, restore pool clear, Fail/MoveAmbient on authored-cue
    # rows, PCVR world-audio cache plan (owned run when HPVR_OWNED_GAME_ROOT has the maps).
    add_executable(hpvr_quest_effect_sources_tests tests/quest_effect_sources_tests.cpp)
    target_link_libraries(hpvr_quest_effect_sources_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_effect_sources_tests COMMAND hpvr_quest_effect_sources_tests)
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev2_Inc_A.unr")
        add_test(NAME hpvr_quest_effect_sources_owned_tests COMMAND hpvr_quest_effect_sources_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # Portable checks; owned level checks with HPVR_HP1_DATA_ROOT.
    add_executable(hpvr_quest_projectile_visuals_tests tests/quest_projectile_visuals_tests.cpp)
    target_link_libraries(hpvr_quest_projectile_visuals_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_projectile_visuals_tests COMMAND hpvr_quest_projectile_visuals_tests)
    add_executable(hpvr_quest_projectile_visuals_scene_tests tests/quest_projectile_visuals_scene_tests.cpp)
    target_link_libraries(hpvr_quest_projectile_visuals_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_projectile_visuals_scene_tests COMMAND hpvr_quest_projectile_visuals_scene_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev2_fire1.unr")
        add_test(NAME hpvr_quest_projectile_visuals_owned_tests
                 COMMAND hpvr_quest_projectile_visuals_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    add_executable(hpvr_quest_package_resource_tests tests/quest_package_resource_tests.cpp)
    target_link_libraries(hpvr_quest_package_resource_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_package_resource_tests COMMAND hpvr_quest_package_resource_tests)
    add_executable(hpvr_quest_abyss_fog_tests tests/quest_abyss_fog_tests.cpp)
    target_link_libraries(hpvr_quest_abyss_fog_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_abyss_fog_tests COMMAND hpvr_quest_abyss_fog_tests)
    add_executable(hpvr_quest_effects_clock_tests tests/quest_effects_clock_tests.cpp)
    target_link_libraries(hpvr_quest_effects_clock_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_effects_clock_tests COMMAND hpvr_quest_effects_clock_tests)
    # Map 6-12 creature and hazard controllers. Pure tests always; owned-map census checks when
    # HPVR_HP1_DATA_ROOT names a US PC install.
    add_executable(hpvr_quest_creature_director_tests tests/quest_creature_director_tests.cpp)
    target_link_libraries(hpvr_quest_creature_director_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_creature_director_tests COMMAND hpvr_quest_creature_director_tests)
    add_executable(hpvr_quest_creatures_scene_tests tests/quest_creatures_scene_tests.cpp)
    target_link_libraries(hpvr_quest_creatures_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_creatures_scene_tests COMMAND hpvr_quest_creatures_scene_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev2_Inc_A.unr")
        add_test(NAME hpvr_quest_creature_director_owned_tests COMMAND hpvr_quest_creature_director_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # Lev5_Snare room director (DevilsSnareNew, SausageRollKid,
    # encounter, pen). Pure tests always; owned census/mesh/playthrough checks
    # when HPVR_HP1_DATA_ROOT names a US PC install.
    add_executable(hpvr_quest_snare_room_tests tests/quest_snare_room_tests.cpp)
    target_link_libraries(hpvr_quest_snare_room_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_snare_room_tests COMMAND hpvr_quest_snare_room_tests)
    add_executable(hpvr_quest_snare_room_scene_tests tests/quest_snare_room_scene_tests.cpp)
    target_link_libraries(hpvr_quest_snare_room_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_snare_room_scene_tests COMMAND hpvr_quest_snare_room_scene_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev5_Snare.unr")
        add_test(NAME hpvr_quest_snare_room_owned_tests COMMAND hpvr_quest_snare_room_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # Lev4_Sneak2 fidelity: counterweights, weight blocks, story cast, cutscene fades.
    add_executable(hpvr_quest_sneak2_scene_tests tests/quest_sneak2_scene_tests.cpp)
    target_link_libraries(hpvr_quest_sneak2_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_sneak2_scene_tests COMMAND hpvr_quest_sneak2_scene_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev4_Sneak2.unr")
        add_test(NAME hpvr_quest_sneak2_scene_owned_tests COMMAND hpvr_quest_sneak2_scene_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # Lev5_Snare against the retail map (front assets, world audio/fx, cutscenes, room).
    add_executable(hpvr_quest_snare_audit_tests tests/quest_snare_audit_tests.cpp)
    target_link_libraries(hpvr_quest_snare_audit_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_snare_audit_tests COMMAND hpvr_quest_snare_audit_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev5_Snare.unr")
        add_test(NAME hpvr_quest_snare_audit_owned_tests COMMAND hpvr_quest_snare_audit_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # fades, eye choice, cast pace.
    add_executable(hpvr_quest_cutscene_presentation_tests tests/quest_cutscene_presentation_tests.cpp)
    target_link_libraries(hpvr_quest_cutscene_presentation_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_cutscene_presentation_tests COMMAND hpvr_quest_cutscene_presentation_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev_Tut1.unr")
        add_test(NAME hpvr_quest_cutscene_presentation_owned_tests COMMAND hpvr_quest_cutscene_presentation_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # Map 26 owned checks (referee, catch, trails, world audio, KeyBar, fades) under ctest.
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev5_FlyKeys.unr")
        foreach(test_name IN ITEMS flykeys flykeys_scene)
            add_test(NAME hpvr_quest_${test_name}_owned_tests COMMAND hpvr_quest_${test_name}_tests "${HPVR_HP1_DATA_ROOT}")
        endforeach()
    endif()
    foreach(test_name IN ITEMS gnome gnome_visibility award_facing grid_push grid_motion grid_visual vertex_layout broom_flight broom_lesson broom_session broom_scene broom_avatar cast_permissions charms_lesson charms_block charms_scene chest campaign_progress campaign_travel report_menu peeves peeves_battle peeves_projectile malfoy dialogue return_scene grounds_scene lumos lumos_scene hogfront2 remchase remchase_scene hogfront3 lev3_intro lev3_intro_scene predungeon predungeon_scene gnome_ambush patrol_loop dungeon_scene sneak sneak_scene sneak_tower flykeys flykeys_scene
        final_potion final_combat final_ending final_runtime final_scene
        incendio creatures creature_cues map6 level_select frontend_flow fire1_snails
        subtitles
        bench_probes)
        add_executable(hpvr_quest_${test_name}_tests tests/quest_${test_name}_tests.cpp)
        target_link_libraries(hpvr_quest_${test_name}_tests PRIVATE hpvr_quest_lifecycle)
        add_test(NAME hpvr_quest_${test_name}_tests COMMAND hpvr_quest_${test_name}_tests)
    endforeach()
    # The owned checks (OWNED_CAMPAIGN over all 30 rows, Lev2_Inc_A creatures and Incendio) also run
    # under ctest with an install; level_select reads hpmenu.int titles.
    # Lev4_Sneak tower cast, vase Trigger and whispered incantations on the owned map.
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev4_Sneak.unr")
        add_test(NAME hpvr_quest_sneak_tower_owned_tests COMMAND hpvr_quest_sneak_tower_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev2_Inc_A.unr")
        # Creatures checks one owner per creature actor on rows 5-28.
        # creature_cues checks every creature cue of rows 6-28 is in the row's audio plan.
        # fire1_snails loads Lev2_fire1's 9 patrol snails (snails-only grounds).
        foreach(test_name IN ITEMS campaign_travel map6 incendio level_select creatures creature_cues fire1_snails)
            add_test(NAME hpvr_quest_${test_name}_owned_tests COMMAND hpvr_quest_${test_name}_tests "${HPVR_HP1_DATA_ROOT}")
        endforeach()
    endif()
    # Lev3_PreDungeon owned checks (event chains, runtime adapter, BlockAll,
    # PeepHole rider, gnome cue variants) under ctest.
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev3_PreDungeon.unr")
        foreach(test_name IN ITEMS predungeon predungeon_scene)
            add_test(NAME hpvr_quest_${test_name}_owned_tests COMMAND hpvr_quest_${test_name}_tests "${HPVR_HP1_DATA_ROOT}")
        endforeach()
    endif()
    add_executable(hpvr_quest_pickup_audio_tests tests/quest_pickup_audio_tests.cpp)
    target_link_libraries(hpvr_quest_pickup_audio_tests PRIVATE hpvr_quest_lifecycle)
    # owned-data finale checks when an install root is configured.
    if(HPVR_OWNED_DATA_ROOT)
        foreach(test_name IN ITEMS final_ending final_runtime final_scene)
            add_test(NAME hpvr_quest_${test_name}_owned_tests COMMAND hpvr_quest_${test_name}_tests "${HPVR_OWNED_DATA_ROOT}")
        endforeach()
    endif()
    # Retail checks against an owned installation (read only).
    set(HPVR_OWNED_DATA_ROOT "" CACHE PATH "Owned HP1 installation for optional retail-data tests")
    if(HPVR_OWNED_DATA_ROOT AND EXISTS "${HPVR_OWNED_DATA_ROOT}/System/HPMenu.u")
        add_test(NAME hpvr_quest_frontend_flow_owned_tests COMMAND hpvr_quest_frontend_flow_tests "${HPVR_OWNED_DATA_ROOT}")
    endif()
    # Owned hpdialog.int / pickup.int checks of the subtitle pipeline.
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/System/pickup.int")
        add_test(NAME hpvr_quest_subtitles_owned_tests COMMAND hpvr_quest_subtitles_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    add_test(NAME hpvr_quest_pickup_audio_tests COMMAND hpvr_quest_pickup_audio_tests)
    # owned-data checks against the player's own Lev2_HogFront_3.unr.
    set(HPVR_HOGFRONT3_DATA_ROOT "C:/Program Files/HP" CACHE PATH "Owned HP1 install for map10 checks")
    if(EXISTS "${HPVR_HOGFRONT3_DATA_ROOT}/Maps/Lev2_HogFront_3.unr")
        add_test(NAME hpvr_quest_hogfront3_owned_tests COMMAND hpvr_quest_hogfront3_tests "${HPVR_HOGFRONT3_DATA_ROOT}")
    endif()
    # Portable checks; owned-data checks when HPVR_OWNED_GAME_ROOT is set.
    add_executable(hpvr_quest_fire1_tests tests/quest_fire1_tests.cpp)
    target_link_libraries(hpvr_quest_fire1_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_fire1_tests COMMAND hpvr_quest_fire1_tests)
    add_executable(hpvr_quest_fire1_scene_tests tests/quest_fire1_scene_tests.cpp)
    target_link_libraries(hpvr_quest_fire1_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_fire1_scene_tests COMMAND hpvr_quest_fire1_scene_tests)
    set(HPVR_OWNED_GAME_ROOT "" CACHE PATH "Read-only US PC install for owned-data tests")
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev2_fire1.unr")
        add_test(NAME hpvr_quest_fire1_owned_tests COMMAND hpvr_quest_fire1_tests "${HPVR_OWNED_GAME_ROOT}")
        # Owned frontend voice-bank check (Hagrid EMOTE lines) for the scene glue.
        add_test(NAME hpvr_quest_fire1_scene_owned_tests COMMAND hpvr_quest_fire1_scene_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # Lumos Challenge layout/director; the owned run reads Maps/Lev3_Lumos.unr.
    add_executable(hpvr_quest_lumos_challenge_tests tests/quest_lumos_challenge_tests.cpp)
    target_link_libraries(hpvr_quest_lumos_challenge_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_lumos_challenge_tests COMMAND hpvr_quest_lumos_challenge_tests)
    if(EXISTS "C:/Program Files/HP/Maps/Lev3_Lumos.unr")
        add_test(NAME hpvr_quest_lumos_challenge_owned_tests
            COMMAND hpvr_quest_lumos_challenge_tests "C:/Program Files/HP")
    endif()
    # Owned Lumos scene run: shimmer on movers, the Peeves arena, and the check that old Lev2_Inc_A
    # saves restore (hog2.doxie1 fingerprint).
    if(EXISTS "C:/Program Files/HP/Maps/Lev3_Lumos.unr" AND EXISTS "C:/Program Files/HP/Maps/Lev2_Inc_A.unr")
        add_test(NAME hpvr_quest_lumos_scene_owned_tests COMMAND hpvr_quest_lumos_scene_tests "C:/Program Files/HP")
    endif()
    add_executable(hpvr_quest_fixture_effects_tests tests/quest_fixture_effects_tests.cpp)
    target_link_libraries(hpvr_quest_fixture_effects_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_fixture_effects_tests COMMAND hpvr_quest_fixture_effects_tests)
    # Blended BSP pass, zone pan, fire frames, brush materials, actor light.
    add_executable(hpvr_quest_surface_pass_tests tests/quest_surface_pass_tests.cpp)
    target_link_libraries(hpvr_quest_surface_pass_tests PRIVATE hpvr_quest_lifecycle hpvr_wand)
    add_test(NAME hpvr_quest_surface_pass_tests COMMAND hpvr_quest_surface_pass_tests)
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev5_Snare.unr")
        add_test(NAME hpvr_quest_surface_pass_owned_tests COMMAND hpvr_quest_surface_pass_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    add_executable(hpvr_quest_mover_visibility_tests tests/quest_mover_visibility_tests.cpp)
    target_link_libraries(hpvr_quest_mover_visibility_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_mover_visibility_tests COMMAND hpvr_quest_mover_visibility_tests)
    add_executable(hpvr_quest_voice_hint_tests tests/quest_voice_hint_tests.cpp)
    target_link_libraries(hpvr_quest_voice_hint_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_voice_hint_tests COMMAND hpvr_quest_voice_hint_tests)
    add_executable(hpvr_quest_c44_runtime_tests tests/quest_c44_runtime_tests.cpp)
    target_link_libraries(hpvr_quest_c44_runtime_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c44_runtime_tests COMMAND hpvr_quest_c44_runtime_tests)
    # Knights take Flipendo with no effect (retail Knight.TakeSpellEffect)
    add_executable(hpvr_quest_knight_targets_tests tests/quest_knight_targets_tests.cpp)
    target_link_libraries(hpvr_quest_knight_targets_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_knight_targets_tests COMMAND hpvr_quest_knight_targets_tests "")
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev3_Intro.unr")
        add_test(NAME hpvr_quest_knight_targets_owned_tests COMMAND hpvr_quest_knight_targets_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    # The knight lock stand-in needs a clear world line from Harry (retail VisibleActors)
    add_executable(hpvr_quest_spell_occlusion_tests tests/quest_spell_occlusion_tests.cpp)
    target_link_libraries(hpvr_quest_spell_occlusion_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_spell_occlusion_tests COMMAND hpvr_quest_spell_occlusion_tests "")
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev2_Fire2.unr")
        add_test(NAME hpvr_quest_spell_occlusion_owned_tests COMMAND hpvr_quest_spell_occlusion_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    add_executable(hpvr_quest_voice_cast_tests tests/quest_voice_cast_tests.cpp)
    target_link_libraries(hpvr_quest_voice_cast_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_voice_cast_tests COMMAND hpvr_quest_voice_cast_tests)
    # Lev3_Dungeon gameplay layer. Set HPVR_OWNED_DATA_ROOT to a
    # US PC install (read only) to add the owned-map flow test.
    add_executable(hpvr_quest_dungeon_tests tests/quest_dungeon_tests.cpp)
    target_link_libraries(hpvr_quest_dungeon_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_dungeon_tests COMMAND hpvr_quest_dungeon_tests)
    set(HPVR_OWNED_DATA_ROOT "" CACHE PATH "Owned HP1 install for owned-data tests (read only)")
    if(HPVR_OWNED_DATA_ROOT)
        add_test(NAME hpvr_quest_dungeon_owned_tests COMMAND hpvr_quest_dungeon_tests "${HPVR_OWNED_DATA_ROOT}")
        # map-17 speech clips and the potion-cauldron particles on the owned map.
        add_test(NAME hpvr_quest_dungeon_scene_owned_tests COMMAND hpvr_quest_dungeon_scene_tests "${HPVR_OWNED_DATA_ROOT}")
    endif()
    # Lev3_DungeonB layout/director tests (synthetic; owned data when installed).
    add_executable(hpvr_quest_dungeonb_tests tests/quest_dungeonb_tests.cpp)
    target_link_libraries(hpvr_quest_dungeonb_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_dungeonb_tests COMMAND hpvr_quest_dungeonb_tests)
    add_executable(hpvr_quest_dungeonb_scene_tests tests/quest_dungeonb_scene_tests.cpp)
    target_link_libraries(hpvr_quest_dungeonb_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_dungeonb_scene_tests COMMAND hpvr_quest_dungeonb_scene_tests)
    set(HPVR_DUNGEONB_DATA_ROOT "C:/Program Files/HP" CACHE PATH "Owned HP1 install for the DungeonB data test")
    if(EXISTS "${HPVR_DUNGEONB_DATA_ROOT}/Maps/Lev3_DungeonB.unr")
        add_test(NAME hpvr_quest_dungeonb_owned_tests COMMAND hpvr_quest_dungeonb_tests "${HPVR_DUNGEONB_DATA_ROOT}")
        # BlockAll walls, cauldron particles and the squish cue on the owned map.
        add_test(NAME hpvr_quest_dungeonb_scene_owned_tests COMMAND hpvr_quest_dungeonb_scene_tests "${HPVR_DUNGEONB_DATA_ROOT}")
    endif()
    # Keyword vocabulary vs. the decoder spell table (no model needed;
    # the pinned tokens.txt is checked too when FETCH-VOICE-DEPENDENCIES has run).
    get_filename_component(hpvr_voice_tools "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/voice" ABSOLUTE)
    get_filename_component(hpvr_voice_tokens
        "${CMAKE_CURRENT_SOURCE_DIR}/../../local/neural-voice-dependencies/assets/hpvr-voice/tokens.txt" ABSOLUTE)
    set(hpvr_voice_keyword_args "${hpvr_voice_tools}/flipendo.keywords" "${hpvr_voice_tools}/flipendo.dict"
        "${hpvr_voice_tools}/VOICE-ASSETS.psd1")
    if(EXISTS "${hpvr_voice_tokens}")
        list(APPEND hpvr_voice_keyword_args "${hpvr_voice_tokens}")
    endif()
    add_executable(hpvr_quest_voice_keywords_tests tests/quest_voice_keywords_tests.cpp)
    target_link_libraries(hpvr_quest_voice_keywords_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_voice_keywords_tests COMMAND hpvr_quest_voice_keywords_tests ${hpvr_voice_keyword_args})
    add_executable(hpvr_quest_death_transition_tests tests/quest_death_transition_tests.cpp)
    target_link_libraries(hpvr_quest_death_transition_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_death_transition_tests COMMAND hpvr_quest_death_transition_tests)
    add_executable(hpvr_quest_prepare_assets tools/quest_prepare_assets.cpp)
    target_link_libraries(hpvr_quest_prepare_assets PRIVATE hpvr_quest_lifecycle)
    # The cook tool verifies quidditch maps with the scene's own
    # loader (quest_quidditch_scene.inl, CPU part), so it compiles that glue.
    target_compile_definitions(hpvr_quest_prepare_assets PRIVATE HPVR_ENABLE_QUIDDITCH_RUNTIME=1)
    if(MSVC)  # the cook tool exceeds the COFF section limit
        target_compile_options(hpvr_quest_prepare_assets PRIVATE /bigobj)
    endif()
    add_executable(hpvr_quest_ambient_effects_tests tests/quest_ambient_effects_tests.cpp)
    target_link_libraries(hpvr_quest_ambient_effects_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_ambient_effects_tests COMMAND hpvr_quest_ambient_effects_tests)
    add_executable(hpvr_quest_prop_orientation_tests tests/quest_prop_orientation_tests.cpp)
    target_link_libraries(hpvr_quest_prop_orientation_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_prop_orientation_tests COMMAND hpvr_quest_prop_orientation_tests)
    add_executable(hpvr_quest_authored_pose_tests tests/quest_authored_pose_tests.cpp)
    target_link_libraries(hpvr_quest_authored_pose_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_authored_pose_tests COMMAND hpvr_quest_authored_pose_tests)
    add_executable(hpvr_quest_orient_scene_tests tests/quest_orient_scene_tests.cpp)
    target_link_libraries(hpvr_quest_orient_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_orient_scene_tests COMMAND hpvr_quest_orient_scene_tests)
    if(DEFINED HPVR_HP1_DATA_ROOT AND EXISTS "${HPVR_HP1_DATA_ROOT}/Maps/Lev_Tut1b.unr")
        add_test(NAME hpvr_quest_orient_scene_owned_tests COMMAND hpvr_quest_orient_scene_tests "${HPVR_HP1_DATA_ROOT}")
    endif()
    add_executable(hpvr_quest_asset_cache_tests tests/quest_asset_cache_tests.cpp)
    target_link_libraries(hpvr_quest_asset_cache_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_asset_cache_tests COMMAND hpvr_quest_asset_cache_tests)
    add_executable(hpvr_quest_prepared_codec_tests tests/quest_prepared_codec_tests.cpp)
    target_link_libraries(hpvr_quest_prepared_codec_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_prepared_codec_tests COMMAND hpvr_quest_prepared_codec_tests)
    # Lossless compact cook codec and the owned-data inspection tool.
    add_executable(hpvr_quest_cook_compression_tests tests/quest_cook_compression_tests.cpp)
    target_link_libraries(hpvr_quest_cook_compression_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_cook_compression_tests COMMAND hpvr_quest_cook_compression_tests)
    add_executable(hpvr_quest_cook_audit tools/quest_cook_audit.cpp)
    target_link_libraries(hpvr_quest_cook_audit PRIVATE hpvr_quest_lifecycle)
    add_executable(hpvr_quest_eye_size_tests tests/quest_eye_size_tests.cpp)
    target_link_libraries(hpvr_quest_eye_size_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_eye_size_tests COMMAND hpvr_quest_eye_size_tests)
    # preview-row draw culling (quest_perf_budget.h); owned: every preview BSP 6-28.
    add_executable(hpvr_quest_perf_budget_tests tests/quest_perf_budget_tests.cpp)
    target_link_libraries(hpvr_quest_perf_budget_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_perf_budget_tests COMMAND hpvr_quest_perf_budget_tests)
    # static world cache (quest_static_world.h)
    add_executable(hpvr_quest_static_world_tests tests/quest_static_world_tests.cpp)
    target_link_libraries(hpvr_quest_static_world_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_static_world_tests COMMAND hpvr_quest_static_world_tests)
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev5_Final.unr")
        add_test(NAME hpvr_quest_perf_budget_owned_tests COMMAND hpvr_quest_perf_budget_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # indexed meshes for baked frames (quest_mesh_cache.h); the level test needs prepared scenes.
    add_executable(hpvr_quest_mesh_cache_tests tests/quest_mesh_cache_tests.cpp)
    target_link_libraries(hpvr_quest_mesh_cache_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_mesh_cache_tests COMMAND hpvr_quest_mesh_cache_tests)
    add_executable(hpvr_quest_mesh_levels_tests tests/quest_mesh_levels_tests.cpp)
    target_link_libraries(hpvr_quest_mesh_levels_tests PRIVATE hpvr_quest_lifecycle)
    if(MSVC)  # quest_scene.cpp exceeds the COFF section limit
        target_compile_options(hpvr_quest_mesh_levels_tests PRIVATE /bigobj)
    endif()
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/Cache/Scenes/map-0.hpvc")
        add_test(NAME hpvr_quest_mesh_levels_tests COMMAND hpvr_quest_mesh_levels_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # mirror capture and sky pass culling (quest_view_window.h)
    add_executable(hpvr_quest_view_window_tests tests/quest_view_window_tests.cpp)
    target_link_libraries(hpvr_quest_view_window_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_view_window_tests COMMAND hpvr_quest_view_window_tests)
    add_executable(hpvr_quest_startup_tests tests/quest_startup_tests.cpp)
    target_link_libraries(hpvr_quest_startup_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_startup_tests COMMAND hpvr_quest_startup_tests)
    add_executable(hpvr_quest_load_trace_tests tests/quest_load_trace_tests.cpp)
    target_compile_features(hpvr_quest_load_trace_tests PRIVATE cxx_std_20)
    add_test(NAME hpvr_quest_load_trace_tests COMMAND hpvr_quest_load_trace_tests)
    add_executable(hpvr_quest_target_marker_tests tests/quest_target_marker_tests.cpp)
    target_link_libraries(hpvr_quest_target_marker_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_target_marker_tests COMMAND hpvr_quest_target_marker_tests)
    add_executable(hpvr_quest_c41_tests tools/quest_c41_tests.cpp)
    target_link_libraries(hpvr_quest_c41_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c41_tests COMMAND hpvr_quest_c41_tests)
    add_executable(hpvr_quest_music_cache_tests tests/quest_music_cache_tests.cpp)
    target_link_libraries(hpvr_quest_music_cache_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_music_cache_tests COMMAND hpvr_quest_music_cache_tests)
    add_executable(hpvr_quest_c38_scene_probe tools/quest_c38_scene_probe.cpp)
    target_link_libraries(hpvr_quest_c38_scene_probe PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c38_scene_tests COMMAND hpvr_quest_c38_scene_probe)
    add_executable(hpvr_quest_c38_event_tests tools/quest_c38_event_tests.cpp)
    target_link_libraries(hpvr_quest_c38_event_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c38_event_tests COMMAND hpvr_quest_c38_event_tests)
    add_executable(hpvr_quest_c38_progress_tests tools/quest_c38_progress_tests.cpp)
    target_link_libraries(hpvr_quest_c38_progress_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c38_progress_tests COMMAND hpvr_quest_c38_progress_tests)
    add_executable(hpvr_quest_c37_defaults_tests tools/quest_c37_defaults_tests.cpp)
    target_link_libraries(hpvr_quest_c37_defaults_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c37_defaults_tests COMMAND hpvr_quest_c37_defaults_tests)
    add_executable(hpvr_quest_c36_frontend_tests tools/quest_c36_frontend_tests.cpp)
    add_executable(hpvr_quest_vr_menu_tests tests/quest_vr_menu_tests.cpp)
    target_link_libraries(hpvr_quest_vr_menu_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_vr_menu_tests COMMAND hpvr_quest_vr_menu_tests)
    add_executable(hpvr_quest_c44_settings_tests tests/quest_c44_settings_tests.cpp)
    add_executable(hpvr_quest_prop_motion_tests tests/quest_prop_motion_tests.cpp)
    add_executable(hpvr_quest_challenge_props_tests tests/quest_challenge_props_tests.cpp)
    target_link_libraries(hpvr_quest_challenge_props_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_challenge_props_tests COMMAND hpvr_quest_challenge_props_tests)
    target_link_libraries(hpvr_quest_prop_motion_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_prop_motion_tests COMMAND hpvr_quest_prop_motion_tests)
    target_link_libraries(hpvr_quest_c44_settings_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c44_settings_tests COMMAND hpvr_quest_c44_settings_tests)
    target_link_libraries(hpvr_quest_c36_frontend_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c36_frontend_tests COMMAND hpvr_quest_c36_frontend_tests)
    add_executable(hpvr_quest_c36_camera_tests tools/quest_c36_camera_tests.cpp)
    target_link_libraries(hpvr_quest_c36_camera_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c36_camera_tests COMMAND hpvr_quest_c36_camera_tests)
    add_executable(hpvr_quest_c35_tests tools/quest_c35_tests.cpp)
    target_link_libraries(hpvr_quest_c35_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c35_tests COMMAND hpvr_quest_c35_tests)
    add_executable(hpvr_quest_c35_ssr_tests tools/quest_c35_ssr_tests.cpp)
    target_compile_features(hpvr_quest_c35_ssr_tests PRIVATE cxx_std_20)
    add_test(NAME hpvr_quest_c35_ssr_tests COMMAND hpvr_quest_c35_ssr_tests)
    add_executable(hpvr_quest_c34_tests tools/quest_c34_tests.cpp)
    target_link_libraries(hpvr_quest_c34_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c34_tests COMMAND hpvr_quest_c34_tests)
    add_executable(hpvr_quest_c32_tests tools/quest_c32_tests.cpp)
    add_executable(hpvr_quest_c33_tests tools/quest_c33_tests.cpp)
    target_link_libraries(hpvr_quest_c33_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c33_tests COMMAND hpvr_quest_c33_tests)
    target_link_libraries(hpvr_quest_c32_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c32_tests COMMAND hpvr_quest_c32_tests)
    add_executable(hpvr_quest_c31_tests tools/quest_c31_tests.cpp)
    target_link_libraries(hpvr_quest_c31_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c31_tests COMMAND hpvr_quest_c31_tests)
    add_executable(hpvr_quest_c30_tests tools/quest_c30_tests.cpp)
    target_link_libraries(hpvr_quest_c30_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c30_tests COMMAND hpvr_quest_c30_tests)
    add_executable(hpvr_quest_c29_probe tools/quest_c29_probe.cpp)
    target_link_libraries(hpvr_quest_c29_probe PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c29_tests COMMAND hpvr_quest_c29_probe)
    add_executable(hpvr_quest_c28_tests tools/quest_c28_tests.cpp)
    target_link_libraries(hpvr_quest_c28_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c28_tests COMMAND hpvr_quest_c28_tests)
    add_executable(hpvr_quest_c25_tests tools/quest_c25_tests.cpp)
    target_link_libraries(hpvr_quest_c25_tests PRIVATE hpvr_quest_lifecycle)
    add_executable(hpvr_quest_c24_tests tools/quest_c24_tests.cpp)
    target_link_libraries(hpvr_quest_c24_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c24_tests COMMAND hpvr_quest_c24_tests)
    add_executable(hpvr_quest_c22_tests tools/quest_c22_tests.cpp)
    target_link_libraries(hpvr_quest_c22_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c22_tests COMMAND hpvr_quest_c22_tests)
    add_executable(hpvr_quest_stairs_probe tools/quest_stairs_probe.cpp)
    target_link_libraries(hpvr_quest_stairs_probe PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_stairs_tests COMMAND hpvr_quest_stairs_probe)
    add_executable(hpvr_quest_frontend_tests tests/quest_frontend_tests.cpp)
    target_link_libraries(hpvr_quest_frontend_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_frontend_tests COMMAND hpvr_quest_frontend_tests)
    add_executable(hpvr_quest_vr_menu_probe tools/quest_vr_menu_probe.cpp)
    target_link_libraries(hpvr_quest_vr_menu_probe PRIVATE hpvr_quest_lifecycle)
    add_executable(hpvr_quest_frontend_probe tools/quest_frontend_probe.cpp)
    target_link_libraries(hpvr_quest_frontend_probe PRIVATE hpvr_quest_lifecycle)
    add_executable(hpvr_quest_intro_probe tools/quest_intro_probe.cpp)
    target_link_libraries(hpvr_quest_intro_probe PRIVATE hpvr_quest_lifecycle)
    # The installer ends with this check, so it must follow every change of the first level.
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev_Tut1.unr")
        add_test(NAME hpvr_quest_intro_probe_owned_tests COMMAND hpvr_quest_intro_probe "${HPVR_OWNED_GAME_ROOT}" --no-audio)
    endif()
    add_executable(hpvr_quest_c27_tests tools/quest_c27_tests.cpp)
    target_link_libraries(hpvr_quest_c27_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_c27_tests COMMAND hpvr_quest_c27_tests)
    add_executable(hpvr_quest_lifecycle_tests
        tests/quest_lifecycle_tests.cpp
    )
    target_link_libraries(hpvr_quest_lifecycle_tests PRIVATE
        hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_lifecycle_tests
        COMMAND hpvr_quest_lifecycle_tests)

    add_executable(hpvr_quest_view_tests
        tests/quest_view_tests.cpp
    )
    target_link_libraries(hpvr_quest_view_tests PRIVATE
        hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_view_tests
        COMMAND hpvr_quest_view_tests)

    add_executable(hpvr_quest_gesture_tests
        tests/quest_gesture_tests.cpp
    )
    target_link_libraries(hpvr_quest_gesture_tests PRIVATE
        hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_gesture_tests
        COMMAND hpvr_quest_gesture_tests)

    add_executable(hpvr_quest_spell_targets_tests
        tests/quest_spell_targets_tests.cpp
    )
    target_link_libraries(hpvr_quest_spell_targets_tests PRIVATE
        hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_spell_targets_tests
        COMMAND hpvr_quest_spell_targets_tests)

    add_executable(hpvr_quest_lighting_tests
        tests/quest_lighting_tests.cpp
    )
    target_link_libraries(hpvr_quest_lighting_tests PRIVATE
        hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_lighting_tests
        COMMAND hpvr_quest_lighting_tests)

    set(HPVR_OWNED_GAME_ROOT "C:/Program Files/HP" CACHE PATH "Owned US PC install for owned-data tests")
    add_executable(hpvr_quest_particle_fx_tests tests/quest_particle_fx_tests.cpp)
    target_link_libraries(hpvr_quest_particle_fx_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_particle_fx_tests COMMAND hpvr_quest_particle_fx_tests)
    add_executable(hpvr_quest_world_fx_glue_tests tests/quest_world_fx_glue_tests.cpp)
    target_link_libraries(hpvr_quest_world_fx_glue_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_world_fx_glue_tests COMMAND hpvr_quest_world_fx_glue_tests)
    if(EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev2_HogFront.unr")
        add_test(NAME hpvr_quest_particle_fx_owned_tests
            COMMAND hpvr_quest_particle_fx_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()

    # Lev2_Fire2 (Forest Edge) descriptor, census and creatures.
    foreach(test_name IN ITEMS fire2 fire2_creatures fire2_scene)
        add_executable(hpvr_quest_${test_name}_tests tests/quest_${test_name}_tests.cpp)
        target_link_libraries(hpvr_quest_${test_name}_tests PRIVATE hpvr_quest_lifecycle)
        add_test(NAME hpvr_quest_${test_name}_tests COMMAND hpvr_quest_${test_name}_tests)
    endforeach()
    if(HPVR_OWNED_GAME_ROOT)
        add_test(NAME hpvr_quest_fire2_owned_tests COMMAND hpvr_quest_fire2_tests "${HPVR_OWNED_GAME_ROOT}")
        add_test(NAME hpvr_quest_fire2_scene_owned_tests COMMAND hpvr_quest_fire2_scene_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # Fixtures, doors, mesh actors and cast the port left out.
    add_executable(hpvr_quest_objects_scene_tests tests/quest_objects_scene_tests.cpp)
    target_link_libraries(hpvr_quest_objects_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_objects_scene_tests COMMAND hpvr_quest_objects_scene_tests)
    if(EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev2_HogFront_3.unr")
        add_test(NAME hpvr_quest_objects_scene_owned_tests COMMAND hpvr_quest_objects_scene_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # The grid over the level collision and the cached mover poses, against the walks they replace.
    add_executable(hpvr_quest_collision_grid_tests tests/quest_collision_grid_tests.cpp)
    target_link_libraries(hpvr_quest_collision_grid_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_collision_grid_tests COMMAND hpvr_quest_collision_grid_tests)
    if(HPVR_OWNED_GAME_ROOT AND EXISTS "${HPVR_OWNED_GAME_ROOT}/Cache/Scenes/map-0.hpvc")
        add_test(NAME hpvr_quest_collision_grid_owned_tests
            COMMAND hpvr_quest_collision_grid_tests "${HPVR_OWNED_GAME_ROOT}" "${HPVR_OWNED_GAME_ROOT}/Cache/Scenes" 3000)
    endif()
    # Developer probe: landing of released pickups on a cooked map (not a test).
    add_executable(hpvr_quest_bean_probe tools/quest_bean_probe.cpp)
    target_link_libraries(hpvr_quest_bean_probe PRIVATE hpvr_quest_lifecycle)
    # pig/goat/idle H2Hagrid scripts, lesson teacher poses, mover-carried nav points.
    add_executable(hpvr_quest_npc_scene_tests tests/quest_npc_scene_tests.cpp)
    target_link_libraries(hpvr_quest_npc_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_npc_scene_tests COMMAND hpvr_quest_npc_scene_tests)
    if(EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev2_fire1.unr")
        add_test(NAME hpvr_quest_npc_scene_owned_tests COMMAND hpvr_quest_npc_scene_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()

    # Moving emitters, pawn trails/halos, debris, head channels.
    add_executable(hpvr_quest_pawn_fx_tests tests/quest_pawn_fx_tests.cpp)
    target_link_libraries(hpvr_quest_pawn_fx_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_pawn_fx_tests COMMAND hpvr_quest_pawn_fx_tests)
    if(EXISTS "${HPVR_OWNED_GAME_ROOT}/System/HPParticle.u")
        add_test(NAME hpvr_quest_pawn_fx_owned_tests COMMAND hpvr_quest_pawn_fx_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # Gameplay object FX (portable; owned pass with the install root).
    add_executable(hpvr_quest_gameplay_visuals_tests tests/quest_gameplay_visuals_tests.cpp)
    target_link_libraries(hpvr_quest_gameplay_visuals_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_gameplay_visuals_tests COMMAND hpvr_quest_gameplay_visuals_tests)
    if(EXISTS "${HPVR_OWNED_GAME_ROOT}/System/HPParticle.u")
        add_test(NAME hpvr_quest_gameplay_visuals_owned_tests
            COMMAND hpvr_quest_gameplay_visuals_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # Owned chest pass: Lev_Tut3 chests and the Lev2_Inc_B DragonBush beans as real pickups.
    if(EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev2_Inc_B.unr")
        add_test(NAME hpvr_quest_chest_owned_tests COMMAND hpvr_quest_chest_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    add_executable(hpvr_quest_particle_render_tests tests/quest_particle_render_tests.cpp)
    target_link_libraries(hpvr_quest_particle_render_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_particle_render_tests COMMAND hpvr_quest_particle_render_tests)
    if(EXISTS "${HPVR_OWNED_GAME_ROOT}/System/HPParticle.u")
        add_test(NAME hpvr_quest_particle_render_owned_tests
            COMMAND hpvr_quest_particle_render_tests "${HPVR_OWNED_GAME_ROOT}")
    endif()
    # Host compile of the Android Vulkan glue and particle_fx.frag (Vulkan SDK only).
    find_package(Vulkan QUIET COMPONENTS glslc)
    if(Vulkan_FOUND AND Vulkan_GLSLC_EXECUTABLE)
        set(HPVR_PARTICLE_SHADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../android/app/src/main/cpp")
        set(HPVR_PARTICLE_SHADER_OUT "${CMAKE_CURRENT_BINARY_DIR}/particle_shaders")
        add_custom_command(
            OUTPUT "${HPVR_PARTICLE_SHADER_OUT}/particle_fx_frag.spv.h"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${HPVR_PARTICLE_SHADER_OUT}"
            COMMAND "${Vulkan_GLSLC_EXECUTABLE}" -O -fshader-stage=fragment
                    "${HPVR_PARTICLE_SHADER_DIR}/shaders/particle_fx.frag" -o "${HPVR_PARTICLE_SHADER_OUT}/particle_fx_frag.spv"
            COMMAND "${CMAKE_COMMAND}" "-DINPUT=${HPVR_PARTICLE_SHADER_OUT}/particle_fx_frag.spv"
                    "-DOUTPUT=${HPVR_PARTICLE_SHADER_OUT}/particle_fx_frag.spv.h" -DSYMBOL=kParticleFxFragmentSpirv
                    -P "${HPVR_PARTICLE_SHADER_DIR}/cmake/embed_binary.cmake"
            DEPENDS "${HPVR_PARTICLE_SHADER_DIR}/shaders/particle_fx.frag" "${HPVR_PARTICLE_SHADER_DIR}/cmake/embed_binary.cmake"
            VERBATIM)
        add_executable(hpvr_quest_particle_render_vk_tests tests/quest_particle_render_vk_tests.cpp
            "${HPVR_PARTICLE_SHADER_OUT}/particle_fx_frag.spv.h"
            "${HPVR_PARTICLE_SHADER_DIR}/quest_particle_render.inl")
        target_include_directories(hpvr_quest_particle_render_vk_tests PRIVATE "${HPVR_PARTICLE_SHADER_OUT}")
        target_link_libraries(hpvr_quest_particle_render_vk_tests PRIVATE hpvr_quest_lifecycle Vulkan::Vulkan)
        add_test(NAME hpvr_quest_particle_render_vk_tests COMMAND hpvr_quest_particle_render_vk_tests)
        if(EXISTS "${HPVR_OWNED_GAME_ROOT}/Maps/Lev3_Lumos.unr")
            add_test(NAME hpvr_quest_particle_render_vk_owned_tests
                COMMAND hpvr_quest_particle_render_vk_tests "${HPVR_OWNED_GAME_ROOT}")
        endif()
    endif()

    add_executable(hpvr_quest_world_lighting_probe
        tools/quest_world_lighting_probe.cpp
    )
    target_link_libraries(hpvr_quest_world_lighting_probe PRIVATE
        hpvr_quest_lifecycle)
    # Wizard card database (portable), plus the owned-data pass when
    # the golden install is present (HPVR_OWNED_HP1_ROOT overrides the path).
    add_executable(hpvr_quest_wizard_cards_tests tests/quest_wizard_cards_tests.cpp)
    target_link_libraries(hpvr_quest_wizard_cards_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_wizard_cards_tests COMMAND hpvr_quest_wizard_cards_tests)
    set(HPVR_OWNED_HP1_ROOT "C:/Program Files/HP" CACHE PATH "Owned US PC HP1 install for owned-data tests")
    if(EXISTS "${HPVR_OWNED_HP1_ROOT}/System/HProps.u")
        add_test(NAME hpvr_quest_wizard_cards_owned_tests COMMAND hpvr_quest_wizard_cards_tests "${HPVR_OWNED_HP1_ROOT}")
    endif()
endif()

# --- Troll chapter tests ---
if(BUILD_TESTING AND NOT ANDROID)
    foreach(test_name IN ITEMS troll_chase troll_boss troll_chapter troll_presentation)
        add_executable(hpvr_quest_${test_name}_tests tests/quest_${test_name}_tests.cpp)
        target_link_libraries(hpvr_quest_${test_name}_tests PRIVATE hpvr_quest_lifecycle)
        add_test(NAME hpvr_quest_${test_name}_tests COMMAND hpvr_quest_${test_name}_tests)
    endforeach()
    # Optional owned-data run: -DHPVR_TROLL_GAME_ROOT="C:/Program Files/HP"
    if(HPVR_TROLL_GAME_ROOT)
        add_test(NAME hpvr_quest_troll_chapter_owned_tests
            COMMAND hpvr_quest_troll_chapter_tests "${HPVR_TROLL_GAME_ROOT}")
    endif()
    # Lev3_PreTroll scene glue; owned run with the troll root.
    add_executable(hpvr_quest_pretroll_scene_tests tests/quest_pretroll_scene_tests.cpp)
    target_link_libraries(hpvr_quest_pretroll_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_pretroll_scene_tests COMMAND hpvr_quest_pretroll_scene_tests)
    if(HPVR_TROLL_GAME_ROOT AND EXISTS "${HPVR_TROLL_GAME_ROOT}/Maps/Lev3_PreTroll.unr")
        add_test(NAME hpvr_quest_pretroll_scene_owned_tests
            COMMAND hpvr_quest_pretroll_scene_tests "${HPVR_TROLL_GAME_ROOT}")
    endif()
    # Checkpoint gate, cutscene camera legs, placed spawns, book 6, finale props.
    add_executable(hpvr_quest_flow_scene_tests tests/quest_flow_scene_tests.cpp)
    target_link_libraries(hpvr_quest_flow_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_flow_scene_tests COMMAND hpvr_quest_flow_scene_tests)
    if(HPVR_TROLL_GAME_ROOT)
        add_test(NAME hpvr_quest_flow_scene_owned_tests COMMAND hpvr_quest_flow_scene_tests "${HPVR_TROLL_GAME_ROOT}")
    endif()
    # CHALLENGE_WORLD version rules and the Lev3_Troll TROLL_WORLD bank.
    add_executable(hpvr_quest_saves_scene_tests tests/quest_saves_scene_tests.cpp)
    target_link_libraries(hpvr_quest_saves_scene_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_saves_scene_tests COMMAND hpvr_quest_saves_scene_tests)
    if(HPVR_TROLL_GAME_ROOT)
        add_test(NAME hpvr_quest_saves_scene_owned_tests COMMAND hpvr_quest_saves_scene_tests "${HPVR_TROLL_GAME_ROOT}")
    endif()
endif()
# --- PCVR host policy + PCVR/Quest source-list parity ---
if(BUILD_TESTING AND NOT ANDROID)
    add_executable(hpvr_quest_pcvr_paths_tests tests/quest_pcvr_paths_tests.cpp)
    target_link_libraries(hpvr_quest_pcvr_paths_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_pcvr_paths_tests COMMAND hpvr_quest_pcvr_paths_tests)
    add_test(NAME hpvr_pcvr_source_parity_tests
        COMMAND "${CMAKE_COMMAND}" "-DHPVR_ROOT=${CMAKE_CURRENT_SOURCE_DIR}/../.."
                -P "${CMAKE_CURRENT_SOURCE_DIR}/../../pcvr/cmake/check_pcvr_sources.cmake")
    add_executable(hpvr_quest_ambient_audio_plan_tests tests/quest_ambient_audio_plan_tests.cpp)
    target_link_libraries(hpvr_quest_ambient_audio_plan_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_ambient_audio_plan_tests
        COMMAND hpvr_quest_ambient_audio_plan_tests "C:/Program Files/HP")
endif()

# Headless playthrough simulator (separate file).
include(${CMAKE_CURRENT_SOURCE_DIR}/playthrough.cmake)
