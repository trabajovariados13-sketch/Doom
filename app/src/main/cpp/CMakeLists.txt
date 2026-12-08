cmake_minimum_required(VERSION 3.10)
project(doomport C)

file(GLOB ENGINE_SRC   ${CMAKE_SOURCE_DIR}/engine/*.c)
file(GLOB PLATFORM_SRC ${CMAKE_SOURCE_DIR}/platform/*.c)

add_library(doom SHARED ${ENGINE_SRC} ${PLATFORM_SRC})

target_include_directories(doom PRIVATE engine platform)
target_compile_definitions(doom PRIVATE NORMALUNIX LINUX)
# 1997 C code: old-style declarations/globals. gnu99 + -fcommon keep it building;
# -w silences the (many, harmless) legacy warnings.
target_compile_options(doom PRIVATE -std=gnu99 -O2 -fcommon -fno-strict-aliasing -w)

target_link_libraries(doom android log aaudio m)
