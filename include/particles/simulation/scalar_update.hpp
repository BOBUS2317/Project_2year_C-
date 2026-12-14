#pragma once

#include <particles/simulation/particle_block.hpp>
#include <particles/simulation/update_config.hpp>

#include <algorithm>
#include <limits>

namespace particles::detail {

struct ScalarBlockResult {
    LaneMask survivors;
    std::size_t expired = 0;
    std::size_t numerical_failures = 0;
};

inline bool representable_float(double value) noexcept {
    constexpr double max = std::numeric_limits<float>::max();
    return value >= -max && value <= max;
}

// Внутреннее ядро. Предусловия: dt конечен и >=0, config валиден, данные
// активных дорожек получены через ParticlePool. Маски/hooks не изменяются:
// результат коммитит система через retain, поддерживая целостность списков.
template <SimdBlock B>
ScalarBlockResult update_scalar_block(B& block, const UpdateConfig& config, float dt,
                                      LaneMask selected = 255) noexcept {
    ScalarBlockResult result{static_cast<LaneMask>(block.alive_mask & block.valid_mask & selected)};
    if (dt == 0.0f) {
        return result;
    }
    for (std::size_t lane = 0; lane < kParticleLanes; ++lane) {
        const auto bit = static_cast<LaneMask>(1u << lane);
        if ((result.survivors & bit) == 0) {
            continue;
        }
        const double life = block.lifetime[lane];
        const double step = std::min(static_cast<double>(dt), life);
        const double damping = 1.0 + static_cast<double>(config.drag) * step;
        const double vx =
            (block.velocity_x[lane] + static_cast<double>(config.acceleration.x) * step) / damping;
        const double vy =
            (block.velocity_y[lane] + static_cast<double>(config.acceleration.y) * step) / damping;
        const double vz =
            (block.velocity_z[lane] + static_cast<double>(config.acceleration.z) * step) / damping;
        const double x = block.position_x[lane] + vx * step;
        const double y = block.position_y[lane] + vy * step;
        const double z = block.position_z[lane] + vz * step;
        if (!representable_float(vx) || !representable_float(vy) || !representable_float(vz) ||
            !representable_float(x) || !representable_float(y) || !representable_float(z)) {
            // Не публикуем inf/NaN или частично обновлённые координаты.
            block.lifetime[lane] = 0.0f;
            block.color_a[lane] = 0.0f;
            result.survivors = static_cast<LaneMask>(result.survivors & ~bit);
            ++result.numerical_failures;
            continue;
        }
        block.velocity_x[lane] = static_cast<float>(vx);
        block.velocity_y[lane] = static_cast<float>(vy);
        block.velocity_z[lane] = static_cast<float>(vz);
        block.position_x[lane] = static_cast<float>(x);
        block.position_y[lane] = static_cast<float>(y);
        block.position_z[lane] = static_cast<float>(z);
        const double remaining = std::max(0.0, life - step);
        block.lifetime[lane] = static_cast<float>(remaining);
        const double age = std::clamp(1.0 - remaining / block.initial_lifetime[lane], 0.0, 1.0);
        const auto interpolate = [age](float initial, float final) noexcept {
            return static_cast<float>(
                std::clamp(initial + (static_cast<double>(final) - initial) * age, 0.0, 1.0));
        };
        block.color_r[lane] = interpolate(block.initial_color_r[lane], config.end_color.r);
        block.color_g[lane] = interpolate(block.initial_color_g[lane], config.end_color.g);
        block.color_b[lane] = interpolate(block.initial_color_b[lane], config.end_color.b);
        block.color_a[lane] = interpolate(block.initial_color_a[lane], config.end_color.a);
        if (block.lifetime[lane] == 0.0f) {
            result.survivors = static_cast<LaneMask>(result.survivors & ~bit);
            ++result.expired;
        }
    }
    return result;
}

} // namespace particles::detail
