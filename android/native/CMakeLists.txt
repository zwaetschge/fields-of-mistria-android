cmake_minimum_required(VERSION 3.22)
project(fom_android C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../..)
set(RT ${ROOT}/runtime/src)
set(FOM_JIT_LIB "${ROOT}/jit/target/aarch64-linux-android/release/libfomjit.a" CACHE FILEPATH "Cranelift ARM64 static library")

# Enforce ARMv8.0-A baseline + 16-KiB ELF segment alignment across SDL3 and libmain.so
add_compile_options(-march=armv8-a -moutline-atomics)
add_link_options(-Wl,-z,max-page-size=16384)

# Build SDL3 3.4.8 shared library (SDLActivity loads libSDL3.so first)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
add_subdirectory(${ROOT}/third_party/SDL3-3.4.8 sdl3)

add_library(main SHARED
    android_main.c
    ${RT}/elf_loader.c
    ${RT}/fmt_sysv.c
    ${RT}/libc_bridge.c
    ${RT}/sdl3_bridge.c
    ${RT}/gl_thunks.c
    ${RT}/gl_bridge.c
    ${RT}/fmod_steam_bridge.c
)

target_include_directories(main PRIVATE ${RT})

# -fsigned-char: plain char is unsigned on ARM64 Linux/Android but signed on x86-64 Linux.
target_compile_options(main PRIVATE
    -O2
    -march=armv8-a
    -moutline-atomics
    -fwrapv
    -fno-strict-aliasing
    -ffp-contract=off
    -fsigned-char
    -Wall -Wextra
    -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
)

target_link_options(main PRIVATE
    -Wl,-z,max-page-size=16384
    -Wl,--export-dynamic
)

target_link_libraries(main PRIVATE
    SDL3::SDL3-shared
    "${FOM_JIT_LIB}"
    GLESv3
    EGL
    log
    android
    dl
    m
)
