# ParticleVector и std::vector: измерения 12 декабря 2026

AMD Ryzen 7 5825U, Linux x86-64, GCC 16.2.1, C++23 Release (-O3),
PARTICLES_NATIVE=OFF, Google Benchmark 1.9.1. CPU 2, случайное чередование,
7 повторов по >=0,15 с. В таблице — медианы CPU time в микросекундах.
Own/Std >1 означает большее время у ParticleVector, <1 — меньшее.

| Сценарий | Аллокатор | N | ParticleVector, мкс | std::vector, мкс | Own/Std |
|---|---|---:|---:|---:|---:|
| Grow | Std | 1000 | 2,834 | 2,304 | 1,230 |
| Grow | Std | 10000 | 37,812 | 32,957 | 1,147 |
| Grow | Pool | 1000 | 2,832 | 2,370 | 1,195 |
| Grow | Pool | 10000 | 41,261 | 39,427 | 1,047 |
| Grow | Arena | 1000 | 2,564 | 3,335 | 0,769 |
| Grow | Arena | 10000 | 39,359 | 35,992 | 1,094 |
| ReservedFill | Std | 1000 | 1,490 | 1,481 | 1,006 |
| ReservedFill | Std | 10000 | 16,466 | 15,086 | 1,091 |
| ReservedFill | Pool | 1000 | 1,887 | 1,356 | 1,392 |
| ReservedFill | Pool | 10000 | 19,291 | 14,081 | 1,370 |
| ReservedFill | Arena | 1000 | 1,608 | 1,394 | 1,153 |
| ReservedFill | Arena | 10000 | 15,792 | 14,652 | 1,078 |
| Traverse | Std | 1000 | 0,756 | 0,936 | 0,807 |
| Traverse | Std | 10000 | 7,784 | 9,561 | 0,814 |
| Traverse | Pool | 1000 | 0,812 | 0,807 | 1,006 |
| Traverse | Pool | 10000 | 7,683 | 8,268 | 0,929 |
| Traverse | Arena | 1000 | 0,723 | 0,724 | 0,998 |
| Traverse | Arena | 10000 | 9,180 | 7,986 | 1,150 |

## Условия и ограничения

- В каждой паре один тип аллокатора и одинаковые последовательности Particle.
- Grow включает создание, push_back без reserve и уничтожение вектора.
- ReservedFill включает создание, reserve(N), заполнение и уничтожение.
- Traverse измеряет только чтение x через range-based for и проверку суммы;
  заполнение исключено из времени. Проверка не выявила ошибок ни в одном случае.
- Подготовка Pool/Arena исключена. В Grow/ReservedFill сброс Arena включён
  после уничтожения вектора. Нулевые heap-запросы не означают бесплатного
  предвыделения: Pool резервирует 2 блока по 2*N*sizeof(Particle), Arena —
  8*N*sizeof(Particle)+4096 байт.
- На этом libstdc++ конечная capacity в Grow равна 1024/16384, с reserve —
  1000/10000 у обоих контейнеров. Другие реализации STL могут расти иначе.
- Частота CPU регулируется автоматически. Коэффициент вариации CPU time
  составляет 1,7–31,7%; небольшие различия и единичные выигрыши нельзя
  уверенно приписывать контейнеру. Это исходная серия, не доверительные интервалы.

При резервировании ёмкости отсутствуют повторные переносы во время роста.
Таблица показывает, как это отражается на данном сценарии; общего преимущества
одного контейнера по всем нагрузкам эти данные не доказывают.

[Все повторы, статистика и final_capacity](ryzen-5825u-own-vector-vs-std.json).

## Воспроизведение

```sh
taskset -c 2 ./build/linux-conan-release/bench/particles_bench --benchmark_filter='BM_(OwnVector|StdVector)_' --benchmark_min_time=0.15s --benchmark_repetitions=7 --benchmark_enable_random_interleaving=true --benchmark_display_aggregates_only=true --benchmark_out=vectors.json --benchmark_out_format=json
```

Номер CPU должен быть доступен процессу; taskset применяется на Linux.
Числа CI используются для проверки запуска, не для вывода о производительности.
