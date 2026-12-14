# Архитектура и маршрут чтения кода

[К оглавлению документации](README.md)

Проект состоит из C++-библиотеки `particles` и трёх запускаемых программ.
Приложения выбирают сценарий и работают с библиотекой; библиотека не зависит
от CLI, тестов или бенчмарков. Пространство имён основных типов — `particles`.

```text
apps/cli/main.cpp        particles_cli: все команды
apps/demo/main.cpp       particles_demo: числовая демонстрация
apps/render/main.cpp     particles_render: экспорт кадров
          │
          ▼
include/particles/engine.hpp + src/engine.cpp
          │                         │
          ▼                         ▼
simulation/                    image/
пул и обновление               кадры BMP и операции над пикселями
          │                         │
          └──────────┬──────────────┘
                     ▼
             core/ · memory/ · containers/
```

`particles_cli demo` и отдельная числовая демонстрация дополнительно показывают
низкоуровневые классы напрямую: это учебный сценарий проверки памяти и handles.
Общие сценарии находятся в `apps/demo/demo.cpp` и `apps/render/render_demo.cpp`;
объявления — в `apps/common/commands.hpp`. Файл `main.cpp` всегда содержит точку
входа соответствующей программы.

## Границы модулей

| Каталог заголовков | Ответственность | С чего начать |
|---|---|---|
| `core/` | Particle, POD/Concepts, конфигурация эмиттера, constexpr-генератор | [particle.hpp](../include/particles/core/particle.hpp), [initial_state.hpp](../include/particles/core/initial_state.hpp) |
| `memory/` | Выравнивание, выдача и возврат памяти, Pool/Arena | [pool_allocator.hpp](../include/particles/memory/pool_allocator.hpp) |
| `containers/` | Непрерывный вектор и невладеющий интрузивный список | [particle_vector.hpp](../include/particles/containers/particle_vector.hpp) |
| `simulation/` | AoSoA-блок, handles, пул, обновление и выбор SIMD | [particle_system.hpp](../include/particles/simulation/particle_system.hpp) |
| `image/` | Image/BMP, рендерер и многопоточные операции | [particle_renderer.hpp](../include/particles/image/particle_renderer.hpp) |
| `educational/` | Собственные учебные UniquePtr/SharedPtr/WeakPtr | [smart_ptr.hpp](../include/particles/educational/smart_ptr.hpp) |

Фасад [Engine](../include/particles/engine.hpp) скрывает состояние через PIMPL
и возвращает `std::expected` для операций, которые могут завершиться ошибкой.
Он использует стандартные умные указатели. Учебные указатели выделены в отдельный
модуль для демонстрации реализации владения.

Имена smoke/sparks принадлежат пресетам и приложениям. Пул, ядра обновления и
рендерер работают с общими данными; новые эффекты добавляются конфигурацией.

## Почему есть include и src

`include/particles/` содержит доступные потребителю заголовки. Определения
шаблонов и constexpr-функций находятся там, чтобы компилятор мог инстанцировать
их и вычислять стартовые состояния в вызывающем коде. Большой заголовок
шаблонного контейнера поэтому не имеет отдельного `.cpp`.

`src/` содержит компилируемую реализацию библиотеки. Внутри расположены
`simulation/` и `image/`, а реализация общего фасада — в `src/engine.cpp`.
AVX2-ядро компилируется отдельно с ISA-флагами; детектор CPU/ОС остаётся
в базовом объектном файле. Перенос этих функций в один `.cpp` нарушил бы
границу безопасного выбора SIMD.

Группировка по папкам не вводит новые пространства имён или виртуальные
иерархии. Связи задаются `#include`, типами и целями CMake.

## Остальные каталоги

- `tests/` повторяет модули библиотеки; в `integration/` находятся сквозные сценарии CLI и экспорта.
- `bench/` содержит C++-измерения; `bench/results/` — их исходные JSON и пояснения.
- `tools/` содержит Python-обвязку анализаторов, покрытия и построения графиков.
- `cmake/` описывает зависимости и параметры компиляции; корневой CMakeLists связывает цели.
- `.github/workflows/ci.yml` запускает сборки и проверки на Linux и Windows.
- `build/`, `out/` и `local/` — игнорируемые локальные данные, не исходники проекта.

## Порядок знакомства

1. [Карта требований](requirements.md) — что демонстрирует курсовой проект.
2. [Engine API](public-api.md) — как использовать библиотеку.
3. `core/particle.hpp` → `core/initial_state.hpp` — данные и compile-time подготовка.
4. `simulation/particle_block.hpp` → `particle_pool.hpp` → `particle_system.hpp` — размещение и жизненный цикл.
5. `simulation/scalar_update.hpp` → `src/simulation/update_avx2.cpp` — эталон и SIMD-реализация.
6. Соответствующие тесты в `tests/` и [результаты измерений](../bench/results/simd-final-20261214.md).

После реорганизации включения имеют вид `<particles/memory/pool_allocator.hpp>`
вместо `<particles/pool_allocator.hpp>`. Главный `<particles/engine.hpp>`, имена
типов, цели CMake и пути запуска программ сохранены. Старые отчёты измерений
содержат пути своей ревизии; они не являются инструкцией по текущему дереву.
