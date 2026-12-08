cmake_minimum_required(VERSION 3.22)
project(fom_host C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Build SDL3 3.4.8 statically from third_party/SDL3-3.4.8
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
set(SDL_WAYLAND OFF CACHE BOOL "" FORCE)
set(SDL_PIPEWIRE OFF CACHE BOOL "" FORCE)
set(SDL_PULSEAUDIO OFF CACHE BOOL "" FORCE)
set(SDL_ALSA OFF CACHE BOOL "" FORCE)
set(SDL_JACK OFF CACHE BOOL "" FORCE)
set(SDL_SNDIO OFF CACHE BOOL "" FORCE)
set(SDL_DISKAUDIO ON CACHE BOOL "" FORCE)
set(SDL_DUMMYAUDIO ON CACHE BOOL "" FORCE)
set(SDL_DUMMYVIDEO ON CACHE BOOL "" FORCE)
set(SDL_OFFSCREEN ON CACHE BOOL "" FORCE)
set(SDL_X11 ON CACHE BOOL "" FORCE)
set(SDL_OPENGL ON CACHE BOOL "" FORCE)
set(SDL_OPENGLES ON CACHE BOOL "" FORCE)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../third_party/SDL3-3.4.8 ${CMAKE_BINARY_DIR}/sdl3 EXCLUDE_FROM_ALL)

set(RT ${CMAKE_CURRENT_SOURCE_DIR}/../runtime/src)
set(JIT_LIB ${CMAKE_CURRENT_SOURCE_DIR}/../jit/target/release/libfomjit.a)

add_executable(fom-host
    main.c
    ${RT}/elf_loader.c
    ${RT}/fmt_sysv.c
    ${RT}/libc_bridge.c
    ${RT}/sdl3_bridge.c
    ${RT}/gl_thunks.c
    ${RT}/gl_bridge.c
    ${RT}/fmod_steam_bridge.c
)

target_include_directories(fom-host PRIVATE ${RT})
target_compile_options(fom-host PRIVATE -O2 -fPIE -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare)
target_link_options(fom-host PRIVATE -pie -Wl,--export-dynamic)

target_link_libraries(fom-host PRIVATE
    SDL3::SDL3-static
    ${JIT_LIB}
    pthread
    dl
    m
)
