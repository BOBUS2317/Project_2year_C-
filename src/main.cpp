#include <particles/config.hpp>
#include <particles/initial_state.hpp>
#include <particles/particle_pool.hpp>
#include <particles/particle_system.hpp>
#include <particles/effect_presets.hpp>

#include <cstdio>

int main() {
    std::printf("particles %d.%d\n", particles::kVersionMajor, particles::kVersionMinor);
    std::printf("Precomputed particles: %zu\n", particles::kInitialStates.size());
    const auto& first = particles::kInitialStates.front();
    std::printf("First velocity: (%.3f, %.3f, %.3f), lifetime: %.1f s\n",
                static_cast<double>(first.velocity.x), static_cast<double>(first.velocity.y),
                static_cast<double>(first.velocity.z), static_cast<double>(first.lifetime));
    particles::ParticlePool pool{10'000};
    std::size_t cursor = 0;
    particles::ParticleHandle first_handle{};
    for (std::size_t i = 0; i < pool.capacity(); ++i) {
        const auto born = pool.spawn_from_table(cursor);
        if (!born) { return 1; }
        if (i == 0) { first_handle = *born; }
    }
    std::printf("Pool: %zu/%zu particles, %zu active blocks\n",
                pool.size(), pool.capacity(), pool.active_block_count());
    if (!pool.kill(first_handle)) { return 1; }
    const auto replacement = pool.spawn_from_table(cursor);
    if (!replacement) { return 1; }
    std::printf("Reused slot: %zu; old handle valid: %s\n", replacement->slot,
                pool.contains(first_handle) ? "yes" : "no");
    particles::ParticleSystem smoke{64, particles::kSmokePreset.update};
    particles::ParticleSystem sparks{64, particles::kSparksPreset.update};
    std::size_t smoke_cursor = 0;
    std::size_t spark_cursor = 0;
    particles::ParticleHandle smoke_handle{};
    particles::ParticleHandle spark_handle{};
    for (int i = 0; i < 64; ++i) {
        const auto a = smoke.spawn_from_table(smoke_cursor, particles::kSmokeInitialStates);
        const auto b = sparks.spawn_from_table(spark_cursor, particles::kSparksInitialStates);
        if (!a || !b) { return 1; }
        if (i == 0) { smoke_handle = *a; spark_handle = *b; }
    }
    for (int step = 0; step < 10; ++step) {
        static_cast<void>(smoke.update_scalar(0.1f));
        static_cast<void>(sparks.update_scalar(0.1f));
    }
    const auto mist = smoke.get(smoke_handle);
    const auto spark = sparks.get(spark_handle);
    if (!mist || !spark) { return 1; }
    std::printf("After 1 s, smoke: y=%.3f, vy=%.3f, alpha=%.3f, alive=%zu\n",
                static_cast<double>(mist->position.y), static_cast<double>(mist->velocity.y),
                static_cast<double>(mist->color.a), smoke.size());
    std::printf("After 1 s, sparks: y=%.3f, vy=%.3f, alpha=%.3f, alive=%zu\n",
                static_cast<double>(spark->position.y), static_cast<double>(spark->velocity.y),
                static_cast<double>(spark->color.a), sparks.size());
    return pool.validate_invariants() && smoke.pool().validate_invariants()
        && sparks.pool().validate_invariants() ? 0 : 1;
}
