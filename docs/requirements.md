# Требования и их реализация

[К оглавлению документации](README.md)

Основная тема — вариант 6: система частиц с SIMD-оптимизацией и compile-time
конфигурацией. Общие учебные требования курса представлены контейнерами,
аллокаторами, умными указателями, изображениями, потоками и публичным API.

## Основное задание

| Требование | Реализация | Проверка |
|---|---|---|
| Скорость, время жизни и цвет задаются constexpr | [EmitterConfig](../include/particles/core/config.hpp), [generate_initial_states](../include/particles/core/initial_state.hpp), [пресеты](../include/particles/simulation/effect_presets.hpp) | [initial_state_test.cpp](../tests/core/initial_state_test.cpp), static_assert |
| SIMD-обработка позиций и цветов | [AVX2-ядро](../src/simulation/update_avx2.cpp), [скалярный эталон](../include/particles/simulation/scalar_update.hpp) | [simd_update_test.cpp](../tests/simulation/simd_update_test.cpp): поля, маски, хвосты и численные ошибки |
| Concepts допускают только POD-частицы | [PODParticle](../include/particles/core/concepts.hpp) | [particle_test.cpp](../tests/core/particle_test.cpp), отрицательные проверки типов |
| Пул под управлением std::unique_ptr с собственным выделением памяти | [PoolAllocator](../include/particles/memory/pool_allocator.hpp), [ParticlePool](../include/particles/simulation/particle_pool.hpp) | [pool_allocator_test.cpp](../tests/memory/pool_allocator_test.cpp), [particle_pool_test.cpp](../tests/simulation/particle_pool_test.cpp) |
| Бенчмарк против scalar | [simulation_bench.cpp](../bench/simulation_bench.cpp), одинаковые сценарии Smoke/Sparks | [Методика, шесть пар и сырые повторы](../bench/results/simd-final-20261214.md) |

Использованы интринсики AVX2. Проверяются возможности CPU и ОС; при отсутствии
нужной ISA выбирается скалярный путь. Внутри одного AoSoA-блока находятся восемь
float-дорожек; вычисления SIMD ведутся двумя группами по четыре double-значения.

## Дополнительные учебные части

| Область | Где смотреть |
|---|---|
| Собственные вектор и интрузивный список | [containers/](../include/particles/containers/), [сравнение со std::vector](../bench/results/container-comparison.md) |
| Выравнивание, Pool/Arena и STL-аллокаторы | [memory/](../include/particles/memory/), [бенчмарки аллокаторов](../bench/allocator_bench.cpp) |
| Учебные UniquePtr/SharedPtr/WeakPtr | [educational/smart_ptr.hpp](../include/particles/educational/smart_ptr.hpp), [тесты](../tests/educational/smart_ptr_test.cpp) |
| Загрузка BMP, рендер, операции над пикселями | [image/](../include/particles/image/), [документация](rendering.md) |
| jthread, latch и barrier | [image_processor.cpp](../src/image/image_processor.cpp), [тесты](../tests/image/image_processor_test.cpp) |
| PIMPL, expected, optional, variant | [engine.hpp](../include/particles/engine.hpp), [engine.cpp](../src/engine.cpp), [CLI](../apps/cli/main.cpp) |
| Внешние библиотеки и Conan | [conanfile.py](../conanfile.py), [зависимости CMake](../cmake/Dependencies.cmake) |
| Форматирование, анализ, покрытие и CI | [Методика качества](quality/README.md), [workflow](../.github/workflows/ci.yml) |

Дым и искры используют общие обновление и рендер; различаются настройками.
Ограничения текущей модели: независимые частицы, без столкновений и
газодинамики; ортографическая XY-визуализация в BMP без графического окна.
