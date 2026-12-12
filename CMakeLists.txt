cmake_minimum_required(VERSION 3.25)

project(particles
    VERSION 0.1.0
    DESCRIPTION "Система частиц: AoSoA, SIMD, compile-time конфигурация"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)          # -std=c++23, а не -std=gnu++23
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # compile_commands.json для clangd

option(PARTICLES_BUILD_TESTS "Собирать тесты (GoogleTest)" ON)
option(PARTICLES_BUILD_BENCH "Собирать бенчмарки (Google Benchmark)" ON)
option(PARTICLES_SANITIZE    "ASan + UBSan для своих целей" OFF)
option(PARTICLES_NATIVE      "-march=native для своих целей" OFF)
option(PARTICLES_WARNINGS_AS_ERRORS "Предупреждения своих целей как ошибки" OFF)
set(PARTICLES_DEPENDENCY_PROVIDER "FETCHCONTENT" CACHE STRING
    "Источник зависимостей: FETCHCONTENT или CONAN")
set_property(CACHE PARTICLES_DEPENDENCY_PROVIDER PROPERTY STRINGS FETCHCONTENT CONAN)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Options)
include(Dependencies)

# Header-only библиотека: сама ничего не компилирует, но через INTERFACE
# передаёт include-путь и флаги (native/санитайзеры) всем, кто с ней линкуется.
add_library(particles INTERFACE)
add_library(particles::particles ALIAS particles)
target_include_directories(particles INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(particles INTERFACE cxx_std_23)
particles_apply_options(particles)

add_executable(particles_demo src/main.cpp)
target_link_libraries(particles_demo PRIVATE particles::particles)
particles_set_warnings(particles_demo)

if(PARTICLES_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(PARTICLES_BUILD_BENCH)
    add_subdirectory(bench)
endif()
