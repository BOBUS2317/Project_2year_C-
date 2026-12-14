# Инструменты разработчика

Эти скрипты обслуживают C++-проект. Они не участвуют в расчёте частиц и
не нужны для запуска собранных программ. Команды выполняются из корня проекта.

| Скрипт | Назначение | Зависимости |
|---|---|---|
| `check_cpp.py` | Проверяет форматирование или запускает статический анализ собственного C++-кода | Python 3.10+, Git, clang-format / clang-tidy |
| `coverage.py` | Запускает CTest, собирает профили LLVM и проверяет порог покрытия | Python 3.10+, Clang-сборка, llvm-cov, llvm-profdata |
| `report_simd.py` | Читает JSON Google Benchmark, проверяет полноту повторов и считает ускорение | Python 3.10+, стандартная библиотека |
| `plot_image_threads.py` | Строит PNG/SVG по результатам измерения потоков | Python 3.10+, matplotlib |

```sh
python tools/check_cpp.py format
python tools/check_cpp.py tidy --build build/release --tool clang-tidy-19
python tools/coverage.py build/coverage --minimum 70
python tools/report_simd.py bench/results/simd-final-20261214.json --minimum 3
python tools/plot_image_threads.py bench/results/ryzen-5825u-image-threads.json
```

Для проверки форматирования используется clang-format 19.1.7. Для покрытия
нужна отдельная сборка с `PARTICLES_COVERAGE=ON`; версии Clang и инструментов
LLVM должны совпадать. [Подробная методика](../docs/quality/README.md).

`conanfile.py` в корне — рецепт зависимостей Conan, который использует Python
как язык описания пакетов. Генераторов текстов и документов в публичном проекте нет.
