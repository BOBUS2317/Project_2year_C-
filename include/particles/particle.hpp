#pragma once

namespace particles {

// Без конструкторов и инициализаторов полей: сохраняем тривиальность типов.
// Для нулевого состояния используйте инициализацию {}, например Vec3{}.
struct Vec3 {
    float x;
    float y;
    float z;
};

// Линейные компоненты RGBA в диапазоне [0, 1]; alpha — непрозрачность.
struct Color {
    float r;
    float g;
    float b;
    float a;
};

// Логическая модель одной частицы. Размещение рабочего пула появится отдельно.
struct Particle {
    Vec3 position;
    Vec3 velocity;  // Единицы расстояния в секунду.
    float lifetime; // Оставшееся время жизни в секундах.
    Color color;
};

} // namespace particles
