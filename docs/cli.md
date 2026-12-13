# Командный интерфейс

После сборки запускайте `particles_cli` из каталога сборки. На Windows —
`particles_cli.exe`. Без аргументов или с `--help` выводится справка без создания
файлов. Успех — код 0, ошибка — код 1 с сообщением в stderr.

```sh
./build/release/particles_cli demo
./build/release/particles_cli simulate --effect sparks --particles 10000 --steps 60 --dt 0.016666667 --backend auto
./build/release/particles_cli render --output out/frames --effect smoke --frames 24 --width 480 --height 320
./build/release/particles_cli brightness out/frames/smoke_0000.bmp out/brighter.bmp 20 --threads 4
./build/release/particles_cli tint out/brighter.bmp out/warm.bmp 1.2 0.8 0.5 --threads 4
./build/release/particles_cli overlay out/brighter.bmp out/warm.bmp out/mixed.bmp -10 20 0.5 --threads 4
```

Папка родителя выходного BMP должна существовать. Пути с пробелами заключайте
в кавычки. Имена выходных файлов в примерах должны быть свободны.

| Команда | Поведение |
|---|---|
| `demo` | прежняя числовая демонстрация памяти, handles, дыма/искр и Boost.Hash |
| `simulate` | один начальный пакет частиц, указанное число шагов, статистика без IO |
| `render` | непрерывная эмиссия с прогревом, экспорт последовательности BMP |
| `brightness INPUT OUTPUT OFFSET` | RGB + целое смещение −255…255 |
| `tint INPUT OUTPUT R G B` | конечные множители RGB 0…16 |
| `overlay INPUT LAYER OUTPUT X Y OPACITY` | source-over, int64 x/y, конечная opacity 0…1 |

У image-команд необязательный суффикс `--threads N`, N=1…64 (по умолчанию1).
N включает вызывающий поток. У BMP BI_RGB alpha не хранится: входные BMP
загружаются непрозрачными, а для overlay прозрачность задаёт общая OPACITY.
API Image позволяет создавать отдельные полупрозрачные пиксели программно.
CLI загружает слой до записи; выходной файл не должен существовать, в том числе
не может совпадать с входом. Проверка существования не является атомарным
резервированием имени: разные процессы должны выбирать разные пути.
Ошибка самого сохранения может оставить частичный новый файл.

`simulate`: effect smoke/sparks (по умолчанию smoke), particles1…100000
(default10000), steps1…100000 (default60), конечный dt0…10 (default1/60),
backend auto/scalar/avx2 (defaultauto). Дополнительно particles×steps≤100000000.
Это ограничение длительности учебного CLI; сам Engine не ограничен пресетами.
Явный avx2 на неподдерживаемой машине возвращает ошибку, auto выбирает доступное.
Числовая демонстрация обновляет один пакет; render выпускает частицы постоянно.

`particles_cli render --help` описывает настройки рендера. Старые
`particles_render` и `particles_demo` сохранены и используют те же функции
без запуска дочерних процессов. Экспорт кадров использует публичный Engine.
Image-команды представлены типобезопасным std::variant; std::visit вызывает
операцию ImageProcessor. Числа читаются from_chars с проверкой полного ввода,
NaN/Inf отклоняются. Пользовательский вывод формируется через std::format.

[Контракт Engine и expected](public-api.md) ·
[Точная арифметика обработки изображений и синхронизация](image-processing.md).
