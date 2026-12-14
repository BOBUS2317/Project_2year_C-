#include <particles/simulation/update_backend.hpp>

#include <stdexcept>

#if defined(PARTICLES_HAS_AVX2)
#if defined(_MSC_VER)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif

namespace particles {
namespace {

bool detect_avx2() noexcept {
#if defined(PARTICLES_HAS_AVX2)
    unsigned ecx = 0;
    unsigned ebx7 = 0;
#if defined(_MSC_VER)
    int registers[4]{};
    __cpuidex(registers, 0, 0);
    if (registers[0] < 7) {
        return false;
    }
    __cpuidex(registers, 1, 0);
    ecx = static_cast<unsigned>(registers[2]);
    __cpuidex(registers, 7, 0);
    ebx7 = static_cast<unsigned>(registers[1]);
#else
    if (__get_cpuid_max(0, nullptr) < 7) {
        return false;
    }
    unsigned eax = 0, ebx = 0, edx = 0;
    __cpuid_count(1, 0, eax, ebx, ecx, edx);
    unsigned leaf7_ecx = 0;
    __cpuid_count(7, 0, eax, ebx7, leaf7_ecx, edx);
#endif
    const bool osxsave = (ecx & (1u << 27u)) != 0;
    const bool avx = (ecx & (1u << 28u)) != 0;
    if (!osxsave || !avx) {
        return false;
    } // XGETBV нельзя вызывать раньше.
    std::uint64_t xcr0 = 0;
#if defined(_MSC_VER)
    xcr0 = _xgetbv(0);
#else
    unsigned low = 0, high = 0;
    __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
    xcr0 = (static_cast<std::uint64_t>(high) << 32u) | low;
#endif
    return detail::can_use_avx2({avx, (ebx7 & (1u << 5u)) != 0, osxsave, (ecx & (1u << 23u)) != 0, xcr0});
#else
    return false;
#endif
}

detail::ScalarBlockResult scalar_adapter(ParticleBlock& block, const UpdateConfig& config,
                                         float dt) noexcept {
    return detail::update_scalar_block(block, config, dt);
}
} // namespace

bool avx2_available() noexcept {
    static const bool available = detect_avx2();
    return available;
}

UpdateBackend select_backend(UpdateBackend requested) {
    switch (requested) {
    case UpdateBackend::automatic:
        return avx2_available() ? UpdateBackend::avx2 : UpdateBackend::scalar;
    case UpdateBackend::scalar:
        return requested;
    case UpdateBackend::avx2:
        if (avx2_available()) {
            return requested;
        }
        throw std::invalid_argument("AVX2 backend is unavailable on this build/CPU/OS");
    }
    throw std::invalid_argument("Unknown particle update backend");
}

namespace detail {
ScalarBlockResult update_scalar_selected(ParticleBlock& block, const UpdateConfig& config, float dt,
                                         LaneMask selected) noexcept {
    return update_scalar_block(block, config, dt, selected);
}

#if defined(PARTICLES_HAS_AVX2)
ScalarBlockResult update_avx2_block(ParticleBlock&, const UpdateConfig&, float) noexcept;
#endif

BlockUpdater block_updater(UpdateBackend selected) {
    const auto resolved = select_backend(selected);
#if defined(PARTICLES_HAS_AVX2)
    if (resolved == UpdateBackend::avx2) {
        return &update_avx2_block;
    }
#else
    static_cast<void>(resolved);
#endif
    return &scalar_adapter;
}
} // namespace detail
} // namespace particles
