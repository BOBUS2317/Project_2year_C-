#include <particles/simulation/particle_pool.hpp>

#include <gtest/gtest.h>

#include <array>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace particles;
static_assert(!std::is_copy_constructible_v<ParticlePool>);
static_assert(std::is_nothrow_move_constructible_v<ParticlePool>);
static_assert(std::same_as<decltype(std::declval<ParticlePool&>().block(0)), const ParticleBlock&>);

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ParticlePool, EmptyAndMovedFromPoolsHaveConsistentQueries) {
    ParticlePool empty;
    EXPECT_EQ(empty.capacity(), 0u);
    EXPECT_EQ(empty.block_count(), 0u);
    EXPECT_TRUE(empty.empty());
    EXPECT_FALSE(empty.spawn(kInitialStates[0]));
    EXPECT_FALSE(empty.get({}));
    EXPECT_FALSE(empty.kill({}));
    EXPECT_TRUE(empty.validate_invariants());
    ParticlePool moved{std::move(empty)};
    EXPECT_EQ(empty.capacity(), 0u);
    EXPECT_FALSE(empty.spawn(kInitialStates[0]));
    empty.clear();
    EXPECT_TRUE(empty.validate_invariants());
    EXPECT_TRUE(moved.validate_invariants());
    EXPECT_THROW(static_cast<void>(empty.block(0)), std::out_of_range);
    EXPECT_THROW(empty.retain_alive(0, 0), std::out_of_range);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(ParticlePool, ExactCapacityAndAllTailSizesAreRespected) {
    for (std::size_t capacity = 1; capacity <= 17; ++capacity) {
        ParticlePool pool{capacity};
        for (std::size_t i = 0; i < capacity; ++i) {
            const auto handle = pool.spawn(kInitialStates[i]);
            ASSERT_TRUE(handle);
            EXPECT_EQ(handle->slot, i);
            EXPECT_TRUE(pool.contains(*handle));
            ASSERT_TRUE(pool.validate_invariants());
        }
        EXPECT_FALSE(pool.spawn(kInitialStates[0]));
        EXPECT_EQ(pool.size(), capacity);
        EXPECT_EQ(pool.available(), 0u);
        EXPECT_EQ(pool.active_block_count(), particle_block_count(capacity));
        EXPECT_EQ(pool.available_block_count(), 0u);
        pool.clear();
        EXPECT_EQ(pool.available_block_count(), pool.block_count());
        EXPECT_TRUE(pool.validate_invariants());
    }
}

TEST(ParticlePool, ReuseInvalidatesOldGenerationAndPreservesBirthSnapshots) {
    ParticlePool pool{1};
    const auto first = pool.spawn(kInitialStates[0]);
    ASSERT_TRUE(first);
    EXPECT_TRUE(pool.kill(*first));
    EXPECT_FALSE(pool.kill(*first));
    EXPECT_FALSE(pool.get(*first));
    const auto second = pool.spawn(kInitialStates[1]);
    ASSERT_TRUE(second);
    EXPECT_EQ(first->slot, second->slot);
    EXPECT_NE(first->generation, second->generation);
    EXPECT_FALSE(pool.kill(*first));
    const auto state = pool.get(*second);
    ASSERT_TRUE(state);
    EXPECT_EQ(state->velocity.x, kInitialStates[1].velocity.x);
    EXPECT_EQ(pool.block(0).initial_lifetime[0], kInitialStates[1].lifetime);
    EXPECT_EQ(pool.block(0).initial_color_a[0], kInitialStates[1].color.a);
    EXPECT_TRUE(pool.validate_invariants());
}

TEST(ParticlePool, ForeignAndInvalidHandlesCannotAccessOtherPool) {
    ParticlePool first{1};
    ParticlePool second{1};
    const auto a = first.spawn(kInitialStates[0]);
    const auto b = second.spawn(kInitialStates[0]);
    ASSERT_TRUE(a);
    ASSERT_TRUE(b);
    EXPECT_NE(a->pool_id, b->pool_id);
    EXPECT_FALSE(second.contains(*a));
    EXPECT_FALSE(second.kill(*a));
    EXPECT_FALSE(first.get(*b));
    auto invalid = *a;
    invalid.slot = std::numeric_limits<std::size_t>::max();
    EXPECT_FALSE(first.kill(invalid));
    EXPECT_FALSE(first.get(invalid));
    EXPECT_EQ(second.size(), 1u);
}

TEST(ParticlePool, PartialBlocksAreFilledBeforeEmptyBlocks) {
    ParticlePool pool{16};
    std::array<ParticleHandle, 9> handles{};
    for (auto& handle : handles) {
        const auto result = pool.spawn(kInitialStates[0]);
        ASSERT_TRUE(result);
        handle = *result;
    }
    EXPECT_EQ(pool.active_block_count(), 2u);
    EXPECT_EQ(pool.available_block_count(), 1u);
    EXPECT_TRUE(pool.kill(handles[3]));
    const auto reused = pool.spawn(kInitialStates[1]);
    ASSERT_TRUE(reused);
    EXPECT_EQ(reused->slot, 3u);
    EXPECT_EQ(pool.retain_alive(0, 0), 8u);
    EXPECT_EQ(pool.active_block_count(), 1u);
    const auto next = pool.spawn(kInitialStates[1]);
    ASSERT_TRUE(next);
    EXPECT_EQ(next->slot, 9u); // Блок 1 частичный, блок 0 уже пустой.
    EXPECT_TRUE(pool.validate_invariants());
}

TEST(ParticlePool, RetainMaskOnlyRemovesExistingParticles) {
    ParticlePool pool{3};
    const auto a = pool.spawn(kInitialStates[0]);
    const auto b = pool.spawn(kInitialStates[0]);
    const auto c = pool.spawn(kInitialStates[0]);
    ASSERT_TRUE(a && b && c);
    EXPECT_TRUE(pool.kill(*b));
    EXPECT_EQ(pool.retain_alive(0, 255), 0u);
    EXPECT_EQ(pool.block(0).alive_mask, 5);
    EXPECT_EQ(pool.retain_alive(0, 1), 1u);
    EXPECT_FALSE(pool.contains(*c));
    EXPECT_TRUE(pool.contains(*a));
    EXPECT_EQ(pool.size(), 1u);
    EXPECT_EQ(pool.block(0).lifetime[2], 0.0f);
    EXPECT_EQ(pool.block(0).color_a[2], 0.0f);
    EXPECT_EQ(pool.retain_alive(0, 0), 1u);
    EXPECT_EQ(pool.active_block_count(), 0u);
    EXPECT_EQ(pool.available_block_count(), 1u);
    EXPECT_TRUE(pool.validate_invariants());
    EXPECT_THROW(pool.retain_alive(1, 0), std::out_of_range);
}

TEST(ParticlePool, InvalidParticleDoesNotMutateState) {
    ParticlePool pool{1};
    auto invalid = kInitialStates[0];
    invalid.lifetime = 0.0f;
    EXPECT_THROW(static_cast<void>(pool.spawn(invalid)), std::invalid_argument);
    invalid = kInitialStates[0];
    invalid.color.a = 1.1f;
    EXPECT_THROW(static_cast<void>(pool.spawn(invalid)), std::invalid_argument);
    invalid = kInitialStates[0];
    invalid.position.x = std::numeric_limits<float>::quiet_NaN();
    EXPECT_THROW(static_cast<void>(pool.spawn(invalid)), std::invalid_argument);
    invalid = kInitialStates[0];
    invalid.velocity.z = std::numeric_limits<float>::infinity();
    EXPECT_THROW(static_cast<void>(pool.spawn(invalid)), std::invalid_argument);
    EXPECT_EQ(pool.size(), 0u);
    EXPECT_TRUE(pool.validate_invariants());
}

TEST(ParticlePool, TableCursorWrapsAndDoesNotAdvanceOnExhaustion) {
    ParticlePool pool{1};
    std::size_t cursor = 1;
    const auto table = std::span<const Particle>{kInitialStates.data(), 2};
    auto first = pool.spawn_from_table(cursor, table);
    ASSERT_TRUE(first);
    EXPECT_EQ(cursor, 0u);
    EXPECT_EQ(pool.get(*first)->velocity.x, kInitialStates[1].velocity.x);
    EXPECT_FALSE(pool.spawn_from_table(cursor, table));
    EXPECT_EQ(cursor, 0u);
    pool.clear();
    auto second = pool.spawn_from_table(cursor, table);
    ASSERT_TRUE(second);
    EXPECT_EQ(cursor, 1u);
    EXPECT_FALSE(pool.contains(*first));
    EXPECT_THROW(static_cast<void>(pool.spawn_from_table(cursor, {})), std::invalid_argument);
    EXPECT_EQ(cursor, 1u);
}

TEST(ParticlePool, IndependentEmittersKeepTheirOwnCursors) {
    ParticlePool first{2};
    ParticlePool second{2};
    std::size_t a = 0;
    std::size_t b = 0;
    const auto first_handle = first.spawn_from_table(a);
    ASSERT_TRUE(first_handle);
    static_cast<void>(first.spawn_from_table(a));
    const auto second_handle = second.spawn_from_table(b);
    ASSERT_TRUE(second_handle);
    EXPECT_EQ(a, 2u);
    EXPECT_EQ(b, 1u);
    EXPECT_EQ(first.get(*first_handle)->velocity.x, second.get(*second_handle)->velocity.x);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ParticlePool, MovePreservesSourceHandlesAndInvalidatesReplacedPool) {
    ParticlePool first{9};
    const auto first_handle = first.spawn(kInitialStates[0]);
    ASSERT_TRUE(first_handle);
    ParticlePool moved{std::move(first)};
    EXPECT_TRUE(moved.contains(*first_handle));
    EXPECT_FALSE(first.contains(*first_handle));
    EXPECT_TRUE(moved.validate_invariants());
    ParticlePool target{2};
    const auto replaced = target.spawn(kInitialStates[0]);
    ASSERT_TRUE(replaced);
    target = std::move(moved);
    EXPECT_TRUE(target.contains(*first_handle));
    EXPECT_FALSE(target.contains(*replaced));
    EXPECT_TRUE(target.validate_invariants());
    EXPECT_TRUE(moved.validate_invariants());
    auto& alias = target;
    target = std::move(alias);
    // std::unique_ptr гарантирует сохранение владельца при self move-assignment.
    EXPECT_TRUE(target.contains(*first_handle));
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(ParticlePool, DifferentEffectTablesUseOnePoolWithoutSpecializedClasses) {
    constexpr EmitterConfig smoke{{0, 0, 0}, {0, 0.3f, 0}, 8.0f, {0.4f, 0.4f, 0.4f, 0.5f}, 0.1f};
    constexpr EmitterConfig sparks{{0, 0, 0}, {3, 4, 0}, 0.5f, {1.0f, 0.2f, 0.0f, 1.0f}, 1.0f};
    constexpr auto smoke_states = generate_initial_states<2>(smoke, 11u);
    constexpr auto spark_states = generate_initial_states<2>(sparks, 17u);
    ParticlePool pool{2};
    std::size_t smoke_cursor = 0;
    std::size_t spark_cursor = 0;
    const auto a = pool.spawn_from_table(smoke_cursor, smoke_states);
    const auto b = pool.spawn_from_table(spark_cursor, spark_states);
    ASSERT_TRUE(a && b);
    EXPECT_EQ(pool.get(*a)->lifetime, 8.0f);
    EXPECT_EQ(pool.get(*b)->lifetime, 0.5f);
    EXPECT_EQ(pool.get(*a)->color.a, 0.5f);
    EXPECT_EQ(pool.get(*b)->color.a, 1.0f);
    EXPECT_EQ(smoke_cursor, 1u);
    EXPECT_EQ(spark_cursor, 1u);
    EXPECT_TRUE(pool.validate_invariants());
}

TEST(ParticlePool, ActiveIterationIsReadOnlyAndSkipsEmptyBlocks) {
    ParticlePool pool{24};
    for (int i = 0; i < 9; ++i) {
        ASSERT_TRUE(pool.spawn(kInitialStates[0]));
    }
    static_cast<void>(pool.retain_alive(0, 0));
    std::size_t visited = 0;
    std::size_t alive = 0;
    pool.for_each_active_block([&](const ParticleBlock& block) {
        ++visited;
        alive += alive_lane_count(block);
    });
    EXPECT_EQ(visited, 1u);
    EXPECT_EQ(alive, pool.size());
    EXPECT_TRUE(pool.validate_invariants());
}

TEST(ParticlePool, TenThousandParticlesAndNonMultipleTail) {
    ParticlePool pool{10001};
    std::vector<ParticleHandle> handles;
    handles.reserve(pool.capacity());
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < pool.capacity(); ++i) {
        auto handle = pool.spawn_from_table(cursor);
        ASSERT_TRUE(handle);
        handles.push_back(*handle);
    }
    EXPECT_EQ(pool.size(), 10001u);
    EXPECT_EQ(pool.block_count(), 1251u);
    EXPECT_EQ(pool.block(1250).valid_mask, 1);
    EXPECT_EQ(pool.block(1250).alive_mask, 1);
    ASSERT_TRUE(pool.validate_invariants());
    for (std::size_t i = 0; i < handles.size(); i += 2) {
        EXPECT_TRUE(pool.kill(handles[i]));
    }
    EXPECT_TRUE(pool.validate_invariants());
    pool.clear();
    pool.clear();
    EXPECT_TRUE(pool.empty());
    EXPECT_EQ(pool.available(), 10001u);
    EXPECT_TRUE(pool.validate_invariants());
}

TEST(ParticlePool, MixedOperationsMatchSlotModel) {
    ParticlePool pool{19};
    std::array<std::optional<ParticleHandle>, 19> expected{};
    std::uint32_t random = 17;
    for (int step = 0; step < 500; ++step) {
        random = static_cast<std::uint32_t>(std::uint64_t{random} * 1664525u + 1013904223u);
        if (random % 3 == 0) {
            const auto result = pool.spawn(kInitialStates[random % kInitialStates.size()]);
            if (result) {
                ASSERT_FALSE(expected[result->slot]);
                expected[result->slot] = *result;
            } else {
                EXPECT_EQ(pool.size(), pool.capacity());
            }
        } else {
            const auto slot = random % expected.size();
            if (expected[slot]) {
                const auto old = *expected[slot];
                EXPECT_TRUE(pool.kill(old));
                EXPECT_FALSE(pool.kill(old));
                expected[slot].reset();
            }
        }
        if (step % 97 == 0) {
            pool.clear();
            expected.fill(std::nullopt);
        }
        std::size_t count = 0;
        for (const auto& value : expected) {
            if (value) {
                ++count;
                EXPECT_TRUE(pool.contains(*value));
            }
        }
        ASSERT_EQ(pool.size(), count);
        ASSERT_TRUE(pool.validate_invariants());
    }
}

TEST(ParticlePool, RejectsCapacityOutsideBlockIndexRange) {
    if constexpr (sizeof(std::size_t) > sizeof(std::uint32_t)) {
        EXPECT_THROW((ParticlePool{std::numeric_limits<std::size_t>::max()}), std::length_error);
    }
}

} // namespace
