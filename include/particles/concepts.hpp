#pragma once

#include <particles/particle.hpp>

#include <concepts>
#include <cstddef>
#include <iterator>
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

// Контракт контейнера для будущего последовательного доступа к частицам.
template <typename C>
concept ContiguousParticleContainer = requires(C& container, const C& constant) {
    typename C::value_type;
    requires PODParticle<typename C::value_type>;
    { container.data() } -> std::same_as<typename C::value_type*>;
    { constant.data() } -> std::same_as<const typename C::value_type*>;
    { constant.size() } noexcept -> std::convertible_to<std::size_t>;
    { constant.empty() } noexcept -> std::same_as<bool>;
    { container.begin() } -> std::contiguous_iterator;
    { constant.begin() } -> std::contiguous_iterator;
    { container.end() } -> std::same_as<decltype(container.begin())>;
    { constant.end() } -> std::same_as<decltype(constant.begin())>;
};

} // namespace particles
