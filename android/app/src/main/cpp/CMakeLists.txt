cmake_minimum_required(VERSION 3.22.1)
project(hpvr_quest LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(HPVR_OPENXR_INCLUDE_DIR AND HPVR_OPENXR_LOADER_LIBRARY)
    add_library(OpenXR::openxr_loader SHARED IMPORTED)
    set_target_properties(OpenXR::openxr_loader PROPERTIES
        IMPORTED_LOCATION "${HPVR_OPENXR_LOADER_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${HPVR_OPENXR_INCLUDE_DIR}")
else()
    find_package(OpenXR REQUIRED CONFIG)
endif()

get_filename_component(HPVR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)

set(HPVR_SHADER_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
set(HPVR_SHADER_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(HPVR_GLSLC "${ANDROID_NDK}/shader-tools/windows-x86_64/glslc.exe")
if(NOT EXISTS "${HPVR_GLSLC}")
    message(FATAL_ERROR "Pinned NDK glslc was not found: ${HPVR_GLSLC}")
endif()

function(hpvr_embed_shader source_file output_name symbol_name shader_stage)
    set(spv_file "${HPVR_SHADER_GENERATED_DIR}/${output_name}.spv")
    set(header_file "${HPVR_SHADER_GENERATED_DIR}/${output_name}.spv.h")
    add_custom_command(
        OUTPUT "${header_file}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${HPVR_SHADER_GENERATED_DIR}"
        COMMAND "${HPVR_GLSLC}" -O -fshader-stage=${shader_stage}
                "${HPVR_SHADER_SOURCE_DIR}/${source_file}" -o "${spv_file}"
        COMMAND "${CMAKE_COMMAND}"
                "-DINPUT=${spv_file}"
                "-DOUTPUT=${header_file}"
                "-DSYMBOL=${symbol_name}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_binary.cmake"
        DEPENDS
            "${HPVR_SHADER_SOURCE_DIR}/${source_file}"
            "${HPVR_SHADER_SOURCE_DIR}/reflection_hit_policy.h"
            "${HPVR_SHADER_SOURCE_DIR}/wood_reflection.h"
            "${HPVR_SHADER_SOURCE_DIR}/abyss_fog.h"
            "${HPVR_SHADER_SOURCE_DIR}/world_surface.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_binary.cmake"
        VERBATIM)
    set(HPVR_GENERATED_SHADER_HEADERS
        ${HPVR_GENERATED_SHADER_HEADERS} "${header_file}" PARENT_SCOPE)
endfunction()

hpvr_embed_shader(hogwarts.vert hogwarts_vert kHogwartsVertexSpirv vertex)
hpvr_embed_shader(hogwarts.frag hogwarts_frag kHogwartsFragmentSpirv fragment)
hpvr_embed_shader(wood_trace.vert wood_trace_vert kWoodTraceVertexSpirv vertex)
hpvr_embed_shader(wood_trace.frag wood_trace_frag kWoodTraceFragmentSpirv fragment)
hpvr_embed_shader(panel.vert panel_vert kPanelVertexSpirv vertex)
hpvr_embed_shader(panel.frag panel_frag kPanelFragmentSpirv fragment)
hpvr_embed_shader(world_surface.vert world_surface_vert kWorldSurfaceVertexSpirv vertex)
hpvr_embed_shader(world_plain.frag world_plain_frag kWorldPlainFragmentSpirv fragment)
hpvr_embed_shader(world_masked.frag world_masked_frag kWorldMaskedFragmentSpirv fragment)
hpvr_embed_shader(world_plain_fog.frag world_plain_fog_frag kWorldPlainFogFragmentSpirv fragment)
hpvr_embed_shader(wand.vert wand_vert kWandVertexSpirv vertex)
hpvr_embed_shader(wand.frag wand_frag kWandFragmentSpirv fragment)
hpvr_embed_shader(particle.vert particle_vert kParticleVertexSpirv vertex)
hpvr_embed_shader(particle.frag particle_frag kParticleFragmentSpirv fragment)
hpvr_embed_shader(particle_fx.frag particle_fx_frag kParticleFxFragmentSpirv fragment)
hpvr_embed_shader(mirror.vert mirror_vert kMirrorVertexSpirv vertex)
hpvr_embed_shader(mirror.frag mirror_frag kMirrorFragmentSpirv fragment)
hpvr_embed_shader(mirror_veil.frag mirror_veil_frag kMirrorVeilFragmentSpirv fragment)
hpvr_embed_shader(mirror_capture.frag mirror_capture_frag kMirrorCaptureFragmentSpirv fragment)

set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory("${HPVR_ROOT}/src/wand" "${CMAKE_CURRENT_BINARY_DIR}/hpvr_wand")
set_target_properties(hpvr_wand PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(native_app_glue STATIC
    "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c")
target_include_directories(native_app_glue PUBLIC
    "${ANDROID_NDK}/sources/android/native_app_glue")
target_compile_options(native_app_glue PRIVATE -Wall -Wextra -Werror
    -Wno-unused-parameter)

add_library(hpvr_quest_lifecycle STATIC
    "${HPVR_ROOT}/src/quest/src/quest_gesture.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_fire2.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_creature_director.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_snare_room.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_frontend.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_vr_menu.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_vr_panel.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_lev3_intro.cpp"  # Lev3_Intro census/lesson/flow
    "${HPVR_ROOT}/src/quest/src/quest_final_level.cpp"  # Lev5_Final level loader
    "${HPVR_ROOT}/src/quest/src/quest_frontend_flow.cpp"  # end-game flow and credits (quest_frontend.cpp)
    "${HPVR_ROOT}/src/quest/src/quest_snapes_office.cpp"  # Snapes_Office bean barrage
    "${HPVR_ROOT}/src/quest/src/quest_map_events.cpp"
    # Lev2_fire1 gameplay modules
    "${HPVR_ROOT}/src/quest/src/quest_fire_seeds.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_boulders.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_fire1_fire_crab.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_fire1_level.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_dungeon.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_dungeonb.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_fluffy_level.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_music_cache.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_particle_fx.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_world_fx.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_particle_render.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_lighting.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_lumos.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_lumos_challenge.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_level_scan.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_predungeon.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_sneak_ai.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_level_select.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_frontend_flow.cpp" # owned .int strings + glyph wrapping
    "${HPVR_ROOT}/src/quest/src/quest_lifecycle.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_spell_targets.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_troll_chapter.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_view.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_world_audio.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_cutscene_reachability.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_hogfront3.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_effect_mixer.cpp"
    # Lev2_Inc_B controllers
    "${HPVR_ROOT}/src/quest/src/quest_tentacula.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_spiky_bush.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_inc_b.cpp"
    # quest_spawn_visuals.cpp also needs map 7's quest_inc_b.cpp
    "${HPVR_ROOT}/src/quest/src/quest_projectile_visuals.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_spawn_visuals.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_mesh_swap.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_gameplay_visuals.cpp"
    "${HPVR_ROOT}/src/quest/src/quest_pawn_fx.cpp")
target_include_directories(hpvr_quest_lifecycle PUBLIC
    "${HPVR_ROOT}/src/quest/include")
target_compile_options(hpvr_quest_lifecycle PRIVATE
    -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(hpvr_quest_lifecycle PUBLIC hpvr_wand)
# Quidditch runtime (map 13, campaign flag kMapQuidditch).
# The portable sources are always built: the front end reads the commentary table.
option(HPVR_ENABLE_QUIDDITCH_RUNTIME "Build the map 13 Quidditch runtime glue" ON)
option(HPVR_SHIP_CAMPAIGN "Ship the full campaign (maps 6-29 as well as 0-5)" ON)
foreach(quid_source IN ITEMS path commentator pawn referee metadata match)
    target_sources(hpvr_quest_lifecycle PRIVATE "${HPVR_ROOT}/src/quest/src/quest_quid_${quid_source}.cpp")
endforeach()
target_sources(hpvr_quest_lifecycle PRIVATE "${HPVR_ROOT}/src/quest/src/quest_quid2_story.cpp")
# Campaign release switch, the same option as in src/quest/CMakeLists.txt: ON ships
# all 30 maps. It always defines the value (0 or 1); host tools and the APK must agree.
target_compile_definitions(hpvr_quest_lifecycle PUBLIC HPVR_SHIP_CAMPAIGN=$<BOOL:${HPVR_SHIP_CAMPAIGN}>)
if(HPVR_SHIP_CAMPAIGN)
    if(NOT HPVR_ENABLE_QUIDDITCH_RUNTIME)
        message(FATAL_ERROR "HPVR_SHIP_CAMPAIGN ships the Quidditch maps 13 and 21, which need HPVR_ENABLE_QUIDDITCH_RUNTIME=ON")
    endif()
endif()

add_library(hpvr_quest SHARED
    android_main.cpp
    quest_audio.cpp
    quest_reflections.cpp
    quest_planar_mirror.cpp
    quest_scene.cpp
    ${HPVR_GENERATED_SHADER_HEADERS}
    xr_vulkan_smoke.cpp)
target_compile_definitions(hpvr_quest PRIVATE
    XR_USE_PLATFORM_ANDROID
    XR_USE_GRAPHICS_API_VULKAN
    VK_USE_PLATFORM_ANDROID_KHR)
target_compile_options(hpvr_quest PRIVATE
    -Wall -Wextra -Wpedantic -Werror)
# Debug APKs only: honour debug.hpvr.developer_maps=1 (developer preview maps
# such as Lev2_Inc_A in LEVEL SELECT and on the map-5 exit). Release keeps it off.
option(HPVR_DEVELOPER_MAPS "Read the debug.hpvr.developer_maps system property" OFF)
if(HPVR_DEVELOPER_MAPS)
    target_compile_definitions(hpvr_quest PRIVATE HPVR_DEVELOPER_MAPS=1)
endif()
if(HPVR_ENABLE_QUIDDITCH_RUNTIME)
    target_compile_definitions(hpvr_quest PRIVATE HPVR_ENABLE_QUIDDITCH_RUNTIME=1)
else()
    target_compile_definitions(hpvr_quest PRIVATE HPVR_ENABLE_QUIDDITCH_RUNTIME=0)
endif()
target_include_directories(hpvr_quest PRIVATE "${HPVR_SHADER_GENERATED_DIR}")
target_link_libraries(hpvr_quest PRIVATE
    hpvr_wand
    hpvr_quest_lifecycle
    native_app_glue
    OpenXR::openxr_loader
    vulkan
    aaudio
    mediandk
    android
    log)

target_link_options(hpvr_quest PRIVATE "-u" "ANativeActivity_onCreate")
include("${HPVR_ROOT}/cmake/HPVRVoice.cmake")
hpvr_add_android_voice(hpvr_quest "${HPVR_ROOT}")

# Programs of the setup window (SetupJob.java). They are executables; Android only
# unpacks files named lib*.so from an APK.
foreach(tool IN ITEMS scene audio)
    if(tool STREQUAL "scene")
        set(tool_source "${HPVR_ROOT}/src/quest/tools/quest_prepare_assets.cpp")
    else()
        set(tool_source "${HPVR_ROOT}/src/quest/tools/quest_prepare_audio.cpp"
            "${HPVR_ROOT}/src/quest/src/quest_ambient_audio_plan.cpp")
    endif()
    add_executable(hpvr_prepare_${tool} ${tool_source})
    target_link_libraries(hpvr_prepare_${tool} PRIVATE hpvr_quest_lifecycle)
    target_compile_definitions(hpvr_prepare_${tool} PRIVATE HPVR_ENABLE_QUIDDITCH_RUNTIME=1)
    set_target_properties(hpvr_prepare_${tool} PROPERTIES
        PREFIX "lib" SUFFIX ".so" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}")
endforeach()
