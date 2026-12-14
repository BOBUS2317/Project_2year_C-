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
option(PARTICLES_COVERAGE "Clang source-based coverage (Linux)" OFF)
option(PARTICLES_NATIVE      "-march=native для своих целей" OFF)
option(PARTICLES_WARNINGS_AS_ERRORS "Предупреждения своих целей как ошибки" OFF)
option(PARTICLES_ENABLE_AVX2 "Собирать отдельное AVX2-ядро на x86" ON)
set(PARTICLES_DEPENDENCY_PROVIDER "FETCHCONTENT" CACHE STRING
    "Источник зависимостей: FETCHCONTENT или CONAN")
set_property(CACHE PARTICLES_DEPENDENCY_PROVIDER PROPERTY STRINGS FETCHCONTENT CONAN)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Options)
include(CheckCXXSourceCompiles)
check_cxx_source_compiles("#include <expected>
int main() { std::expected<int, int> value(1); return value.value() - 1; }"
    PARTICLES_HAS_STD_EXPECTED)
if(NOT PARTICLES_HAS_STD_EXPECTED)
    message(FATAL_ERROR
        "C++23 std::expected is required. Use GCC 13+, Clang 19+ with libstdc++ 13+, "
        "or a recent MSVC/STL. Check the compiler AND its standard library.")
endif()
include(Dependencies)
find_package(Threads REQUIRED)

# Детектор CPU компилируется без AVX; специализированное ядро — отдельно.
add_library(particles STATIC src/update_backend.cpp src/suik_image.cpp
    src/particle_renderer.cpp src/image_processor.cpp src/engine.cpp)
add_library(particles::particles ALIAS particles)
target_include_directories(particles PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(particles PUBLIC cxx_std_23)
target_link_libraries(particles PUBLIC Boost::headers Threads::Threads)
particles_apply_options(particles)
particles_set_warnings(particles)
set_target_properties(particles PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)

if(PARTICLES_ENABLE_AVX2 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|i[3-6]86)$"
   AND NOT CMAKE_GENERATOR_PLATFORM MATCHES "[Aa][Rr][Mm]")
    target_sources(particles PRIVATE src/update_avx2.cpp)
    target_compile_definitions(particles PRIVATE PARTICLES_HAS_AVX2=1)
    if(MSVC)
        set_source_files_properties(src/update_avx2.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX2;/GL-")
    else()
        set_source_files_properties(src/update_avx2.cpp PROPERTIES COMPILE_OPTIONS "-mavx2;-mno-fma;-fno-lto")
    endif()
endif()

add_library(particles_examples STATIC src/main.cpp src/render_demo.cpp)
target_link_libraries(particles_examples PUBLIC particles::particles)
particles_set_warnings(particles_examples)

add_executable(particles_demo src/demo_main.cpp)
target_link_libraries(particles_demo PRIVATE particles_examples)
particles_set_warnings(particles_demo)

add_executable(particles_render src/render_main.cpp)
target_link_libraries(particles_render PRIVATE particles_examples)
particles_set_warnings(particles_render)

add_executable(particles_cli src/cli.cpp)
target_link_libraries(particles_cli PRIVATE particles_examples)
particles_set_warnings(particles_cli)

if(PARTICLES_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(PARTICLES_BUILD_BENCH)
    add_subdirectory(bench)
endif()
