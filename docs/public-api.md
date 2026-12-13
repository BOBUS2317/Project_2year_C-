# Публичный API

`particles/engine.hpp` — фасад универсальной системы. В заголовке нет определения
Impl, ParticlePool или ParticleSystem. Реализация владеет ParticleSystem в `.cpp`;
пул, ISA-dispatch и структуры хранения не доступны через фасад.
Существующий низкоуровневый API сохранён для учебных тестов и бенчмарков.

```cpp
#include <particles/engine.hpp>
using namespace particles;
auto engine = Engine::create({10000, kDefaultUpdateConfig, UpdateBackend::automatic});
if (!engine) { /* engine.error().code / message */ return; }
Particle p{{0,0,0}, {0,1,0}, 5, {1,1,1,1}};
auto born = engine->spawn(p);
if (!born) { /* неверные данные или другая ошибка */ return; }
if (!*born) { /* пул заполнен */ return; }
auto step = engine->update(1.0f / 60);
if (!step) { /* ошибка шага */ return; }
auto snapshot = engine->get(**born); // optional<Particle>, копия состояния.
suik::Image image(480, 320);
auto rendered = engine->render(image);
if (!rendered) { return; }
auto saved = write_image(image, "frame.bmp");
if (!saved) { /* ошибка IO */ }
```

Это фрагмент внутри функции; smoke/sparks — готовые конфигурации, но Engine
принимает любые валидные Particle, UpdateConfig и таблицы состояний.
Он сам не задаёт частоту эмиссии и не привязывает алгоритм к именам эффектов.

`Result<T>` — `std::expected<T, Error>`. Error содержит категорию и статическую
строку: возврат ошибки не требует выделения памяти и не хранит `what()`
уже уничтоженного исключения. Все операции фасада noexcept. Ошибки аргументов,
нехватка памяти, исчерпание ресурсов, BMP/IO и moved-from различаются кодом.
Неизвестные внутренние исключения преобразуются в internal. Сообщения намеренно
стабильные и краткие, детали форматов доступны в низкоуровневом SuikImage API.
`read_image`/`write_image` оборачивают загрузку/сохранение; write_image перезаписывает
путь по контракту save_bmp. CLI отдельно запрещает существующий выходной файл.

`spawn` возвращает expected<optional<ParticleHandle>,Error>: отсутствие места —
штатный пустой optional, ошибочные данные — unexpected. `get` возвращает копию
или nullopt для устаревшего/чужого handle; `kill` — bool. Spawn из таблицы
продвигает cursor только после успешного добавления. Clear делает handles
недействительными. Update проверяет dt до изменения, configure проверяет
конфигурацию и доступность backend до применения обоих параметров. Render
проверяет настройки до очистки кадра. Ошибка IO может оставить частичный файл:
сохранение не является транзакцией файловой системы.

Engine не копируется, перемещается noexcept с сохранением идентичности пула.
После move источник имеет size/capacity=0, get=nullopt, kill=false, clear безопасен;
остальные методы возвращают moved_from. Его можно уничтожить/присвоить заново.
Один экземпляр требует внешней синхронизации при конкурентном доступе.
Параллельная обработка готового кадра выполняется отдельным ImageProcessor.
