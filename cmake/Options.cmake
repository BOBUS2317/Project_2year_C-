# Флаги, которые относятся только к НАШИМ целям.
# Глобальный CMAKE_CXX_FLAGS не трогаем: он задел бы и GTest/Benchmark,
# собранные через FetchContent (их предупреждения нам не нужны).

# Предупреждения — PRIVATE: не протекают к тем, кто линкуется с целью.
function(particles_set_warnings target)
    if(MSVC)
        # alignas намеренно добавляет padding в SIMD-layout и тестовых типах.
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /wd4324)
        if(PARTICLES_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic
            -Wconversion -Wsign-conversion -Wshadow
            -Wold-style-cast -Wnon-virtual-dtor)
        if(PARTICLES_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# Флаги для библиотеки и её потребителей. Одинаковая FP-семантика обоих ядер.
function(particles_apply_options target)
    if(MSVC)
        target_compile_options(${target} PUBLIC /fp:precise)
    else()
        target_compile_options(${target} PUBLIC -ffp-contract=off)
    endif()
    if(PARTICLES_SANITIZE)
        if(MINGW OR MSVC)
            # MinGW не поставляет libasan; MSVC не поддерживает эту пару флагов.
            message(FATAL_ERROR
                "Этот режим ASan+UBSan поддерживается только GCC/Clang на Linux. "
                "Используйте пресет debug в WSL/Linux или debug-win без них.")
        endif()
        set(_san -fsanitize=address,undefined -fno-omit-frame-pointer
                 -fno-sanitize-recover=undefined)  # UB = падение теста, а не строка в логе
        target_compile_options(${target} PUBLIC ${_san})
        target_link_options(${target} PUBLIC ${_san})
    endif()

    if(PARTICLES_COVERAGE)
        if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR WIN32)
            message(FATAL_ERROR "PARTICLES_COVERAGE requires Clang on Linux")
        endif()
        if(PARTICLES_SANITIZE)
            message(FATAL_ERROR "Use separate coverage and sanitizer builds")
        endif()
        target_compile_options(${target} PUBLIC -fprofile-instr-generate -fcoverage-mapping)
        target_link_options(${target} PUBLIC -fprofile-instr-generate -fcoverage-mapping)
    endif()

    if(PARTICLES_NATIVE)
        if(MSVC)
            message(FATAL_ERROR
                "PARTICLES_NATIVE requires GCC/Clang; leave it OFF for portable MSVC builds.")
        endif()
        target_compile_options(${target} PUBLIC -march=native)
    endif()

    if(MINGW)
        # Статический рантайм: .exe запускается без DLL из msys64/mingw64/bin
        # в PATH. Иначе gtest_discover_tests падает, запуская тест при сборке.
        target_link_options(${target} PUBLIC -static)
    endif()
endfunction()
