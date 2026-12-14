#include <particles/containers/particle_vector.hpp>
#include <particles/memory/pool_stl_allocator.hpp>

#include <gtest/gtest.h>

#include <array>
#include <list>
#include <numeric>
#include <random>
#include <string>
#include <vector>

namespace {
using namespace particles;
using Alloc = PoolSTLAllocator<int>;
using Traits = std::allocator_traits<Alloc>;
static_assert(!Traits::is_always_equal::value);
static_assert(!Traits::propagate_on_container_copy_assignment::value);
static_assert(Traits::propagate_on_container_move_assignment::value);
static_assert(Traits::propagate_on_container_swap::value);
static_assert(std::same_as<Traits::rebind_alloc<double>, PoolSTLAllocator<double>>);
static_assert(std::is_nothrow_copy_constructible_v<Alloc>);
static_assert(std::is_nothrow_move_constructible_v<Alloc>);

TEST(PoolSTLAllocator, DefaultEmptyAndZeroSizedRequests) {
    Alloc empty;
    EXPECT_EQ(empty.allocate(0), nullptr);
    EXPECT_EQ(Traits::max_size(empty), 0u);
    EXPECT_THROW(static_cast<void>(empty.allocate(1)), std::bad_alloc);
    empty.deallocate(nullptr, 0);
    PoolResource zero{0, 64};
    Alloc allocator{zero};
    EXPECT_EQ(zero.block_count(), 0u);
    EXPECT_EQ(zero.available_blocks(), 0u);
    EXPECT_EQ(zero.requested_bytes(), 0u);
    EXPECT_EQ(allocator.allocate(0), nullptr);
    EXPECT_THROW(static_cast<void>(allocator.allocate(1)), std::bad_alloc);
}

TEST(PoolSTLAllocator, RejectsInvalidConfigurationAndSizeOverflow) {
    EXPECT_THROW((PoolResource{1, 0}), std::invalid_argument);
    EXPECT_THROW((PoolResource{1, 64, 0}), std::invalid_argument);
    EXPECT_THROW((PoolResource{1, 64, 3}), std::invalid_argument);
    const auto max = std::numeric_limits<std::size_t>::max();
    EXPECT_THROW((PoolResource{max, 64}), std::bad_array_new_length);
    EXPECT_THROW((PoolResource{1, max}), std::bad_array_new_length);
    PoolResource resource{1, 64};
    Alloc allocator{resource};
    EXPECT_THROW(static_cast<void>(allocator.allocate(max)), std::bad_array_new_length);
    EXPECT_EQ(resource.available_blocks(), 1u);
}

TEST(PoolSTLAllocator, ArrayElementsAreContiguousAndSlotsDoNotOverlap) {
    PoolResource resource{2, 17 * sizeof(int)};
    Alloc allocator{resource};
    auto* a = Traits::allocate(allocator, 17);
    auto* b = Traits::allocate(allocator, 17);
    for (int i = 0; i < 17; ++i) {
        Traits::construct(allocator, a + i, i);
        Traits::construct(allocator, b + i, 100 + i);
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(a + i) - reinterpret_cast<std::uintptr_t>(a),
                  static_cast<std::uintptr_t>(i) * sizeof(int));
    }
    EXPECT_EQ(std::accumulate(a, a + 17, 0), 136);
    EXPECT_EQ(std::accumulate(b, b + 17, 0), 1836);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(a) % 64u, 0u);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(b) % 64u, 0u);
    EXPECT_EQ(resource.requested_bytes(), 34 * sizeof(int));
    for (int i = 0; i < 17; ++i) {
        Traits::destroy(allocator, a + i);
        Traits::destroy(allocator, b + i);
    }
    allocator.deallocate(a, 17);
    allocator.deallocate(b, 17);
    EXPECT_EQ(resource.available_blocks(), 2u);
    EXPECT_EQ(resource.requested_bytes(), 0u);
}

TEST(PoolSTLAllocator, FailedRequestsPreserveStateAndReturnedBlockIsReusable) {
    PoolResource resource{2, 64};
    Alloc allocator{resource};
    auto* a = allocator.allocate(16);
    EXPECT_EQ(allocator.max_size(), 16u);
    EXPECT_THROW(static_cast<void>(allocator.allocate(17)), std::bad_alloc);
    EXPECT_EQ(resource.outstanding_allocations(), 1u);
    auto* b = allocator.allocate(1);
    EXPECT_THROW(static_cast<void>(allocator.allocate(1)), std::bad_alloc);
    EXPECT_EQ(resource.requested_bytes(), 17 * sizeof(int));
    allocator.deallocate(a, 16);
    auto* reused = allocator.allocate(3);
    EXPECT_EQ(reused, a);
    EXPECT_EQ(resource.requested_bytes(), 4 * sizeof(int));
    allocator.deallocate(reused, 3);
    allocator.deallocate(b, 1);
    EXPECT_EQ(resource.available_blocks(), 2u);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(PoolSTLAllocator, RebindEqualityAndAllocationSurviveResourceFacade) {
    Alloc survivor;
    {
        PoolResource resource{2, 128};
        survivor = Alloc{resource};
        PoolResource different{2, 128};
        EXPECT_NE(survivor, Alloc{different});
        PoolSTLAllocator<double> rebound{survivor};
        EXPECT_EQ(survivor, rebound);
        auto* p = rebound.allocate(8);
        PoolSTLAllocator<double>{survivor}.deallocate(p, 8);
        auto moved = std::move(resource);
        EXPECT_EQ(resource.block_count(), 0u);
        EXPECT_EQ(moved.available_blocks(), 2u);
        EXPECT_EQ(survivor, Alloc{moved});
    }
    auto* values = survivor.allocate(32);
    Traits::construct(survivor, values, 42);
    EXPECT_EQ(*values, 42);
    Traits::destroy(survivor, values);
    Alloc{survivor}.deallocate(values, 32);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

struct alignas(256) WideValue {
    int number;
};

TEST(PoolSTLAllocator, StrongAlignmentAndUnsupportedReboundDoNotCorruptPool) {
    PoolResource resource{2, 512, 256};
    PoolSTLAllocator<WideValue, 32> wide{resource};
    auto* values = wide.allocate(2);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(values) % 256u, 0u);
    std::construct_at(values, WideValue{7});
    std::construct_at(values + 1, WideValue{9});
    EXPECT_EQ(values[1].number, 9);
    std::destroy_n(values, 2);
    wide.deallocate(values, 2);
    PoolResource narrow{1, 512};
    PoolSTLAllocator<WideValue> unsupported{narrow};
    EXPECT_EQ(unsupported.max_size(), 0u);
    EXPECT_THROW(static_cast<void>(unsupported.allocate(1)), std::bad_alloc);
    EXPECT_EQ(narrow.available_blocks(), 1u);
}

TEST(PoolSTLAllocator, ResourceMayBeReusedWithDifferentNontrivialTypes) {
    PoolResource resource{1, 512};
    PoolSTLAllocator<std::string> strings{resource};
    auto* p = strings.allocate(2);
    std::construct_at(p, "first");
    std::construct_at(p + 1, "second");
    EXPECT_EQ(p[1], "second");
    std::destroy_n(p, 2);
    strings.deallocate(p, 2);
    Alloc integers{resource};
    auto* q = integers.allocate(100);
    for (int i = 0; i < 100; ++i) {
        Traits::construct(integers, q + i, i);
    }
    EXPECT_EQ(std::accumulate(q, q + 100, 0), 4950);
    std::destroy_n(q, 100);
    integers.deallocate(q, 100);
    EXPECT_EQ(resource.available_blocks(), 1u);
}

TEST(PoolSTLAllocator, OwnVectorAndStandardVectorGrowAndReturnTheirBlocks) {
    PoolResource resource{4, 1024};
    {
        ParticleVector<int, Alloc> own{Alloc{resource}};
        std::vector<int, Alloc> standard{Alloc{resource}};
        for (int i = 0; i < 200; ++i) {
            own.push_back(i);
            standard.push_back(i);
        }
        ASSERT_EQ(own.size(), standard.size());
        EXPECT_TRUE(std::equal(own.begin(), own.end(), standard.begin()));
        EXPECT_EQ(resource.outstanding_allocations(), 2u);
        own.clear();
        standard.clear();
        EXPECT_EQ(resource.outstanding_allocations(), 2u);
    }
    EXPECT_EQ(resource.available_blocks(), 4u);
}

TEST(PoolSTLAllocator, StandardListRebindsItsNodesAndReturnsStorage) {
    PoolResource resource{8, 256};
    {
        std::list<int, Alloc> list{Alloc{resource}};
        list.push_back(4);
        list.push_front(2);
        list.push_back(8);
        EXPECT_EQ(std::accumulate(list.begin(), list.end(), 0), 14);
        list.erase(std::next(list.begin()));
        EXPECT_EQ(list.size(), 2u);
    }
    EXPECT_EQ(resource.available_blocks(), 8u);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(PoolSTLAllocator, CopyKeepsTargetResourceWhileMoveAndSwapPropagate) {
    PoolResource first{5, 1024}, second{5, 1024};
    using Vector = ParticleVector<int, Alloc>;
    {
        Vector a{Alloc{first}}, b{Alloc{second}};
        a.push_back(7);
        b.push_back(42);
        b = a;
        EXPECT_EQ(b.get_allocator(), Alloc{second});
        EXPECT_EQ(b[0], 7);
        EXPECT_EQ(first.outstanding_allocations(), 1u);
        EXPECT_EQ(second.outstanding_allocations(), 1u);
        b = std::move(a);
        EXPECT_EQ(b.get_allocator(), Alloc{first});
        EXPECT_EQ(second.outstanding_allocations(), 0u);
        Vector c{Alloc{second}};
        c.push_back(99);
        b.swap(c);
        EXPECT_EQ(b.get_allocator(), Alloc{second});
        EXPECT_EQ(c.get_allocator(), Alloc{first});
        EXPECT_EQ(b[0], 99);
        EXPECT_EQ(c[0], 7);
    }
    EXPECT_EQ(first.available_blocks(), 5u);
    EXPECT_EQ(second.available_blocks(), 5u);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

struct ThrowOnCopy {
    static inline int alive = 0;
    static inline int copies_left = 100;
    int number;
    explicit ThrowOnCopy(int value) : number(value) { ++alive; }
    ThrowOnCopy(const ThrowOnCopy& other) : number(other.number) {
        if (copies_left-- == 0) {
            throw std::runtime_error("copy failed");
        }
        ++alive;
    }
    ~ThrowOnCopy() noexcept { --alive; }
};

TEST(PoolSTLAllocator, FailedRelocationDestroysPartialObjectsAndReturnsNewBlock) {
    PoolResource resource{2, 1024};
    {
        ParticleVector<ThrowOnCopy, PoolSTLAllocator<ThrowOnCopy>> values{
            PoolSTLAllocator<ThrowOnCopy>{resource}};
        values.reserve(4);
        for (int i = 0; i < 4; ++i) {
            values.emplace_back(i);
        }
        auto* before = values.data();
        ThrowOnCopy::copies_left = 2;
        EXPECT_THROW(values.reserve(8), std::runtime_error);
        EXPECT_EQ(values.data(), before);
        EXPECT_EQ(values.size(), 4u);
        EXPECT_EQ(ThrowOnCopy::alive, 4);
        EXPECT_EQ(resource.outstanding_allocations(), 1u);
        EXPECT_EQ(resource.available_blocks(), 1u);
        for (int i = 0; i < 4; ++i) {
            EXPECT_EQ(values[static_cast<std::size_t>(i)].number, i);
        }
        ThrowOnCopy::copies_left = 100;
    }
    EXPECT_EQ(ThrowOnCopy::alive, 0);
    EXPECT_EQ(resource.available_blocks(), 2u);
}

TEST(PoolSTLAllocator, ExhaustedVectorGrowthKeepsExistingBufferAndValues) {
    PoolResource resource{1, 1024};
    ParticleVector<int, Alloc> values{Alloc{resource}};
    values.reserve(4);
    for (int i = 0; i < 4; ++i) {
        values.push_back(i);
    }
    const auto* data = values.data();
    EXPECT_THROW(values.push_back(4), std::bad_alloc);
    EXPECT_EQ(values.data(), data);
    EXPECT_EQ(values.size(), 4u);
    EXPECT_EQ(resource.requested_bytes(), 4 * sizeof(int));
    EXPECT_EQ(values[3], 3);
}

TEST(PoolSTLAllocator, MixedSizeReusePreservesAllOutstandingArrays) {
    PoolResource resource{32, 64};
    Alloc allocator{resource};
    std::array<int*, 32> pointers{};
    std::array<std::size_t, 32> lengths{};
    std::array<int, 32> markers{};
    std::mt19937 random{71};
    std::size_t live = 0;
    for (int step = 0; step < 5000; ++step) {
        const auto index = static_cast<std::size_t>(random() % pointers.size());
        if (pointers[index] != nullptr) {
            std::destroy_n(pointers[index], lengths[index]);
            allocator.deallocate(pointers[index], lengths[index]);
            pointers[index] = nullptr;
            --live;
        } else {
            lengths[index] = 1u + random() % 16u;
            pointers[index] = allocator.allocate(lengths[index]);
            markers[index] = step;
            std::uninitialized_fill_n(pointers[index], lengths[index], step);
            ++live;
        }
        std::size_t bytes = 0;
        for (std::size_t i = 0; i < pointers.size(); ++i) {
            if (pointers[i] != nullptr) {
                ASSERT_EQ(pointers[i][0], markers[i]);
                ASSERT_EQ(pointers[i][lengths[i] - 1], markers[i]);
                bytes += lengths[i] * sizeof(int);
            }
        }
        ASSERT_EQ(resource.available_blocks(), 32u - live);
        ASSERT_EQ(resource.requested_bytes(), bytes);
    }
    for (std::size_t i = 0; i < pointers.size(); ++i) {
        if (pointers[i] != nullptr) {
            std::destroy_n(pointers[i], lengths[i]);
            allocator.deallocate(pointers[i], lengths[i]);
        }
    }
    EXPECT_EQ(resource.available_blocks(), 32u);
    EXPECT_EQ(resource.requested_bytes(), 0u);
}
} // namespace
