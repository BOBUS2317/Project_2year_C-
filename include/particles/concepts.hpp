#pragma once

#include <particles/particle.hpp>

#include <concepts>
#include <type_traits>

namespace particles {

// Современная проверка POD + наличие полей, нужных системе частиц.
// Это не проверка диапазонов значений и не запрет любых дополнительных полей.
template <typename T>
concept PODParticle = std::is_trivial_v<T> && std::is_standard_layout_v<T>
    && requires(T& particle) {
        { particle.position } -> std::same_as<Vec3&>;
        { particle.velocity } -> std::same_as<Vec3&>;
        { particle.lifetime } -> std::same_as<float&>;
        { particle.color } -> std::same_as<Color&>;
    };

} // namespace particles
