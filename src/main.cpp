#include <particles/config.hpp>
#include <particles/initial_state.hpp>

#include <cstdio>

int main() {
    std::printf("particles %d.%d\n", particles::kVersionMajor, particles::kVersionMinor);
    std::printf("Precomputed particles: %zu\n", particles::kInitialStates.size());
    const auto& first = particles::kInitialStates.front();
    std::printf("First velocity: (%.3f, %.3f, %.3f), lifetime: %.1f s\n",
                static_cast<double>(first.velocity.x), static_cast<double>(first.velocity.y),
                static_cast<double>(first.velocity.z), static_cast<double>(first.lifetime));
    return 0;
}
