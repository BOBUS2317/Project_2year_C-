#include <particles/core/config.hpp>
#include <particles/core/initial_state.hpp>
#include <particles/simulation/effect_presets.hpp>
#include <particles/simulation/particle_handle_hash.hpp>
#include <particles/simulation/particle_pool.hpp>
#include <particles/simulation/particle_system.hpp>

#include <format>
#include <iostream>
#include <string_view>
#include <unordered_map>

int run_demo() {
    std::cout << std::format("particles {}.{}\n", particles::kVersionMajor, particles::kVersionMinor);
    std::cout << std::format("Precomputed particles: {}\n", particles::kInitialStates.size());
    const auto& first = particles::kInitialStates.front();
    std::cout << std::format("First velocity: ({:.3f}, {:.3f}, {:.3f}), lifetime: {:.1f} s\n",
                             first.velocity.x, first.velocity.y, first.velocity.z, first.lifetime);
    particles::ParticlePool pool{10'000};
    std::size_t cursor = 0;
    particles::ParticleHandle first_handle{};
    for (std::size_t i = 0; i < pool.capacity(); ++i) {
        const auto born = pool.spawn_from_table(cursor);
        if (!born) {
            return 1;
        }
        if (i == 0) {
            first_handle = *born;
        }
    }
    std::cout << std::format("Pool: {}/{} particles, {} active blocks\n", pool.size(), pool.capacity(),
                             pool.active_block_count());
    if (!pool.kill(first_handle)) {
        return 1;
    }
    const auto replacement = pool.spawn_from_table(cursor);
    if (!replacement) {
        return 1;
    }
    std::cout << std::format("Reused slot: {}; old handle valid: {}\n", replacement->slot,
                             pool.contains(first_handle) ? "yes" : "no");
    particles::ParticleSystem smoke{10'000, particles::kSmokePreset.update};
    particles::ParticleSystem sparks{10'000, particles::kSparksPreset.update};
    std::cout << std::format("Selected backend: {}\n",
                             smoke.backend() == particles::UpdateBackend::avx2 ? "AVX2" : "scalar");
    std::size_t smoke_cursor = 0;
    std::size_t spark_cursor = 0;
    particles::ParticleHandle smoke_handle{};
    particles::ParticleHandle spark_handle{};
    for (int i = 0; i < 10'000; ++i) {
        const auto a = smoke.spawn_from_table(smoke_cursor, particles::kSmokeInitialStates);
        const auto b = sparks.spawn_from_table(spark_cursor, particles::kSparksInitialStates);
        if (!a || !b) {
            return 1;
        }
        if (i == 0) {
            smoke_handle = *a;
            spark_handle = *b;
        }
    }
    for (int step = 0; step < 10; ++step) {
        static_cast<void>(smoke.update(0.1f));
        static_cast<void>(sparks.update(0.1f));
    }
    // Вспомогательные подписи выбранных частиц, вне цикла обновления.
    const std::unordered_map<particles::ParticleHandle, std::string_view,
                             boost::hash<particles::ParticleHandle>>
        labels{{smoke_handle, "smoke"}, {spark_handle, "sparks"}};
    const auto mist = smoke.get(smoke_handle);
    const auto spark = sparks.get(spark_handle);
    if (!mist || !spark) {
        return 1;
    }
    std::cout << std::format("After 1 s, {}: y={:.3f}, vy={:.3f}, alpha={:.3f}, alive={}\n",
                             labels.at(smoke_handle), mist->position.y, mist->velocity.y, mist->color.a,
                             smoke.size());
    std::cout << std::format("After 1 s, {}: y={:.3f}, vy={:.3f}, alpha={:.3f}, alive={}\n",
                             labels.at(spark_handle), spark->position.y, spark->velocity.y, spark->color.a,
                             sparks.size());
    return pool.validate_invariants() && smoke.pool().validate_invariants() &&
                   sparks.pool().validate_invariants()
               ? 0
               : 1;
}
