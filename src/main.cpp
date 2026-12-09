#include <particles/config.hpp>
#include <particles/initial_state.hpp>
#include <particles/particle_pool.hpp>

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
    return pool.validate_invariants() ? 0 : 1;
}
