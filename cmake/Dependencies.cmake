if(PARTICLES_DEPENDENCY_PROVIDER STREQUAL "CONAN")
    find_package(Boost 1.87 CONFIG REQUIRED)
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

# Классический архив имеет единое дерево boost/. Нужны только заголовки;
# отсутствующий SOURCE_SUBDIR исключает сборку остальных библиотек Boost.
FetchContent_Declare(boost_headers
    URL https://archives.boost.io/release/1.87.0/source/boost_1_87_0.tar.bz2
    URL_HASH SHA256=af57be25cb4c4f4b413ed692fe378affb4352ea50fbe294a11ef548f4d527d89
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR particles_headers_only)
FetchContent_MakeAvailable(boost_headers)
add_library(particles_boost_headers INTERFACE)
target_include_directories(particles_boost_headers SYSTEM INTERFACE "${boost_headers_SOURCE_DIR}")
target_compile_definitions(particles_boost_headers INTERFACE BOOST_ALL_NO_LIB)
add_library(Boost::headers ALIAS particles_boost_headers)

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
