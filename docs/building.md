# Сборка и запуск

[К оглавлению документации](README.md) · [Команды программы](cli.md)

## Инструменты и зависимости

Нужны CMake 3.25+, Ninja и компилятор C++23 с реализацией `std::expected`:
GCC 13+, Clang 19+ с libstdc++ 13+ либо современный MSVC/STL. CMake проверяет
доступность типа пробной компиляцией. Компилятор и стандартная библиотека
должны быть совместимы; одного флага `-std=c++23` недостаточно.

Есть два способа получения зависимостей:

| Способ | Когда использовать | Пакеты |
|---|---|---|
| FetchContent, по умолчанию | Быстрый запуск на Linux/MinGW через пресеты CMake | GoogleTest 1.15.2, Google Benchmark 1.9.1, Boost 1.87.0 |
| Conan 2 | Пакетная сборка, включая MSVC и Linux CI | GoogleTest 1.15.0, Google Benchmark 1.9.1, Boost 1.87.0 |

Оба пути используют один набор собственных тестов. При первой загрузке
зависимостей требуется сеть. Python нужен для Conan и инструментов проверки;
готовые исполняемые файлы используют C++-код.

## Быстрая сборка через FetchContent

Команды выполняются из корня проекта:

```sh
cmake --preset release
cmake --build --preset release --parallel 2
ctest --preset release
./build/release/particles_cli --help
```

Для Windows/MinGW используйте среду MSYS2 MINGW64 с установленными GCC,
CMake, Ninja и Git; добавьте `.exe` к исполняемому файлу. Для MSVC используйте
маршрут Conan ниже: именно он проверяется в Windows/MSVC CI.

| Пресет | Назначение | Каталог |
|---|---|---|
| `release` | Оптимизированная переносимая сборка, Linux/Windows | `build/release` |
| `debug` | Debug + ASan/UBSan, Linux/WSL | `build/debug` |
| `debug-win` | Debug без санитайзеров, Windows/MinGW | `build/debug-win` |

Для Debug замените имя пресета во всех трёх командах configure/build/test.
Для изменения компилятора или способа получения зависимостей используйте
новый каталог сборки.

## Сборка через Conan 2

Установите Conan 2, CMake и Ninja в доступное окружение. Если профиль Conan
ещё не создан, выполните `conan profile detect` и проверьте его компилятор.
Не перезаписывайте уже настроенный профиль автоматически.

```sh
conan install . --output-folder=build/conan-release -s build_type=Release -s compiler.cppstd=23 --build=missing
cmake -S . -B build/conan-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=build/conan-release/conan_toolchain.cmake -DPARTICLES_WARNINGS_AS_ERRORS=ON
cmake --build build/conan-build --parallel 2
ctest --test-dir build/conan-build --output-on-failure --no-tests=error
./build/conan-build/particles_cli --help
```

На Windows/MSVC добавьте к `conan install`
`-c tools.cmake.cmaketoolchain:generator=Ninja`, чтобы зависимости использовали
тот же генератор. Запускайте команды в консоли с настроенными путями MSVC.
В PowerShell программа запускается как `.\build\conan-build\particles_cli.exe`.

Для Debug задайте `-s build_type=Debug` и `-DCMAKE_BUILD_TYPE=Debug`, используя
новые каталоги зависимостей и сборки. Чтобы не получать тесты и бенчмарки,
передайте Conan `-o "&:with_tests=False" -o "&:with_bench=False"`.

## Цели и параметры CMake

Библиотека — `particles::particles`. Программы `particles_cli`, `particles_demo`
и `particles_render` остаются в корне каталога сборки; бенчмарк находится в
`bench/particles_bench`. Тесты запускаются через CTest.

| Параметр | По умолчанию | Назначение |
|---|---|---|
| `PARTICLES_BUILD_TESTS` | ON | Сборка GoogleTest и сквозных проверок |
| `PARTICLES_BUILD_BENCH` | ON | Сборка Google Benchmark |
| `PARTICLES_ENABLE_AVX2` | ON | Сборка отдельного ядра на x86, с выбором при запуске |
| `PARTICLES_SANITIZE` | OFF | ASan/UBSan для GCC/Clang на Linux |
| `PARTICLES_COVERAGE` | OFF | Отдельная Clang/LLVM-сборка для покрытия |
| `PARTICLES_WARNINGS_AS_ERRORS` | OFF | Ошибки при предупреждениях собственного кода |
| `PARTICLES_NATIVE` | OFF | Локальный эксперимент с -march=native, GCC/Clang |

У `release` параметр NATIVE выключен: доступность AVX2 определяется при запуске,
а ISA-флаги применяются только к специализированному `.cpp`. В режиме scalar-only
пять AVX2-тестов явно пропускаются. На MSVC оставьте NATIVE и режим ASan/UBSan
выключенными. Санитайзеры и покрытие требуют отдельных сборок.

При сборке Google Benchmark 1.9.1 компилятором Clang 23 наблюдалась ошибка
upstream вокруг `__COUNTER__` и `-pedantic-errors`. Для локальной проверки
библиотеки этим компилятором можно отключить benchmark; штатный CI проверяет
его с Clang 19. [Проверки качества и инструменты LLVM](quality/README.md).
