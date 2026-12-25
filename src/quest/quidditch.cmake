# Map 13 (Lev2_Quid1) Quidditch runtime: portable sources and host tests.
# Included from src/quest/CMakeLists.txt after hpvr_quest_lifecycle exists.
target_sources(hpvr_quest_lifecycle PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src/quest_quid_path.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/quest_quid_commentator.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/quest_quid_pawn.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/quest_quid_referee.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/quest_quid_metadata.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/quest_quid_match.cpp
    ${CMAKE_CURRENT_LIST_DIR}/src/quest_quid2_story.cpp
)

if(BUILD_TESTING AND NOT ANDROID)
    set(HPVR_QUID_OWNED_ROOT "C:/Program Files/HP" CACHE PATH
        "Owned HP install used by the optional Quidditch owned-data tests")
    foreach(test_name IN ITEMS quid_path quid_commentator quid_flight quid_pawn quid_referee quid_metadata quid_match quid_bridge quid2_story quid2_fidelity) # quid2_fidelity
        add_executable(hpvr_quest_${test_name}_tests ${CMAKE_CURRENT_LIST_DIR}/tests/quest_${test_name}_tests.cpp)
        target_link_libraries(hpvr_quest_${test_name}_tests PRIVATE hpvr_quest_lifecycle)
        if(MSVC)
            target_compile_options(hpvr_quest_${test_name}_tests PRIVATE /W4 /WX /permissive-)
        endif()
        add_test(NAME hpvr_quest_${test_name}_tests COMMAND hpvr_quest_${test_name}_tests)
    endforeach()
    if(EXISTS "${HPVR_QUID_OWNED_ROOT}/Maps/Lev2_Quid1.unr")
        add_test(NAME hpvr_quest_quid_metadata_owned_tests
            COMMAND hpvr_quest_quid_metadata_tests "${HPVR_QUID_OWNED_ROOT}")
        add_test(NAME hpvr_quest_quid_match_owned_tests
            COMMAND hpvr_quest_quid_match_tests "${HPVR_QUID_OWNED_ROOT}")
    endif()
    # Lev2_Quid1 against retail: ball cast, hoop trail rings and glue wiring. Includes the Android
    # scene (CPU only), like the map-6 tests.
    add_executable(hpvr_quest_quid1_retail_tests ${CMAKE_CURRENT_LIST_DIR}/tests/quest_quid1_retail_tests.cpp)
    target_link_libraries(hpvr_quest_quid1_retail_tests PRIVATE hpvr_quest_lifecycle)
    add_test(NAME hpvr_quest_quid1_retail_tests COMMAND hpvr_quest_quid1_retail_tests)
    if(EXISTS "${HPVR_QUID_OWNED_ROOT}/Maps/Lev2_Quid1.unr" AND EXISTS "${HPVR_QUID_OWNED_ROOT}/Maps/Lev3_Quid2.unr")
        add_test(NAME hpvr_quest_quid1_retail_owned_tests COMMAND hpvr_quest_quid1_retail_tests "${HPVR_QUID_OWNED_ROOT}")
    endif()
    # Lev3_Quid2 chapter, metadata and match on the owned map.
    if(EXISTS "${HPVR_QUID_OWNED_ROOT}/Maps/Lev3_Quid2.unr")
        add_test(NAME hpvr_quest_quid2_story_owned_tests
            COMMAND hpvr_quest_quid2_story_tests "${HPVR_QUID_OWNED_ROOT}")
        # mover riders, InvisHarry opacity, positional emitters, HAR_invisible.
        add_test(NAME hpvr_quest_quid2_fidelity_owned_tests
            COMMAND hpvr_quest_quid2_fidelity_tests "${HPVR_QUID_OWNED_ROOT}")
    endif()
endif()
