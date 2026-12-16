cmake_minimum_required(VERSION 3.16)
project(hexahop C CXX)

# 由Gradle外部传入 -DSDL2_SRC=xxx 路径
if(NOT DEFINED SDL2_SRC)
    message(FATAL_ERROR "SDL2_SRC must be supplied by Gradle!")
endif()

# 安卓交叉编译，预置 SDL2 探测结果，加速首次构建（可选：文件不存在就跳过）
include(${SDL2_SRC}/../sdl_preset.cmake OPTIONAL)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)

add_subdirectory(${SDL2_SRC} build-sdl2)

set(GAME_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/game)
set(PLATFORM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/platform)

add_library(main SHARED
    ${PLATFORM_DIR}/gfx_android.cpp
    ${PLATFORM_DIR}/text_stb.cpp
    ${PLATFORM_DIR}/audio_android.cpp
    ${PLATFORM_DIR}/stb_vorbis.c
    ${GAME_DIR}/hex_puzzzle.cpp
    ${GAME_DIR}/system-directory.c
)

target_include_directories(main PRIVATE
    ${GAME_DIR}
    ${PLATFORM_DIR}
)

target_link_libraries(main SDL2::SDL2-static log)
