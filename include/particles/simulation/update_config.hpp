#pragma once

#include <particles/core/particle.hpp>

#include <limits>

namespace particles {

struct UpdateConfig {
    Vec3 acceleration; // Единицы расстояния / с².
    float drag;        // Неотрицательный коэффициент сопротивления, 1/с.
    Color end_color;   // Цвет в конце жизни; начальный хранится в каждой дорожке.
};

inline constexpr UpdateConfig kDefaultUpdateConfig{
    .acceleration = {0.0f, 0.0f, 0.0f},
    .drag = 0.0f,
    .end_color = {0.0f, 0.0f, 0.0f, 0.0f},
};

[[nodiscard]] constexpr bool is_valid_update_config(const UpdateConfig& config) noexcept {
    const auto finite = [](float value) constexpr {
        constexpr auto max = std::numeric_limits<float>::max();
        return value >= -max && value <= max;
    };
    const auto unit = [](float value) constexpr { return value >= 0.0f && value <= 1.0f; };
    return finite(config.acceleration.x) && finite(config.acceleration.y) && finite(config.acceleration.z) &&
           finite(config.drag) && config.drag >= 0.0f && unit(config.end_color.r) &&
           unit(config.end_color.g) && unit(config.end_color.b) && unit(config.end_color.a);
}

} // namespace particles
