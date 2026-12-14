#pragma once

#include <particles/simulation/backend_type.hpp>
#include <particles/simulation/scalar_update.hpp>

#include <cstdint>

namespace particles {

[[nodiscard]] bool avx2_available() noexcept;
// automatic разрешается в конкретное ядро; недоступное явное avx2 — ошибка.
[[nodiscard]] UpdateBackend select_backend(UpdateBackend requested);

namespace detail {

struct X86AvxState {
    bool avx;
    bool avx2;
    bool osxsave;
    bool popcnt;
    std::uint64_t xcr0;
};

[[nodiscard]] constexpr bool can_use_avx2(X86AvxState state) noexcept {
    return state.avx && state.avx2 && state.osxsave && state.popcnt && (state.xcr0 & 6u) == 6u;
}

using BlockUpdater = ScalarBlockResult (*)(ParticleBlock&, const UpdateConfig&, float) noexcept;
[[nodiscard]] BlockUpdater block_updater(UpdateBackend selected);
// Определение только в baseline translation unit: AVX2-файл не должен
// создавать одноимённый COMDAT экземпляра скалярного шаблона с AVX-флагами.
ScalarBlockResult update_scalar_selected(ParticleBlock&, const UpdateConfig&, float, LaneMask) noexcept;

} // namespace detail
} // namespace particles
