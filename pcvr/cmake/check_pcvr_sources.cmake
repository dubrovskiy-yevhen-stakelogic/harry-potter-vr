# Host test (cmake -P): the PCVR executable compiles the same shared runtime
# sources and shaders as the Quest APK. pcvr/CMakeLists.txt keeps its own list,
# so a .cpp or shader added to android/app/src/main/cpp/CMakeLists.txt must be
# added there too, or the PCVR build silently drifts / fails to link.
#   cmake -DHPVR_ROOT=<repo> -P pcvr/cmake/check_pcvr_sources.cmake
if(NOT HPVR_ROOT)
    message(FATAL_ERROR "HPVR_ROOT is required")
endif()
file(READ "${HPVR_ROOT}/android/app/src/main/cpp/CMakeLists.txt" quest_cmake)
file(READ "${HPVR_ROOT}/pcvr/CMakeLists.txt" pcvr_cmake)

# Quest: the hpvr_quest SHARED source block, android_main.cpp excluded (pcvr_main.cpp replaces it).
string(REGEX MATCH "add_library\\(hpvr_quest SHARED[^)]*\\)" quest_block "${quest_cmake}")
if(NOT quest_block)
    message(FATAL_ERROR "hpvr_quest SHARED block not found in the Android CMakeLists")
endif()
string(REGEX MATCHALL "[A-Za-z0-9_]+\\.cpp" quest_sources "${quest_block}")
list(REMOVE_ITEM quest_sources android_main.cpp)
string(REGEX MATCH "add_executable\\(hpvr_pcvr[^)]*\\)" pcvr_block "${pcvr_cmake}")
if(NOT pcvr_block)
    message(FATAL_ERROR "hpvr_pcvr executable block not found in pcvr/CMakeLists.txt")
endif()
set(missing)
foreach(source IN LISTS quest_sources)
    string(FIND "${pcvr_block}" "\${HPVR_QUEST_CPP}/${source}" found)
    if(found EQUAL -1)
        list(APPEND missing "${source}")
    endif()
endforeach()

# Shaders: every hpvr_embed_shader(...) line of the Quest build.
string(REGEX MATCHALL "hpvr_embed_shader\\([^)]*\\)" quest_shaders "${quest_cmake}")
list(LENGTH quest_shaders shader_count)
if(shader_count EQUAL 0)
    message(FATAL_ERROR "no hpvr_embed_shader calls found in the Android CMakeLists")
endif()
foreach(shader IN LISTS quest_shaders)
    string(FIND "${pcvr_cmake}" "${shader}" found)
    if(found EQUAL -1)
        list(APPEND missing "${shader}")
    endif()
endforeach()

if(missing)
    list(JOIN missing ", " text)
    message(FATAL_ERROR "PCVR_SOURCE_PARITY=FAIL missing in pcvr/CMakeLists.txt: ${text}")
endif()
list(LENGTH quest_sources source_count)
message(STATUS "PCVR_SOURCE_PARITY=PASS sources=${source_count} shaders=${shader_count}")
