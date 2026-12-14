#pragma once

#include <particles/containers/intrusive_list.hpp>
#include <particles/core/config.hpp>

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace particles {

using LaneMask = std::uint8_t;
using BlockArray = std::array<float, kParticleLanes>;

// Низкоуровневый POD layout. В будущем доступ к нему будет скрывать ParticlePool.
struct alignas(kBlockAlignment) ParticleBlock {
    static constexpr std::size_t kLanes = kParticleLanes;

    alignas(kSimdAlignment) BlockArray position_x;
    alignas(kSimdAlignment) BlockArray position_y;
    alignas(kSimdAlignment) BlockArray position_z;
    alignas(kSimdAlignment) BlockArray velocity_x;
    alignas(kSimdAlignment) BlockArray velocity_y;
    alignas(kSimdAlignment) BlockArray velocity_z;
    alignas(kSimdAlignment) BlockArray lifetime;
    alignas(kSimdAlignment) BlockArray color_r;
    alignas(kSimdAlignment) BlockArray color_g;
    alignas(kSimdAlignment) BlockArray color_b;
    alignas(kSimdAlignment) BlockArray color_a;
    // Снимки рождения нужны для интерполяции цвета/прозрачности по возрасту.
    alignas(kSimdAlignment) BlockArray initial_lifetime;
    alignas(kSimdAlignment) BlockArray initial_color_r;
    alignas(kSimdAlignment) BlockArray initial_color_g;
    alignas(kSimdAlignment) BlockArray initial_color_b;
    alignas(kSimdAlignment) BlockArray initial_color_a;

    LaneMask valid_mask;
    LaneMask alive_mask;
    IntrusiveHook active_hook;
    IntrusiveHook available_hook;
};

struct BlockField {
    std::string_view name;
    BlockArray ParticleBlock::* member;
    std::size_t offset;
};

// Метаданные описывают реальные поля; используются и проверками layout, и тестами.
inline constexpr auto kBlockFields = std::make_tuple(
    BlockField{"position_x", &ParticleBlock::position_x, offsetof(ParticleBlock, position_x)},
    BlockField{"position_y", &ParticleBlock::position_y, offsetof(ParticleBlock, position_y)},
    BlockField{"position_z", &ParticleBlock::position_z, offsetof(ParticleBlock, position_z)},
    BlockField{"velocity_x", &ParticleBlock::velocity_x, offsetof(ParticleBlock, velocity_x)},
    BlockField{"velocity_y", &ParticleBlock::velocity_y, offsetof(ParticleBlock, velocity_y)},
    BlockField{"velocity_z", &ParticleBlock::velocity_z, offsetof(ParticleBlock, velocity_z)},
    BlockField{"lifetime", &ParticleBlock::lifetime, offsetof(ParticleBlock, lifetime)},
    BlockField{"color_r", &ParticleBlock::color_r, offsetof(ParticleBlock, color_r)},
    BlockField{"color_g", &ParticleBlock::color_g, offsetof(ParticleBlock, color_g)},
    BlockField{"color_b", &ParticleBlock::color_b, offsetof(ParticleBlock, color_b)},
    BlockField{"color_a", &ParticleBlock::color_a, offsetof(ParticleBlock, color_a)},
    BlockField{"initial_lifetime", &ParticleBlock::initial_lifetime,
               offsetof(ParticleBlock, initial_lifetime)},
    BlockField{"initial_color_r", &ParticleBlock::initial_color_r, offsetof(ParticleBlock, initial_color_r)},
    BlockField{"initial_color_g", &ParticleBlock::initial_color_g, offsetof(ParticleBlock, initial_color_g)},
    BlockField{"initial_color_b", &ParticleBlock::initial_color_b, offsetof(ParticleBlock, initial_color_b)},
    BlockField{"initial_color_a", &ParticleBlock::initial_color_a, offsetof(ParticleBlock, initial_color_a)});

template <typename Function> constexpr void for_each_block_field(ParticleBlock& block, Function&& function) {
    std::apply([&](const auto&... field) { (function(field, block.*(field.member)), ...); }, kBlockFields);
}
template <typename Function>
constexpr void for_each_block_field(const ParticleBlock& block, Function&& function) {
    std::apply([&](const auto&... field) { (function(field, block.*(field.member)), ...); }, kBlockFields);
}

namespace detail {

template <typename B> constexpr bool block_arrays_aligned() {
    const std::array offsets{
        offsetof(B, position_x),      offsetof(B, position_y),      offsetof(B, position_z),
        offsetof(B, velocity_x),      offsetof(B, velocity_y),      offsetof(B, velocity_z),
        offsetof(B, lifetime),        offsetof(B, color_r),         offsetof(B, color_g),
        offsetof(B, color_b),         offsetof(B, color_a),         offsetof(B, initial_lifetime),
        offsetof(B, initial_color_r), offsetof(B, initial_color_g), offsetof(B, initial_color_b),
        offsetof(B, initial_color_a)};
    for (auto offset : offsets) {
        if (offset % kSimdAlignment != 0) {
            return false;
        }
    }
    return true;
}

} // namespace detail

template <typename B>
concept SimdBlock = std::is_trivial_v<B> && std::is_standard_layout_v<B> && requires(B& block) {
    { B::kLanes } -> std::convertible_to<std::size_t>;
    { block.position_x } -> std::same_as<BlockArray&>;
    { block.position_y } -> std::same_as<BlockArray&>;
    { block.position_z } -> std::same_as<BlockArray&>;
    { block.velocity_x } -> std::same_as<BlockArray&>;
    { block.velocity_y } -> std::same_as<BlockArray&>;
    { block.velocity_z } -> std::same_as<BlockArray&>;
    { block.lifetime } -> std::same_as<BlockArray&>;
    { block.color_r } -> std::same_as<BlockArray&>;
    { block.color_g } -> std::same_as<BlockArray&>;
    { block.color_b } -> std::same_as<BlockArray&>;
    { block.color_a } -> std::same_as<BlockArray&>;
    { block.initial_lifetime } -> std::same_as<BlockArray&>;
    { block.initial_color_r } -> std::same_as<BlockArray&>;
    { block.initial_color_g } -> std::same_as<BlockArray&>;
    { block.initial_color_b } -> std::same_as<BlockArray&>;
    { block.initial_color_a } -> std::same_as<BlockArray&>;
    { block.valid_mask } -> std::same_as<LaneMask&>;
    { block.alive_mask } -> std::same_as<LaneMask&>;
    { block.active_hook } -> std::same_as<IntrusiveHook&>;
    { block.available_hook } -> std::same_as<IntrusiveHook&>;
} && B::kLanes == kParticleLanes && alignof(B) >= kSimdAlignment && detail::block_arrays_aligned<B>();

static_assert(sizeof(float) == 4);
static_assert(SimdBlock<ParticleBlock>);
static_assert(alignof(ParticleBlock) == kBlockAlignment);
static_assert(sizeof(ParticleBlock) % kBlockAlignment == 0);
static_assert(std::apply([](const auto&... field) { return ((field.offset % kSimdAlignment == 0) && ...); },
                         kBlockFields));

// Деление с округлением вверх без потенциального переполнения count+7.
[[nodiscard]] constexpr std::size_t particle_block_count(std::size_t count) noexcept {
    return count / kParticleLanes + (count % kParticleLanes != 0 ? 1u : 0u);
}

[[nodiscard]] constexpr ParticleBlock make_particle_block(std::size_t valid_lanes = kParticleLanes) {
    if (valid_lanes > kParticleLanes) {
        throw std::invalid_argument("ParticleBlock supports at most 8 lanes");
    }
    ParticleBlock block{};
    block.valid_mask = static_cast<LaneMask>((1u << valid_lanes) - 1u);
    // Пустые дорожки имеют безопасный знаменатель для будущей интерполяции.
    block.initial_lifetime.fill(1.0f);
    return block;
}

[[nodiscard]] constexpr bool lane_exists(const ParticleBlock& block, std::size_t lane) noexcept {
    return lane < kParticleLanes && (static_cast<unsigned>(block.valid_mask) & (1u << lane)) != 0;
}
[[nodiscard]] constexpr bool lane_alive(const ParticleBlock& block, std::size_t lane) noexcept {
    return lane_exists(block, lane) && (static_cast<unsigned>(block.alive_mask) & (1u << lane)) != 0;
}
[[nodiscard]] constexpr LaneMask free_lane_mask(const ParticleBlock& block) noexcept {
    return static_cast<LaneMask>(static_cast<unsigned>(block.valid_mask) &
                                 ~static_cast<unsigned>(block.alive_mask));
}
[[nodiscard]] constexpr std::size_t alive_lane_count(const ParticleBlock& block) noexcept {
    return static_cast<std::size_t>(
        std::popcount(static_cast<unsigned>(block.alive_mask & block.valid_mask)));
}
// Только низкоуровневая маска. Членство списков будет обновлять ParticlePool.
constexpr void set_alive_mask(ParticleBlock& block, LaneMask mask) noexcept {
    block.alive_mask = static_cast<LaneMask>(mask & block.valid_mask);
}

// Записывает стартовое состояние и снимки рождения; не активирует дорожку.
// Семантическую валидацию частицы выполняет слой генерации/будущего пула.
constexpr void store_particle(ParticleBlock& block, std::size_t lane, const Particle& particle) {
    if (!lane_exists(block, lane)) {
        throw std::out_of_range("Invalid ParticleBlock lane");
    }
    block.position_x[lane] = particle.position.x;
    block.position_y[lane] = particle.position.y;
    block.position_z[lane] = particle.position.z;
    block.velocity_x[lane] = particle.velocity.x;
    block.velocity_y[lane] = particle.velocity.y;
    block.velocity_z[lane] = particle.velocity.z;
    block.lifetime[lane] = block.initial_lifetime[lane] = particle.lifetime;
    block.color_r[lane] = block.initial_color_r[lane] = particle.color.r;
    block.color_g[lane] = block.initial_color_g[lane] = particle.color.g;
    block.color_b[lane] = block.initial_color_b[lane] = particle.color.b;
    block.color_a[lane] = block.initial_color_a[lane] = particle.color.a;
}

[[nodiscard]] constexpr Particle load_particle(const ParticleBlock& block, std::size_t lane) {
    if (!lane_exists(block, lane)) {
        throw std::out_of_range("Invalid ParticleBlock lane");
    }
    return Particle{{block.position_x[lane], block.position_y[lane], block.position_z[lane]},
                    {block.velocity_x[lane], block.velocity_y[lane], block.velocity_z[lane]},
                    block.lifetime[lane],
                    {block.color_r[lane], block.color_g[lane], block.color_b[lane], block.color_a[lane]}};
}

} // namespace particles
