#pragma once

#include <particles/core/particle.hpp>

#include <cstddef>

namespace particles {

inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;

inline constexpr std::size_t kParticleLanes = 8;
inline constexpr std::size_t kSimdAlignment = 32;
inline constexpr std::size_t kBlockAlignment = 64;
inline constexpr std::size_t kInitialStateCount = 256;

// Параметры эмиттера: время в секундах, скорость в единицах расстояния/секунду.
struct EmitterConfig {
    Vec3 position;
    Vec3 velocity;
    float lifetime;
    Color color;
    float velocity_spread; // Максимальное отклонение каждой компоненты скорости.
};

inline constexpr EmitterConfig kDefaultConfig{
    .position = {0.0f, 0.0f, 0.0f},
    .velocity = {0.0f, 1.0f, 0.0f},
    .lifetime = 5.0f,
    .color = {1.0f, 0.5f, 0.0f, 1.0f},
    .velocity_spread = 0.25f,
};

} // namespace particles
