#pragma once

#include <particles/particle_pool.hpp>
#include <particles/scalar_update.hpp>

namespace particles {

struct StepStats {
    std::size_t updated = 0;
    std::size_t expired = 0;
    std::size_t numerical_failures = 0;
};

class ParticleSystem {
    static UpdateConfig validated(UpdateConfig config) {
        if (!is_valid_update_config(config)) {
            throw std::invalid_argument("Invalid particle update configuration");
        }
        return config;
    }

public:
    explicit ParticleSystem(std::size_t capacity, UpdateConfig config = kDefaultUpdateConfig)
        : config_(validated(config)), pool_(capacity) {}
    ParticleSystem(const ParticleSystem&) = delete;
    ParticleSystem& operator=(const ParticleSystem&) = delete;
    ParticleSystem(ParticleSystem&&) noexcept = default;
    ParticleSystem& operator=(ParticleSystem&&) noexcept = default;
    ~ParticleSystem() = default;

    [[nodiscard]] std::optional<ParticleHandle> spawn(const Particle& particle) { return pool_.spawn(particle); }
    [[nodiscard]] std::optional<ParticleHandle> spawn_from_table(
        std::size_t& cursor, std::span<const Particle> table = kInitialStates) {
        return pool_.spawn_from_table(cursor, table);
    }
    [[nodiscard]] std::optional<Particle> get(ParticleHandle handle) const { return pool_.get(handle); }
    [[nodiscard]] bool kill(ParticleHandle handle) noexcept { return pool_.kill(handle); }
    void clear() noexcept { pool_.clear(); }
    [[nodiscard]] std::size_t size() const noexcept { return pool_.size(); }
    [[nodiscard]] std::size_t capacity() const noexcept { return pool_.capacity(); }
    [[nodiscard]] const ParticlePool& pool() const noexcept { return pool_; }
    [[nodiscard]] const UpdateConfig& update_config() const noexcept { return config_; }
    void set_update_config(UpdateConfig config) { config_ = validated(config); }

    [[nodiscard]] StepStats update_scalar(float dt) {
        if (!detail::finite(dt) || dt < 0.0f) {
            throw std::invalid_argument("Particle time step must be finite and nonnegative");
        }
        StepStats stats;
        if (dt == 0.0f || !pool_.state_) { return stats; }
        auto& state = *pool_.state_;
        auto it = state.active.begin();
        while (it != state.active.end()) {
            const auto index = it.index();
            auto& block = *it;
            ++it; // retain может удалить текущий блок из active.
            stats.updated += alive_lane_count(block);
            const auto result = detail::update_scalar_block(block, config_, dt);
            state.retain(index, result.survivors);
            stats.expired += result.expired;
            stats.numerical_failures += result.numerical_failures;
        }
        return stats;
    }

private:
    UpdateConfig config_;
    ParticlePool pool_;
};

} // namespace particles
