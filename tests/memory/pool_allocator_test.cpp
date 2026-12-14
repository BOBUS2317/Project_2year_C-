#include <particles/core/particle.hpp>
#include <particles/memory/pool_allocator.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>

namespace {

using Pool = particles::PoolAllocator<particles::Particle>;
static_assert(!std::is_copy_constructible_v<Pool>);
static_assert(std::is_nothrow_move_constructible_v<Pool>);
static_assert(!std::is_copy_constructible_v<Pool::pointer>);
static_assert(particles::PoolValue<particles::Particle>);
static_assert(!particles::PoolValue<std::shared_ptr<int>>);

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(PoolAllocator, EmptyAndMovedFromPoolsAreUsable) {
    Pool empty{0};
    EXPECT_EQ(empty.capacity(), 0u);
    EXPECT_EQ(empty.available(), 0u);
    EXPECT_EQ(empty.size(), 0u);
    EXPECT_FALSE(empty.try_acquire());
    Pool target{std::move(empty)};
    EXPECT_FALSE(empty.try_acquire());
    EXPECT_FALSE(target.try_acquire());
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(PoolAllocator, ExhaustionDoesNotChangeOutstandingObjects) {
    Pool pool{2};
    auto first = pool.try_acquire();
    auto second = pool.try_acquire();
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_NE(first.get(), second.get());
    first->lifetime = 9.0f;
    EXPECT_EQ(pool.capacity(), 2u);
    EXPECT_EQ(pool.size(), 2u);
    EXPECT_EQ(pool.available(), 0u);
    EXPECT_FALSE(pool.try_acquire());
    EXPECT_EQ(first->lifetime, 9.0f);
}

TEST(PoolAllocator, EverySlotIsAlignedAndReturnedSlotIsZeroed) {
    Pool pool{2};
    auto first = pool.try_acquire();
    auto second = pool.try_acquire();
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(first.get()) % 64u, 0u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(second.get()) % 64u, 0u);
    auto* address = first.get();
    first->lifetime = 8.0f;
    first->color.a = 1.0f;
    first.reset();
    EXPECT_EQ(pool.available(), 1u);
    auto reused = pool.try_acquire();
    ASSERT_TRUE(reused);
    EXPECT_EQ(reused.get(), address);
    EXPECT_EQ(reused->lifetime, 0.0f);
    EXPECT_EQ(reused->color.a, 0.0f);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(PoolAllocator, OwnerMoveReturnsExactlyOneSlot) {
    Pool pool{2};
    auto first = pool.try_acquire();
    auto second = pool.try_acquire();
    auto* address = first.get();
    second = std::move(first);
    EXPECT_FALSE(first);
    EXPECT_EQ(second.get(), address);
    EXPECT_EQ(pool.size(), 1u);
    second.reset();
    EXPECT_EQ(pool.size(), 0u);
    EXPECT_EQ(pool.available(), 2u);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(PoolAllocator, PoolMoveKeepsOutstandingOwnersValid) {
    Pool source{2};
    auto value = source.try_acquire();
    ASSERT_TRUE(value);
    value->lifetime = 3.0f;
    Pool target{std::move(source)};
    EXPECT_EQ(source.capacity(), 0u);
    EXPECT_FALSE(source.try_acquire());
    EXPECT_EQ(value->lifetime, 3.0f);
    value.reset();
    EXPECT_EQ(target.available(), 2u);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(PoolAllocator, ArenaSurvivesPoolDestructionAndMoveAssignment) {
    Pool::pointer old_value;
    {
        Pool original{1};
        old_value = original.try_acquire();
        ASSERT_TRUE(old_value);
        old_value->lifetime = 17.0f;
        Pool replacement{2};
        original = std::move(replacement);
        EXPECT_EQ(original.capacity(), 2u);
        EXPECT_EQ(old_value->lifetime, 17.0f);
    }
    EXPECT_EQ(old_value->lifetime, 17.0f);
    old_value.reset();
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(PoolAllocator, RepeatedReuseDoesNotLoseFreeSlots) {
    Pool pool{3};
    for (int cycle = 0; cycle < 1000; ++cycle) {
        auto a = pool.try_acquire();
        auto b = pool.try_acquire();
        auto c = pool.try_acquire();
        ASSERT_TRUE(a);
        ASSERT_TRUE(b);
        ASSERT_TRUE(c);
        EXPECT_FALSE(pool.try_acquire());
        b.reset();
        auto d = pool.try_acquire();
        ASSERT_TRUE(d);
    }
    EXPECT_EQ(pool.available(), 3u);
}

TEST(PoolAllocator, UnwindingReturnsSlot) {
    Pool pool{1};
    try {
        auto value = pool.try_acquire();
        ASSERT_TRUE(value);
        throw 42;
    } catch (int) {
    }
    EXPECT_EQ(pool.available(), 1u);
}

struct alignas(128) OveralignedBlock {
    float data[8];
};

TEST(PoolAllocator, StrongerTypeAlignmentAndOverflow) {
    particles::PoolAllocator<OveralignedBlock, 32> pool{2};
    auto a = pool.try_acquire();
    auto b = pool.try_acquire();
    ASSERT_TRUE(a);
    ASSERT_TRUE(b);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(a.get()) % 128u, 0u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(b.get()) % 128u, 0u);
    EXPECT_THROW((Pool{std::numeric_limits<std::size_t>::max()}), std::bad_array_new_length);
}

} // namespace
