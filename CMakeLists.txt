cmake_minimum_required(VERSION 3.16)

set(CMAKE_TOOLCHAIN_FILE "${CMAKE_SOURCE_DIR}/sys/cmake/toolchain.cmake")
project(Hakkun-Example VERSION 1.0 LANGUAGES ASM C CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(config/config.cmake)

file(GLOB_RECURSE SOURCES_ASM ${PROJECT_SOURCE_DIR}/src/*.S)
file(GLOB_RECURSE SOURCES_C ${PROJECT_SOURCE_DIR}/src/*.c)
file(GLOB_RECURSE SOURCES_CXX ${PROJECT_SOURCE_DIR}/src/*.cpp)
set(SOURCES ${SOURCES_ASM} ${SOURCES_C} ${SOURCES_CXX})
add_executable(${PROJECT_NAME} ${SOURCES})
include_directories(include/sead)
include_directories(include/al)
include_directories(include/game)
include_directories(lib/imgui)

# libsm64 (the SM64 decomp as a library, with this mod's changes): Mario 64. Its data is in a heap of its own (src/sm64/heap.cpp)
set(LIBSM64_DIR "${CMAKE_SOURCE_DIR}/libsm64")
file(GLOB LIBSM64_SOURCES
    ${LIBSM64_DIR}/src/*.c ${LIBSM64_DIR}/src/decomp/*.c ${LIBSM64_DIR}/src/decomp/engine/*.c
    ${LIBSM64_DIR}/src/decomp/include/PR/*.c ${LIBSM64_DIR}/src/decomp/game/*.c ${LIBSM64_DIR}/src/decomp/pc/*.c
    ${LIBSM64_DIR}/src/decomp/pc/audio/*.c ${LIBSM64_DIR}/src/decomp/mario/*.c ${LIBSM64_DIR}/src/decomp/tools/*.c
    ${LIBSM64_DIR}/src/decomp/audio/*.c)
if (NOT EXISTS ${LIBSM64_DIR}/src/decomp/mario/geo.inc.c)
    message(FATAL_ERROR "Mario 64's model is missing: run libsm64/import-mario-geo.py (see README.md)")
endif()
add_library(sm64 STATIC ${LIBSM64_SOURCES})
target_compile_definitions(sm64 PRIVATE GBI_FLOATS VERSION_US NO_SEGMENTED_MEMORY
    malloc=sm64_malloc calloc=sm64_calloc realloc=sm64_realloc free=sm64_free)
target_compile_options(sm64 PRIVATE -O2 -w -fno-strict-aliasing -ffunction-sections -fdata-sections -fvisibility=hidden)
target_include_directories(sm64 PRIVATE ${LIBSM64_DIR}/src/decomp/include ${LIBSM64_DIR}/src)
target_include_directories(${PROJECT_NAME} PRIVATE ${LIBSM64_DIR}/src)
target_link_libraries(${PROJECT_NAME} PRIVATE sm64)

include(sys/cmake/module.cmake)
include(sys/cmake/deploy.cmake)
include(sys/cmake/sail.cmake)
usesail(${PROJECT_NAME})

# the game files: the characters, Mario 64's materials and his power meter in the life gauges go next to the exefs
option(BUNDLE_MODELS "Copy the downloaded costume packs (costumes stuff) into the mod. OFF: whoever installs it downloads them" ON)
add_custom_target(romfs ALL
    COMMAND python3 -I ${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy_romfs.py ${CMAKE_CURRENT_BINARY_DIR}/sd/atmosphere/contents/0100000000010000/romfs $<$<NOT:$<BOOL:${BUNDLE_MODELS}>>:--no-models>
    COMMAND_EXPAND_LISTS
    VERBATIM
)
add_dependencies(romfs ${PROJECT_NAME})
