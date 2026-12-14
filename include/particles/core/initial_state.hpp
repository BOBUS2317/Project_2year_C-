#pragma once

#include <particles/core/concepts.hpp>
#include <particles/core/config.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace particles {

namespace detail {

constexpr bool finite(float value) noexcept {
    constexpr float max = std::numeric_limits<float>::max();
    return value >= -max && value <= max;
}

constexpr bool valid_color_component(float value) noexcept {
    return value >= 0.0f && value <= 1.0f;
}

constexpr bool valid_velocity(float value, float spread) noexcept {
    constexpr double max = std::numeric_limits<float>::max();
    return finite(value) && static_cast<double>(value) - spread >= -max &&
           static_cast<double>(value) + spread <= max;
}

// LCG: без глобального состояния, переполнение явно сведено к 32 битам.
class InitialStateRandom {
  public:
    constexpr explicit InitialStateRandom(std::uint32_t seed) noexcept : state_(seed) {}

    // Используем старшие 24 бита, точно представимые в float; результат [0, 1).
    constexpr float next() noexcept {
        state_ = static_cast<std::uint32_t>(std::uint64_t{state_} * 1664525u + 1013904223u);
        return static_cast<float>(state_ >> 8u) / 16777216.0f;
    }

  private:
    std::uint32_t state_;
};

} // namespace detail

constexpr bool is_valid_config(const EmitterConfig& config) noexcept {
    return detail::finite(config.position.x) && detail::finite(config.position.y) &&
           detail::finite(config.position.z) && detail::finite(config.lifetime) && config.lifetime > 0.0f &&
           detail::finite(config.velocity_spread) && config.velocity_spread >= 0.0f &&
           detail::valid_velocity(config.velocity.x, config.velocity_spread) &&
           detail::valid_velocity(config.velocity.y, config.velocity_spread) &&
           detail::valid_velocity(config.velocity.z, config.velocity_spread) &&
           detail::valid_color_component(config.color.r) && detail::valid_color_component(config.color.g) &&
           detail::valid_color_component(config.color.b) && detail::valid_color_component(config.color.a);
}

// constexpr допускает оба режима. constexpr-переменная ниже требует вычисления
// при компиляции; некорректная конфигурация в таком контексте — ошибка сборки.
template <std::size_t Count, PODParticle T = Particle>
    requires std::default_initializable<T>
constexpr std::array<T, Count> generate_initial_states(const EmitterConfig& config,
                                                       std::uint32_t seed = 42u) {
    if (!is_valid_config(config)) {
        throw std::invalid_argument("Invalid particle emitter configuration");
    }

    detail::InitialStateRandom random{seed};
    const auto velocity = [&](float base) constexpr {
        // double избегает переполнения промежуточного выражения 2 * spread.
        const double offset = (2.0 * random.next() - 1.0) * config.velocity_spread;
        return static_cast<float>(static_cast<double>(base) + offset);
    };

    std::array<T, Count> result{};
    for (auto& particle : result) {
        particle.position = config.position;
        particle.velocity = {velocity(config.velocity.x), velocity(config.velocity.y),
                             velocity(config.velocity.z)};
        particle.lifetime = config.lifetime;
        particle.color = config.color;
    }
    return result;
}

// Небольшая таблица, а не миллионы элементов в исполняемом файле.
inline constexpr auto kInitialStates = generate_initial_states<kInitialStateCount>(kDefaultConfig);

} // namespace particles
