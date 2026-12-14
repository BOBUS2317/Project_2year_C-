#include <particles/memory/arena_allocator.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using particles::Arena;
using particles::ArenaAllocator;

TEST(ArenaAllocator, DefaultAndZeroSizedResources) {
    ArenaAllocator<int> empty;
    EXPECT_EQ(empty.allocate(0), nullptr);
    EXPECT_THROW(static_cast<void>(empty.allocate(1)), std::bad_alloc);
    Arena zero{0};
    ArenaAllocator<int> allocator{zero};
    EXPECT_EQ(allocator.allocate(0), nullptr);
    EXPECT_THROW(static_cast<void>(allocator.allocate(1)), std::bad_alloc);
    EXPECT_EQ(zero.outstanding_allocations(), 0u);
    EXPECT_TRUE(zero.try_reset());
}

TEST(ArenaAllocator, FitsExactlyAndPreservesStateOnFailure) {
    Arena arena{64};
    ArenaAllocator<int, alignof(int)> allocator{arena};
    auto* all = allocator.allocate(64 / sizeof(int));
    EXPECT_EQ(arena.remaining_bytes(), 0u);
    EXPECT_EQ(arena.outstanding_allocations(), 1u);
    EXPECT_THROW(static_cast<void>(allocator.allocate(1)), std::bad_alloc);
    EXPECT_EQ(arena.used_bytes(), 64u);
    EXPECT_EQ(arena.outstanding_allocations(), 1u);
    EXPECT_FALSE(arena.try_reset());
    allocator.deallocate(all, 64 / sizeof(int));
    EXPECT_EQ(arena.used_bytes(), 64u);
    EXPECT_TRUE(arena.try_reset());
    EXPECT_EQ(arena.used_bytes(), 0u);
    auto* reused = allocator.allocate(64 / sizeof(int));
    EXPECT_EQ(reused, all);
    allocator.deallocate(reused, 64 / sizeof(int));
}

TEST(ArenaAllocator, PaddingAndNonOverlappingAllocations) {
    Arena arena{256};
    ArenaAllocator<std::byte> allocator{arena};
    auto* a = allocator.allocate(1);
    auto* b = allocator.allocate(1);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(a) % 64u, 0u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(b) % 64u, 0u);
    EXPECT_GE(b - a, 64);
    EXPECT_EQ(arena.used_bytes(), 65u);
    allocator.deallocate(a, 1);
    allocator.deallocate(b, 1);
    EXPECT_TRUE(arena.try_reset());
}

TEST(ArenaAllocator, FailedLargeRequestDoesNotPreventSmallerRequest) {
    Arena arena{16};
    ArenaAllocator<int, alignof(int)> allocator{arena};
    EXPECT_THROW(static_cast<void>(allocator.allocate(100)), std::bad_alloc);
    EXPECT_EQ(arena.used_bytes(), 0u);
    auto* value = allocator.allocate(1);
    ASSERT_NE(value, nullptr);
    allocator.deallocate(value, 1);
}

TEST(ArenaAllocator, RejectsCountOverflowWithoutChangingArena) {
    Arena arena{128};
    ArenaAllocator<double> allocator{arena};
    EXPECT_THROW(static_cast<void>(allocator.allocate(std::numeric_limits<std::size_t>::max())),
                 std::bad_array_new_length);
    EXPECT_EQ(arena.used_bytes(), 0u);
    EXPECT_EQ(arena.outstanding_allocations(), 0u);
}

TEST(ArenaAllocator, RebindSharesResourceAndIndependentArenasAreNotEqual) {
    Arena first{512};
    Arena second{512};
    ArenaAllocator<int> a{first};
    using Rebound = std::allocator_traits<decltype(a)>::rebind_alloc<double>;
    static_assert(std::same_as<Rebound, ArenaAllocator<double>>);
    Rebound b{a};
    EXPECT_TRUE(a == b);
    EXPECT_FALSE(a == ArenaAllocator<int>{second});
    auto* value = b.allocate(1);
    EXPECT_EQ(first.outstanding_allocations(), 1u);
    Rebound copy{b};
    copy.deallocate(value, 1);
    EXPECT_TRUE(first.try_reset());
}

struct alignas(256) Overaligned {
    int value;
};

TEST(ArenaAllocator, SupportsStrongerAlignmentInsideArena) {
    Arena arena{1024};
    ArenaAllocator<Overaligned, 32> allocator{arena};
    auto* value = allocator.allocate(1);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(value) % 256u, 0u);
    std::construct_at(value);
    EXPECT_EQ(value->value, 0);
    std::destroy_at(value);
    allocator.deallocate(value, 1);
}

TEST(ArenaAllocator, VectorClearDoesNotPermitResetButDestructionDoes) {
    Arena arena{4096};
    {
        std::vector<std::string, ArenaAllocator<std::string>> values{ArenaAllocator<std::string>{arena}};
        values.reserve(8);
        values.emplace_back("hello");
        values.emplace_back("arena");
        EXPECT_EQ(values.at(1), "arena");
        EXPECT_FALSE(arena.try_reset());
        values.clear();
        EXPECT_FALSE(arena.try_reset());
    }
    EXPECT_EQ(arena.outstanding_allocations(), 0u);
    EXPECT_TRUE(arena.try_reset());
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ArenaAllocator, MoveAssignmentPropagatesResourceAndReturnsOldStorage) {
    Arena first{2048};
    Arena second{2048};
    using Vector = std::vector<int, ArenaAllocator<int>>;
    {
        Vector source{ArenaAllocator<int>{first}};
        Vector target{ArenaAllocator<int>{second}};
        source.push_back(42);
        target.push_back(7);
        target = std::move(source);
        EXPECT_EQ(target.at(0), 42);
        EXPECT_TRUE(target.get_allocator() == ArenaAllocator<int>{first});
        EXPECT_EQ(second.outstanding_allocations(), 0u);
    }
    EXPECT_EQ(first.outstanding_allocations(), 0u);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(ArenaAllocator, CopyAssignmentKeepsTargetResourceAndSwapExchangesIt) {
    Arena first{1024};
    Arena second{1024};
    using Vector = std::vector<int, ArenaAllocator<int>>;
    Vector a{ArenaAllocator<int>{first}};
    Vector b{ArenaAllocator<int>{second}};
    a.push_back(1);
    b.push_back(2);
    a = b;
    EXPECT_EQ(a.at(0), 2);
    EXPECT_TRUE(a.get_allocator() == ArenaAllocator<int>{first});
    a.swap(b);
    EXPECT_TRUE(a.get_allocator() == ArenaAllocator<int>{second});
    EXPECT_TRUE(b.get_allocator() == ArenaAllocator<int>{first});
}

TEST(ArenaAllocator, FailedVectorReserveKeepsExistingElements) {
    Arena arena{64};
    using Vector = std::vector<int, ArenaAllocator<int>>;
    Vector values{ArenaAllocator<int>{arena}};
    values.reserve(2);
    values.push_back(11);
    values.push_back(22);
    const auto used = arena.used_bytes();
    EXPECT_THROW(values.reserve(1000), std::bad_alloc);
    EXPECT_EQ(values.at(0), 11);
    EXPECT_EQ(values.at(1), 22);
    EXPECT_EQ(arena.used_bytes(), used);
    EXPECT_EQ(arena.outstanding_allocations(), 1u);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ArenaAllocator, AllocatorKeepsMemoryAliveAfterFacadeDestruction) {
    ArenaAllocator<int> allocator;
    int* value = nullptr;
    {
        Arena arena{128};
        allocator = ArenaAllocator<int>{arena};
        value = allocator.allocate(1);
        std::construct_at(value, 99);
        Arena moved{std::move(arena)};
        // Проверяем документированный контракт пустого объекта после move.

        EXPECT_EQ(arena.capacity(), 0u);
        EXPECT_EQ(moved.outstanding_allocations(), 1u);
    }
    EXPECT_EQ(*value, 99);
    std::destroy_at(value);
    allocator.deallocate(value, 1);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

} // namespace
