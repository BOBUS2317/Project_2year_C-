#include <particles/simulation/update_backend.hpp>

#include <immintrin.h>

namespace particles::detail {
namespace {

__m256d load(const BlockArray& values, std::size_t offset) noexcept {
    return _mm256_cvtps_pd(_mm_load_ps(values.data() + offset));
}
void store(BlockArray& values, std::size_t offset, __m256d value) noexcept {
    _mm_store_ps(values.data() + offset, _mm256_cvtpd_ps(value));
}
__m256d unit_clamp(__m256d value) noexcept {
    return _mm256_min_pd(_mm256_set1_pd(1.0), _mm256_max_pd(_mm256_setzero_pd(), value));
}
__m256d fits_float(__m256d value) noexcept {
    const auto magnitude = _mm256_andnot_pd(_mm256_set1_pd(-0.0), value);
    return _mm256_cmp_pd(magnitude, _mm256_set1_pd(std::numeric_limits<float>::max()), _CMP_LE_OQ);
}
void color(BlockArray& destination, const BlockArray& initial, float final, std::size_t offset,
           __m256d age) noexcept {
    const auto start = load(initial, offset);
    const auto delta = _mm256_sub_pd(_mm256_set1_pd(final), start);
    store(destination, offset, unit_clamp(_mm256_add_pd(start, _mm256_mul_pd(delta, age))));
}
} // namespace

// Этот translation unit собирается с AVX2, но без FMA. Попасть сюда можно
// только после проверки CPU и сохранения XMM/YMM операционной системой.
ScalarBlockResult update_avx2_block(ParticleBlock& block, const UpdateConfig& config, float dt) noexcept {
    if (dt == 0.0f || block.alive_mask != 255 || block.valid_mask != 255) {
        return update_scalar_selected(block, config, dt, 255);
    }
    ScalarBlockResult result{255};
    const auto zero = _mm256_setzero_pd();
    const auto one = _mm256_set1_pd(1.0);
    for (std::size_t offset = 0; offset < kParticleLanes; offset += 4) {
        const auto life = load(block.lifetime, offset);
        const auto step = _mm256_min_pd(_mm256_set1_pd(dt), life);
        const auto damping = _mm256_add_pd(one, _mm256_mul_pd(_mm256_set1_pd(config.drag), step));
        const auto velocity = [&](const BlockArray& initial, float acceleration) {
            return _mm256_div_pd(
                _mm256_add_pd(load(initial, offset), _mm256_mul_pd(_mm256_set1_pd(acceleration), step)),
                damping);
        };
        const auto vx = velocity(block.velocity_x, config.acceleration.x);
        const auto vy = velocity(block.velocity_y, config.acceleration.y);
        const auto vz = velocity(block.velocity_z, config.acceleration.z);
        const auto x = _mm256_add_pd(load(block.position_x, offset), _mm256_mul_pd(vx, step));
        const auto y = _mm256_add_pd(load(block.position_y, offset), _mm256_mul_pd(vy, step));
        const auto z = _mm256_add_pd(load(block.position_z, offset), _mm256_mul_pd(vz, step));
        const auto valid = _mm256_and_pd(
            _mm256_and_pd(fits_float(vx), fits_float(vy)),
            _mm256_and_pd(fits_float(vz),
                          _mm256_and_pd(fits_float(x), _mm256_and_pd(fits_float(y), fits_float(z)))));
        const auto selected = static_cast<LaneMask>(15u << offset);
        if (_mm256_movemask_pd(valid) != 15) {
            // Редкая численная ошибка: тот же атомарный commit отдельной дорожки,
            // что в эталоне. Другая половина блока не обновляется повторно.
            const auto fallback = update_scalar_selected(block, config, dt, selected);
            result.survivors = static_cast<LaneMask>((result.survivors & ~selected) | fallback.survivors);
            result.expired += fallback.expired;
            result.numerical_failures += fallback.numerical_failures;
            continue;
        }
        store(block.velocity_x, offset, vx);
        store(block.velocity_y, offset, vy);
        store(block.velocity_z, offset, vz);
        store(block.position_x, offset, x);
        store(block.position_y, offset, y);
        store(block.position_z, offset, z);
        const auto remaining = _mm256_max_pd(zero, _mm256_sub_pd(life, step));
        store(block.lifetime, offset, remaining);
        const auto age =
            unit_clamp(_mm256_sub_pd(one, _mm256_div_pd(remaining, load(block.initial_lifetime, offset))));
        color(block.color_r, block.initial_color_r, config.end_color.r, offset, age);
        color(block.color_g, block.initial_color_g, config.end_color.g, offset, age);
        color(block.color_b, block.initial_color_b, config.end_color.b, offset, age);
        color(block.color_a, block.initial_color_a, config.end_color.a, offset, age);
        const auto expired = static_cast<unsigned>(
            _mm_movemask_ps(_mm_cmpeq_ps(_mm_load_ps(block.lifetime.data() + offset), _mm_setzero_ps())));
        if (expired != 0) {
            result.survivors = static_cast<LaneMask>(result.survivors & ~(expired << offset));
            result.expired += static_cast<std::size_t>(std::popcount(expired));
        }
    }
    return result;
}
} // namespace particles::detail
