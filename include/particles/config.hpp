#pragma once

#include <particles/particle.hpp>

namespace particles {

inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;

// Параметры эмиттера. Генератор начальных состояний появится на этапе 2.
struct EmitterConfig {
    Vec3 position;
    Vec3 velocity;
    float lifetime;
    Color color;
};

inline constexpr EmitterConfig kDefaultConfig{
    .position = {0.0f, 0.0f, 0.0f},
    .velocity = {0.0f, 1.0f, 0.0f},
    .lifetime = 5.0f,
    .color = {1.0f, 0.5f, 0.0f, 1.0f},
};

} // namespace particles
