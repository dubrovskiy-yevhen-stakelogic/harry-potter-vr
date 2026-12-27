# Harry Potter VR - PCVR (Windows x64, OpenXR + Vulkan).
#
# Builds the same runtime as the Quest APK (android/app/src/main/cpp) into
# hpvr_pcvr.exe. Android-only pieces are replaced by small Windows layers:
#   compat/android/log.h  -> pcvr_log.cpp (file + console log)
#   compat/aaudio/AAudio.h -> aaudio_wasapi.cpp (WASAPI output and microphone)
#   android_main.cpp      -> pcvr_main.cpp (desktop OpenXR host)
# Build with tools/workspace/BUILD-PCVR.ps1.
cmake_minimum_required(VERSION 3.25)
project(hpvr_pcvr LANGUAGES C CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The PCVR build targets Windows x64 only")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The voice runtime DLLs use the dynamic CRT; the release ships it app-local.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

get_filename_component(HPVR_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(HPVR_QUEST_CPP "${HPVR_ROOT}/android/app/src/main/cpp")
set(HPVR_PCVR_VERSION "0.0.0" CACHE STRING "Release version shown in the log")

find_package(Vulkan REQUIRED COMPONENTS glslc)

set(HPVR_OPENXR_ROOT "" CACHE PATH "OpenXR SDK with include/openxr and the x64 Release loader")
set(HPVR_OPENXR_LOADER_LIB "" CACHE FILEPATH "openxr_loader.lib (import library)")
set(HPVR_OPENXR_LOADER_DLL "" CACHE FILEPATH "openxr_loader.dll shipped beside the executable")
foreach(required IN ITEMS HPVR_OPENXR_ROOT HPVR_OPENXR_LOADER_LIB HPVR_OPENXR_LOADER_DLL)
    if(NOT EXISTS "${${required}}")
        message(FATAL_ERROR "${required} is not set or missing: '${${required}}'")
    endif()
endforeach()
add_library(OpenXR::openxr_loader SHARED IMPORTED)
set_target_properties(OpenXR::openxr_loader PROPERTIES
    IMPORTED_LOCATION "${HPVR_OPENXR_LOADER_DLL}"
    IMPORTED_IMPLIB "${HPVR_OPENXR_LOADER_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${HPVR_OPENXR_ROOT}/include")

# Shaders: identical GLSL and embedding as the Quest build; glslc comes from the Vulkan SDK.
set(HPVR_SHADER_SOURCE_DIR "${HPVR_QUEST_CPP}/shaders")
set(HPVR_SHADER_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(HPVR_GENERATED_SHADER_HEADERS)
function(hpvr_embed_shader source_file output_name symbol_name shader_stage)
    set(spv_file "${HPVR_SHADER_GENERATED_DIR}/${output_name}.spv")
    set(header_file "${HPVR_SHADER_GENERATED_DIR}/${output_name}.spv.h")
    add_custom_command(
        OUTPUT "${header_file}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${HPVR_SHADER_GENERATED_DIR}"
        COMMAND Vulkan::glslc -O -fshader-stage=${shader_stage}
                "${HPVR_SHADER_SOURCE_DIR}/${source_file}" -o "${spv_file}"
        COMMAND "${CMAKE_COMMAND}" "-DINPUT=${spv_file}" "-DOUTPUT=${header_file}" "-DSYMBOL=${symbol_name}"
                -P "${HPVR_QUEST_CPP}/cmake/embed_binary.cmake"
        DEPENDS
            "${HPVR_SHADER_SOURCE_DIR}/${source_file}"
            "${HPVR_SHADER_SOURCE_DIR}/reflection_hit_policy.h"
            "${HPVR_SHADER_SOURCE_DIR}/wood_reflection.h"
            "${HPVR_SHADER_SOURCE_DIR}/abyss_fog.h"
            "${HPVR_SHADER_SOURCE_DIR}/world_surface.h"
            "${HPVR_QUEST_CPP}/cmake/embed_binary.cmake"
        VERBATIM)
    set(HPVR_GENERATED_SHADER_HEADERS ${HPVR_GENERATED_SHADER_HEADERS} "${header_file}" PARENT_SCOPE)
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
add_subdirectory("${HPVR_ROOT}/src/quest" "${CMAKE_CURRENT_BINARY_DIR}/hpvr_quest")

# PC VR control hints in the shared front end (quest_frontend.cpp).
target_compile_definitions(hpvr_quest_lifecycle PRIVATE HPVR_PCVR=1)

include("${HPVR_ROOT}/cmake/HPVRVoice.cmake")
hpvr_add_voice_decoder("${HPVR_ROOT}")

add_executable(hpvr_pcvr
    src/pcvr_main.cpp
    src/pcvr_log.cpp
    src/pcvr_bench.cpp
    src/aaudio_wasapi.cpp
    src/hpvr_pcvr.rc
    "${HPVR_QUEST_CPP}/quest_audio.cpp"
    "${HPVR_QUEST_CPP}/quest_reflections.cpp"
    "${HPVR_QUEST_CPP}/quest_planar_mirror.cpp"
    "${HPVR_QUEST_CPP}/quest_scene.cpp"
    "${HPVR_QUEST_CPP}/quest_voice_cast_android.cpp"
    "${HPVR_QUEST_CPP}/xr_vulkan_smoke.cpp"
    ${HPVR_GENERATED_SHADER_HEADERS})
target_compile_definitions(hpvr_pcvr PRIVATE
    HPVR_PCVR=1
    HPVR_PCVR_VERSION="${HPVR_PCVR_VERSION}"
    XR_USE_GRAPHICS_API_VULKAN
    _CRT_SECURE_NO_WARNINGS
    _USE_MATH_DEFINES
    NOMINMAX
    WIN32_LEAN_AND_MEAN)
# Developer builds only: --developer-maps / HPVR_DEVELOPER_MAPS=1 unlock the
# unshipped developer-preview rows of the campaign table (Quest twin:
# debug.hpvr.developer_maps). Release packages keep it OFF.
option(HPVR_DEVELOPER_MAPS "Honour --developer-maps / HPVR_DEVELOPER_MAPS=1" OFF)
if(HPVR_DEVELOPER_MAPS)
    target_compile_definitions(hpvr_pcvr PRIVATE HPVR_DEVELOPER_MAPS=1)
endif()
# Bench builds only: draw along the headset path (world clusters, frustum culling, torch batching), so that
# picture tests on the PC say something about the Quest renderer.
option(HPVR_BENCH_QUEST_DRAW "Use the Quest draw path in a developer build" OFF)
if(HPVR_BENCH_QUEST_DRAW)
    if(NOT HPVR_DEVELOPER_MAPS)
        message(FATAL_ERROR "HPVR_BENCH_QUEST_DRAW needs HPVR_DEVELOPER_MAPS=ON: it is never part of a release")
    endif()
    target_compile_definitions(hpvr_pcvr PRIVATE HPVR_BENCH_QUEST_DRAW=1)
endif()
target_include_directories(hpvr_pcvr PRIVATE
    compat
    src
    "${HPVR_QUEST_CPP}"
    "${HPVR_SHADER_GENERATED_DIR}")
target_compile_options(hpvr_pcvr PRIVATE /W3 /utf-8 /permissive- /Zc:__cplusplus /EHsc /bigobj /MP)
target_link_libraries(hpvr_pcvr PRIVATE
    hpvr_wand
    hpvr_quest_lifecycle
    hpvr_voice_decoder
    OpenXR::openxr_loader
    Vulkan::Vulkan
    ole32
    shell32)
set_target_properties(hpvr_pcvr PROPERTIES OUTPUT_NAME "HarryPotterVR")
# The embedded resource manifest (UTF-8 code page) replaces the linker one.
target_link_options(hpvr_pcvr PRIVATE /MANIFEST:NO)
hpvr_copy_voice_runtime(hpvr_pcvr)
add_custom_command(TARGET hpvr_pcvr POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${HPVR_OPENXR_LOADER_DLL}" "$<TARGET_FILE_DIR:hpvr_pcvr>"
    VERBATIM)
