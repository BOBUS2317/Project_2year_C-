# Измерение производительности

[К оглавлению документации](README.md)

## Сравнение скорости симуляции

```sh
./build/conan-build/bench/particles_bench --benchmark_filter='BM_(Smoke|Sparks)_(Scalar|AVX2)/' --benchmark_min_time=0.2s --benchmark_repetitions=7 --benchmark_enable_random_interleaving=true --benchmark_display_aggregates_only=true --benchmark_out=results.json --benchmark_out_format=json
```

Для каждого ядра используются одинаковые compile-time таблицы и параметры
эффекта, размеры 10 000, 10 003 и 100 000, шаг 1/120 с и вычисления в double.
Измеряется публичный update вместе с обходом пула, статистикой и retain;
не только арифметика изолированного регистра. Скалярный код не замедляется
специальными флагами запрета векторизации. Наполнение не входит в измерение;
каждые 100 кадров система перезапускается вне таймера, до смерти первых искр.
При отсутствии AVX2 соответствующие случаи пропускаются с сообщением.
Значения CI используются только для проверки запуска, не для вывода об ускорении.

Исходные измерения, условия и ограничения приведены в
[контрольном отчёте от 14.12.2026](../bench/results/simd-final-20261214.md):
шесть отношений медиан составили 3,045–3,383×. Сохранены семь случайно
чередующихся повторов каждого случая и коэффициенты вариации.
[История измерений](../bench/results/README.md) включает прежние результаты
ниже 3×. Этот порог подтверждён для конкретного контрольного запуска,
а не для любого процессора или заполнения пула.


## Сравнение аллокаторов

```sh
./build/conan-build/bench/particles_bench --benchmark_filter=BM_Allocate_ --benchmark_min_time=0.15s --benchmark_repetitions=7 --benchmark_enable_random_interleaving=true --benchmark_out=allocators.json --benchmark_out_format=json
```

Одна итерация выделяет 1000 массивов, конструирует в них частицы и возвращает
все участки: 1000 объектов при n=1 или 16 000 при n=16. Сравниваются
std::allocator, PoolSTLAllocator и ArenaAllocator. Подготовка ресурсов исключена
из времени; сброс арены после возврата всех массивов включён. Счётчик
requests/batch означает запросы к аллокатору, а не обращения к общему heap.

Allocation probe отдельно перехватывает глобальный operator new. Для одинаковых
партий из 1000 массивов int[16] он фиксирует 1000 вызовов у std::allocator
и 0 после подготовки у Pool/Arena. Пул подготавливается за 3 выделения, арена —
за 2. Проверяются 1000 партий; дополнительно 1000 векторов растут до 1000 int
через PoolSTLAllocator без новых выделений из общего heap.
Это не измерение системных вызовов ОС: malloc может обслуживать запросы из кеша.
Таблица времени, условия и исходные повторы находятся в
[отчёте по аллокаторам](../bench/results/README.md#poolstlallocator-arenaallocator-и-stdallocator).


## Boost и ключи ParticleHandle

`particles/simulation/particle_handle.hpp` содержит только публичный ключ: pool_id, slot,
generation и сравнение. Для хеширования подключите `particle_handle_hash.hpp`:

```cpp
#include <particles/simulation/particle_handle_hash.hpp>
#include <unordered_map>

std::unordered_map<particles::ParticleHandle, int,
                   boost::hash<particles::ParticleHandle>> labels;
```

Функция `particles::hash_value` находится через ADL и объединяет все три поля
с помощью boost::hash_combine. Равные ключи имеют равные хеши, коллизии различает
operator==. Слот другого пула или новое поколение того же слота — другой ключ.
Само число hash не является постоянным идентификатором для сохранения в файл
и может меняться с версией Boost или архитектурой.

В демо карта хранит подписи выбранных smoke/sparks частиц, вне update-цикла.
Хеширование не меняет структуру пула или правила жизни handles. Это
интеграция Boost.ContainerHash для собственного типа ключа; своя hash map
не требуется, поскольку собственные vector и list уже реализованы.
Используются только заголовки Boost: новых DLL или бинарных библиотек Boost нет.


## Сравнение ParticleVector и std::vector

```sh
./build/conan-build/bench/particles_bench --benchmark_filter='BM_(OwnVector|StdVector)_' --benchmark_min_time=0.15s --benchmark_repetitions=7 --benchmark_enable_random_interleaving=true --benchmark_out=vectors.json --benchmark_out_format=json
```

Матрица: по 1000/10 000 одинаковых Particle, одинаковый аллокатор внутри каждой
пары (std::allocator, PoolSTLAllocator или ArenaAllocator), три сценария:

- Grow: создание пустого вектора, push_back без reserve, уничтожение.
- ReservedFill: создание, reserve(N), заполнение и уничтожение, всё в таймере.
- Traverse: только чтение позиции x через range-based for и проверка суммы;
  подготовка вектора вне таймера. Используются собственные итераторы ParticleVector.

Подготовка ресурсов исключена. В Grow/ReservedFill сброс Arena включён после
уничтожения вектора. Pool имеет два блока по 2*N*sizeof(Particle), Arena —
8*N*sizeof(Particle)+4096 байт под остающиеся до reset прежние буферы.
Счётчик final_capacity показывает запас ёмкости после заполнения: политика
роста стандартного контейнера может различаться между реализациями STL.
Наличие reserve и стоимость аллокатора рассматриваются отдельно от обхода;
результат одного сценария не доказывает превосходство контейнера в целом.
Условия, таблица и исходные повторы сохранены в
[отчёте по контейнерам](../bench/results/container-comparison.md).
