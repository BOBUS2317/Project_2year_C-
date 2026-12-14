#pragma once

#include <particles/simulation/particle_handle.hpp>

#include <boost/container_hash/hash.hpp>

namespace particles {

// ADL customization point для boost::hash. Учитываем полную идентичность:
// слот из другого пула и новое поколение того же слота — разные ключи.
[[nodiscard]] inline std::size_t hash_value(const ParticleHandle& handle) noexcept {
    std::size_t seed = 0;
    boost::hash_combine(seed, handle.pool_id);
    boost::hash_combine(seed, handle.slot);
    boost::hash_combine(seed, handle.generation);
    return seed;
}

} // namespace particles
