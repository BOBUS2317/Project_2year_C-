if(PARTICLES_DEPENDENCY_PROVIDER STREQUAL "CONAN")
    # CMakeDeps создаёт конфигурации с теми же именами целей, что FetchContent.
    if(PARTICLES_BUILD_TESTS)
        find_package(GTest CONFIG REQUIRED)
    endif()
    if(PARTICLES_BUILD_BENCH)
        find_package(benchmark CONFIG REQUIRED)
    endif()
    return()
elseif(NOT PARTICLES_DEPENDENCY_PROVIDER STREQUAL "FETCHCONTENT")
    message(FATAL_ERROR "Unknown PARTICLES_DEPENDENCY_PROVIDER: ${PARTICLES_DEPENDENCY_PROVIDER}")
endif()

include(FetchContent)

# Фиксированные теги, а не main: сборка воспроизводима.

if(PARTICLES_BUILD_TESTS)
    FetchContent_Declare(googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.15.2
        GIT_SHALLOW    TRUE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK   OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

if(PARTICLES_BUILD_BENCH)
    FetchContent_Declare(benchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG        v1.9.1
        GIT_SHALLOW    TRUE)
    set(BENCHMARK_ENABLE_TESTING     OFF CACHE BOOL "" FORCE)  # иначе тянет свой gtest
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL     OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_WERROR      OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(benchmark)
endif()
