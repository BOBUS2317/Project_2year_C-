# Флаги, которые относятся только к НАШИМ целям.
# Глобальный CMAKE_CXX_FLAGS не трогаем: он задел бы и GTest/Benchmark,
# собранные через FetchContent (их предупреждения нам не нужны).

# Предупреждения — PRIVATE: не протекают к тем, кто линкуется с целью.
function(particles_set_warnings target)
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Wpedantic
        -Wconversion -Wsign-conversion -Wshadow
        -Wold-style-cast -Wnon-virtual-dtor)
endfunction()

# Флаги, которые должны дойти до каждого потребителя библиотеки, — INTERFACE.
function(particles_apply_options target)
    if(PARTICLES_SANITIZE)
        if(MINGW)
            # libasan в MinGW-сборках GCC нет — линковка падает.
            message(FATAL_ERROR
                "Санитайзеры не поддерживаются MinGW. "
                "Используйте пресет debug в WSL/Linux или debug-win без них.")
        endif()
        set(_san -fsanitize=address,undefined -fno-omit-frame-pointer
                 -fno-sanitize-recover=undefined)  # UB = падение теста, а не строка в логе
        target_compile_options(${target} INTERFACE ${_san})
        target_link_options(${target} INTERFACE ${_san})
    endif()

    if(PARTICLES_NATIVE)
        target_compile_options(${target} INTERFACE -march=native)
    endif()

    if(MINGW)
        # Статический рантайм: .exe запускается без DLL из msys64/mingw64/bin
        # в PATH. Иначе gtest_discover_tests падает, запуская тест при сборке.
        target_link_options(${target} INTERFACE -static)
    endif()
endfunction()
