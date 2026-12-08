#include <particles/initial_state.hpp>
#include <particles/particle_block.hpp>
#include <particles/particle_vector.hpp>
#include <particles/pool_allocator.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <limits>
#include <span>

namespace {

using namespace particles;

// Внешнего alignas(64) недостаточно: начало каждого массива тоже должно
// иметь правильное смещение. Все поля здесь сдвинуты из-за prefix.
struct alignas(64) MisalignedBlock {
    static constexpr std::size_t kLanes = 8;
    char prefix;
    BlockArray position_x, position_y, position_z;
    BlockArray velocity_x, velocity_y, velocity_z;
    BlockArray lifetime, color_r, color_g, color_b, color_a;
    BlockArray initial_lifetime, initial_color_r, initial_color_g, initial_color_b, initial_color_a;
    LaneMask valid_mask, alive_mask;
    IntrusiveHook active_hook, available_hook;
};
static_assert(!SimdBlock<MisalignedBlock>);
static_assert(!SimdBlock<Particle>);
static_assert(!SimdBlock<int>);
static_assert(PoolValue<ParticleBlock>);
static_assert(particle_block_count(0) == 0);
static_assert(particle_block_count(8) == 1);
static_assert(particle_block_count(9) == 2);
static_assert(particle_block_count(std::numeric_limits<std::size_t>::max())
              == std::numeric_limits<std::size_t>::max() / 8 + 1);

constexpr auto kBlock = [] {
    auto block = make_particle_block(3);
    store_particle(block, 2, kInitialStates[0]);
    set_alive_mask(block, 255);
    return block;
}();
static_assert(kBlock.valid_mask == 7 && kBlock.alive_mask == 7);
static_assert(kBlock.initial_lifetime[2] == kDefaultConfig.lifetime);
static_assert(load_particle(kBlock, 2).velocity.y == kInitialStates[0].velocity.y);

TEST(ParticleBlock, EmptyFullAndInvalidLaneCounts) {
    const auto empty = make_particle_block(0);
    EXPECT_EQ(empty.valid_mask, 0);
    EXPECT_EQ(free_lane_mask(empty), 0);
    EXPECT_EQ(alive_lane_count(empty), 0u);
    const auto full = make_particle_block();
    EXPECT_EQ(full.valid_mask, 255);
    EXPECT_EQ(full.alive_mask, 0);
    EXPECT_EQ(free_lane_mask(full), 255);
    for (std::size_t i = 0; i < kParticleLanes; ++i) {
        EXPECT_EQ(full.initial_lifetime[i], 1.0f);
        EXPECT_EQ(full.lifetime[i], 0.0f);
        EXPECT_EQ(full.color_a[i], 0.0f);
    }
    EXPECT_THROW(static_cast<void>(make_particle_block(9)), std::invalid_argument);
}

TEST(ParticleBlock, EveryMaskIsClampedToValidTailLanes) {
    for (std::size_t lanes = 0; lanes <= kParticleLanes; ++lanes) {
        auto block = make_particle_block(lanes);
        for (unsigned desired = 0; desired <= 255; ++desired) {
            set_alive_mask(block, static_cast<LaneMask>(desired));
            const auto expected = desired & static_cast<unsigned>(block.valid_mask);
            EXPECT_EQ(block.alive_mask, expected);
            EXPECT_EQ(alive_lane_count(block), static_cast<std::size_t>(std::popcount(expected)));
            EXPECT_EQ(static_cast<unsigned>(free_lane_mask(block)),
                      static_cast<unsigned>(block.valid_mask) & ~expected);
            for (std::size_t lane = 0; lane < kParticleLanes; ++lane) {
                EXPECT_EQ(lane_exists(block, lane), lane < lanes);
                EXPECT_EQ(lane_alive(block, lane), (expected & (1u << lane)) != 0);
            }
        }
    }
}

void expect_particle_equal(const Particle& a, const Particle& b) {
    EXPECT_EQ(a.position.x, b.position.x);
    EXPECT_EQ(a.position.y, b.position.y);
    EXPECT_EQ(a.position.z, b.position.z);
    EXPECT_EQ(a.velocity.x, b.velocity.x);
    EXPECT_EQ(a.velocity.y, b.velocity.y);
    EXPECT_EQ(a.velocity.z, b.velocity.z);
    EXPECT_EQ(a.lifetime, b.lifetime);
    EXPECT_EQ(a.color.r, b.color.r);
    EXPECT_EQ(a.color.g, b.color.g);
    EXPECT_EQ(a.color.b, b.color.b);
    EXPECT_EQ(a.color.a, b.color.a);
}

TEST(ParticleBlock, RoundTripPreservesAllFieldsAndBirthSnapshots) {
    auto block = make_particle_block();
    for (std::size_t lane = 0; lane < kParticleLanes; ++lane) {
        const auto n = static_cast<float>(lane + 1);
        const Particle source{{n, -n, n + 10}, {n + 20, -n - 30, n + 40},
                              n + 50, {0.1f, 0.2f, 0.3f, 0.4f}};
        store_particle(block, lane, source);
        expect_particle_equal(load_particle(block, lane), source);
        EXPECT_EQ(block.initial_lifetime[lane], source.lifetime);
        EXPECT_EQ(block.initial_color_r[lane], source.color.r);
        EXPECT_EQ(block.initial_color_g[lane], source.color.g);
        EXPECT_EQ(block.initial_color_b[lane], source.color.b);
        EXPECT_EQ(block.initial_color_a[lane], source.color.a);
    }
    EXPECT_EQ(block.alive_mask, 0); // Запись данных не означает рождение в пуле.
    block.lifetime[0] = 1.0f;
    block.color_a[0] = 0.05f;
    EXPECT_EQ(block.initial_lifetime[0], 51.0f);
    EXPECT_EQ(block.initial_color_a[0], 0.4f);
}

TEST(ParticleBlock, TailAndHugeIndicesAreRejectedWithoutMutation) {
    auto block = make_particle_block(3);
    const auto before = block;
    for (auto index : {std::size_t{3}, std::size_t{8}, std::numeric_limits<std::size_t>::max()}) {
        EXPECT_FALSE(lane_exists(block, index));
        EXPECT_FALSE(lane_alive(block, index));
        EXPECT_THROW(store_particle(block, index, Particle{}), std::out_of_range);
        EXPECT_THROW(static_cast<void>(load_particle(block, index)), std::out_of_range);
    }
    for_each_block_field(block, [&](const BlockField& field, const BlockArray& values) {
        EXPECT_EQ(values, before.*(field.member)) << field.name;
    });
}

TEST(ParticleBlock, MetadataAndAllArraysAreAlignedInConsecutiveBlocks) {
    ParticleVector<ParticleBlock> blocks;
    blocks.resize(3);
    EXPECT_EQ(std::tuple_size_v<decltype(kBlockFields)>, 16u);
    for (auto& block : blocks) {
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(&block) % kBlockAlignment, 0u);
        for_each_block_field(block, [&](const BlockField& field, BlockArray& values) {
            EXPECT_EQ(reinterpret_cast<std::uintptr_t>(values.data()) % kSimdAlignment, 0u)
                << field.name;
            const auto* base = reinterpret_cast<const std::byte*>(&block);
            EXPECT_EQ(reinterpret_cast<const std::byte*>(values.data()) - base,
                      static_cast<std::ptrdiff_t>(field.offset));
        });
    }
    EXPECT_EQ(sizeof(ParticleBlock) % kBlockAlignment, 0u);
}

TEST(ParticleBlock, CanBeAllocatedByPoolAndLinkedInTwoLists) {
    PoolAllocator<ParticleBlock> allocator{2};
    auto block = allocator.try_acquire();
    ASSERT_TRUE(block);
    *block = make_particle_block(3);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(block.get()) % kBlockAlignment, 0u);
    {
        const auto storage = std::span<ParticleBlock>{block.get(), 1};
        IntrusiveList<ParticleBlock, &ParticleBlock::active_hook> active{storage};
        IntrusiveList<ParticleBlock, &ParticleBlock::available_hook> available{storage};
        store_particle(*block, 1, kInitialStates[0]);
        set_alive_mask(*block, 2);
        EXPECT_TRUE(active.try_push_back(0));
        EXPECT_TRUE(available.try_push_back(0));
        EXPECT_EQ(alive_lane_count(*block), 1u);
        EXPECT_EQ(free_lane_mask(*block), 5);
    }
    block.reset();
    EXPECT_EQ(allocator.available(), 2u);
}

TEST(ParticleBlock, DifferentEmitterConfigurationsShareTheSameStorageFormat) {
    auto other = kDefaultConfig;
    other.velocity = {3.0f, -4.0f, 0.0f};
    other.lifetime = 0.5f;
    other.color = {1.0f, 0.2f, 0.0f, 1.0f};
    const auto states = generate_initial_states<1>(other, 17u);
    auto block = make_particle_block();
    store_particle(block, 0, kInitialStates[0]);
    store_particle(block, 1, states[0]);
    expect_particle_equal(load_particle(block, 0), kInitialStates[0]);
    expect_particle_equal(load_particle(block, 1), states[0]);
}

} // namespace
