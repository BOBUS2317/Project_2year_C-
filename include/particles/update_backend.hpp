#pragma once

#include <particles/scalar_update.hpp>

#include <cstdint>

namespace particles {

enum class UpdateBackend { automatic, scalar, avx2 };

[[nodiscard]] bool avx2_available() noexcept;
// automatic разрешается в конкретное ядро; недоступное явное avx2 — ошибка.
[[nodiscard]] UpdateBackend select_backend(UpdateBackend requested);

namespace detail {

struct X86AvxState {
    bool avx;
    bool avx2;
    bool osxsave;
    std::uint64_t xcr0;
};

[[nodiscard]] constexpr bool can_use_avx2(X86AvxState state) noexcept {
    return state.avx && state.avx2 && state.osxsave && (state.xcr0 & 6u) == 6u;
}

using BlockUpdater = ScalarBlockResult (*)(ParticleBlock&, const UpdateConfig&, float) noexcept;
[[nodiscard]] BlockUpdater block_updater(UpdateBackend selected);

} // namespace detail
} // namespace particles
