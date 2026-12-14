#pragma once
#include <cstddef>
namespace particles {
struct StepStats {
    std::size_t updated = 0;
    std::size_t expired = 0;
    std::size_t numerical_failures = 0;
};

} // namespace particles
