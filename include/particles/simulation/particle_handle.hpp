#pragma once

#include <cstddef>
#include <cstdint>

namespace particles {

struct ParticleHandle {
    std::uint64_t pool_id{};
    std::size_t slot{};
    std::uint64_t generation{};
    bool operator==(const ParticleHandle&) const = default;
};

} // namespace particles
