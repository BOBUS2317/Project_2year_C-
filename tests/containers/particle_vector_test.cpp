#include <particles/containers/particle_vector.hpp>
#include <particles/core/concepts.hpp>
#include <particles/memory/arena_allocator.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using particles::ParticleVector;
using IntVector = ParticleVector<int>;
static_assert(std::contiguous_iterator<IntVector::iterator>);
static_assert(std::contiguous_iterator<IntVector::const_iterator>);
static_assert(std::convertible_to<IntVector::iterator, IntVector::const_iterator>);
static_assert(!std::convertible_to<IntVector::const_iterator, IntVector::iterator>);
static_assert(std::ranges::contiguous_range<IntVector>);
static_assert(std::ranges::contiguous_range<const IntVector>);
static_assert(particles::ContiguousParticleContainer<ParticleVector<particles::Particle>>);
static_assert(!particles::ContiguousParticleContainer<IntVector>);
static_assert(!std::is_copy_constructible_v<ParticleVector<std::unique_ptr<int>>>);

TEST(ParticleVector, EmptyRangesAndCheckedAccess) {
    IntVector values;
    EXPECT_TRUE(values.empty());
    EXPECT_EQ(values.data(), nullptr);
    EXPECT_EQ(values.begin() + 0, values.end());
    EXPECT_EQ(std::distance(values.begin(), values.end()), 0);
    EXPECT_EQ(std::to_address(values.begin()), nullptr);
    std::ranges::sort(values);
    EXPECT_THROW(values.at(0), std::out_of_range);
    EXPECT_THROW(values.front(), std::out_of_range);
    EXPECT_THROW(values.back(), std::out_of_range);
    EXPECT_THROW(values.pop_back(), std::out_of_range);
}

TEST(ParticleVector, GrowthMatchesStandardVectorAndReservePreservesAddresses) {
    IntVector actual;
    std::vector<int> expected;
    for (int i = 0; i < 100; ++i) {
        actual.push_back(i);
        expected.push_back(i);
    }
    EXPECT_TRUE(std::ranges::equal(actual, expected));
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(actual.data()) % 64u, 0u);
    auto* address = actual.data();
    actual.reserve(actual.capacity());
    EXPECT_EQ(actual.data(), address);
    actual.pop_back();
    expected.pop_back();
    EXPECT_TRUE(std::ranges::equal(actual, expected));
    actual.clear();
    EXPECT_TRUE(actual.empty());
    EXPECT_EQ(actual.data(), address);
    EXPECT_EQ(actual.begin(), actual.end());
}

TEST(ParticleVector, IteratorsSupportAlgorithmsArithmeticAndConstAccess) {
    IntVector values;
    for (int value : {3, 1, 2}) {
        values.push_back(value);
    }
    std::ranges::sort(values);
    for (auto& value : values) {
        value *= 10;
    }
    const auto& constant = values;
    EXPECT_EQ(constant.front(), 10);
    EXPECT_EQ(constant.back(), 30);
    EXPECT_EQ(constant.at(1), 20);
    auto it = values.begin();
    EXPECT_EQ(*it++, 10);
    EXPECT_EQ(*++it, 30);
    EXPECT_EQ(*it--, 30);
    EXPECT_EQ(*--it, 10);
    EXPECT_EQ(it[2], 30);
    EXPECT_EQ(*(2 + it), 30);
    EXPECT_EQ(constant.cend() - values.begin(), 3);
    EXPECT_EQ(values.end() - constant.cbegin(), 3);
    EXPECT_TRUE(values.begin() < constant.end());
    EXPECT_EQ(std::to_address(constant.cbegin()), values.data());
}

TEST(ParticleVector, SelfReferencingAppendSurvivesReallocation) {
    ParticleVector<std::string> values;
    values.reserve(1);
    values.emplace_back("hello");
    values.push_back(values[0]);
    EXPECT_EQ(values.at(0), "hello");
    EXPECT_EQ(values.at(1), "hello");
    values.emplace_back(values[0].c_str());
    EXPECT_EQ(values.back(), "hello");
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ParticleVector, CopiesAreIndependentAndMovesTransferOwnership) {
    IntVector first;
    first.push_back(1);
    auto second = first;
    second[0] = 2;
    EXPECT_EQ(first[0], 1);
    first = second;
    EXPECT_EQ(first[0], 2);
    auto& alias = first;
    first = alias;
    first = std::move(alias);
    EXPECT_EQ(first[0], 2);
    auto* address = first.data();
    IntVector moved{std::move(first)};
    EXPECT_EQ(moved.data(), address);
    EXPECT_TRUE(first.empty());
    first.push_back(7);
    EXPECT_EQ(first[0], 7);
    second = std::move(moved);
    EXPECT_EQ(second.data(), address);
    EXPECT_TRUE(moved.empty());
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(ParticleVector, SupportsMoveOnlyElementsAndResize) {
    ParticleVector<std::unique_ptr<int>> values;
    values.push_back(std::make_unique<int>(42));
    values.resize(3);
    EXPECT_EQ(*values[0], 42);
    EXPECT_FALSE(values[1]);
    values.resize(1);
    EXPECT_EQ(values.size(), 1u);
    IntVector numbers;
    numbers.resize(5);
    EXPECT_TRUE(std::ranges::all_of(numbers, [](int n) { return n == 0; }));
}

struct Fragile {
    inline static int alive = 0;
    inline static int copies_before_throw = -1;
    inline static int defaults_before_throw = -1;
    int value;

    explicit Fragile(int n = 0) : value(n) {
        if (n == 99 || (n == 0 && defaults_before_throw == 0)) {
            throw std::runtime_error("constructor failed");
        }
        if (n == 0 && defaults_before_throw > 0) {
            --defaults_before_throw;
        }
        ++alive;
    }
    Fragile(const Fragile& other) : value(other.value) {
        if (copies_before_throw == 0) {
            throw std::runtime_error("copy failed");
        }
        if (copies_before_throw > 0) {
            --copies_before_throw;
        }
        ++alive;
    }
    Fragile(Fragile&& other) noexcept(false) : value(other.value) {
        other.value = -1;
        ++alive;
    }
    ~Fragile() { --alive; }
};

TEST(ParticleVector, ReserveAndCopyAssignmentRollBackOnCopyException) {
    ASSERT_EQ(Fragile::alive, 0);
    {
        ParticleVector<Fragile> source;
        source.reserve(3);
        source.emplace_back(1);
        source.emplace_back(2);
        auto* address = source.data();
        Fragile::copies_before_throw = 1;
        EXPECT_THROW(source.reserve(10), std::runtime_error);
        EXPECT_EQ(source.data(), address);
        EXPECT_EQ(source.size(), 2u);
        EXPECT_EQ(source[0].value, 1);
        EXPECT_EQ(source[1].value, 2);
        EXPECT_EQ(Fragile::alive, 2);
        ParticleVector<Fragile> target;
        target.emplace_back(7);
        Fragile::copies_before_throw = 1;
        EXPECT_THROW(target = source, std::runtime_error);
        EXPECT_EQ(target.at(0).value, 7);
        EXPECT_EQ(Fragile::alive, 3);
        Fragile::copies_before_throw = -1;
    }
    EXPECT_EQ(Fragile::alive, 0);
}

TEST(ParticleVector, FailedAppendDestroysTailAndKeepsOriginalElements) {
    ASSERT_EQ(Fragile::alive, 0);
    {
        ParticleVector<Fragile> values;
        values.reserve(2);
        values.emplace_back(1);
        values.emplace_back(2);
        auto* address = values.data();
        EXPECT_THROW(values.emplace_back(99), std::runtime_error);
        EXPECT_EQ(values.data(), address);
        Fragile::copies_before_throw = 1;
        EXPECT_THROW(values.emplace_back(3), std::runtime_error);
        EXPECT_EQ(values.data(), address);
        EXPECT_EQ(values.size(), 2u);
        EXPECT_EQ(values[0].value, 1);
        EXPECT_EQ(values[1].value, 2);
        EXPECT_EQ(Fragile::alive, 2);
        Fragile::copies_before_throw = -1;
    }
    EXPECT_EQ(Fragile::alive, 0);
}

TEST(ParticleVector, FailedResizeDestroysOnlyNewlyConstructedElements) {
    ASSERT_EQ(Fragile::alive, 0);
    {
        ParticleVector<Fragile> values;
        values.emplace_back(7);
        Fragile::defaults_before_throw = 1;
        EXPECT_THROW(values.resize(5), std::runtime_error);
        EXPECT_EQ(values.size(), 1u);
        EXPECT_EQ(values[0].value, 7);
        EXPECT_EQ(Fragile::alive, 1);
        Fragile::defaults_before_throw = -1;
    }
    EXPECT_EQ(Fragile::alive, 0);
}

TEST(ParticleVector, RejectsLengthOverflowBeforeAllocation) {
    IntVector values;
    EXPECT_THROW(values.reserve(std::numeric_limits<std::size_t>::max()), std::length_error);
    EXPECT_TRUE(values.empty());
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ParticleVector, ArenaPropagationAndLifetime) {
    particles::Arena first{4096};
    particles::Arena second{4096};
    using Vector = ParticleVector<int, particles::ArenaAllocator<int>>;
    {
        Vector a{particles::ArenaAllocator<int>{first}};
        Vector b{particles::ArenaAllocator<int>{second}};
        a.push_back(1);
        b.push_back(2);
        b = a;
        EXPECT_EQ(b[0], 1);
        EXPECT_TRUE(b.get_allocator() == particles::ArenaAllocator<int>{second});
        b = std::move(a);
        EXPECT_TRUE(b.get_allocator() == particles::ArenaAllocator<int>{first});
        EXPECT_EQ(second.outstanding_allocations(), 0u);
        EXPECT_FALSE(first.try_reset());
    }
    EXPECT_TRUE(first.try_reset());
    EXPECT_TRUE(second.try_reset());
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

// Stateful allocator без propagation: перенос между разными ресурсами должен
// создавать новый буфер, а не передавать чужой адрес не тому аллокатору.
template <typename T> struct NonPropagating {
    template <typename U> friend struct NonPropagating;
    using value_type = T;
    particles::ArenaAllocator<T> allocator;
    NonPropagating() = default;
    explicit NonPropagating(const particles::Arena& arena) : allocator(arena) {}
    template <typename U> NonPropagating(const NonPropagating<U>& other) : allocator(other.allocator) {}
    T* allocate(std::size_t n) { return allocator.allocate(n); }
    void deallocate(T* p, std::size_t n) noexcept { allocator.deallocate(p, n); }
    template <typename U> bool operator==(const NonPropagating<U>& other) const {
        return allocator == other.allocator;
    }
};

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ParticleVector, UnequalNonPropagatingAllocatorsRelocateAndRejectSwap) {
    particles::Arena first{4096};
    particles::Arena second{4096};
    {
        ParticleVector<std::string, NonPropagating<std::string>> a{NonPropagating<std::string>{first}};
        ParticleVector<std::string, NonPropagating<std::string>> b{NonPropagating<std::string>{second}};
        a.emplace_back("first");
        b.emplace_back("second");
        EXPECT_THROW(a.swap(b), std::invalid_argument);
        EXPECT_EQ(a[0], "first");
        EXPECT_EQ(b[0], "second");
        auto* address = a.data();
        b = std::move(a);
        EXPECT_NE(b.data(), address);
        EXPECT_EQ(b.at(0), "first");
        EXPECT_TRUE(a.empty());
        EXPECT_TRUE(b.get_allocator() == NonPropagating<std::string>{second});
    }
    EXPECT_EQ(first.outstanding_allocations(), 0u);
    EXPECT_EQ(second.outstanding_allocations(), 0u);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(ParticleVector, ArenaExhaustionKeepsExistingBuffer) {
    particles::Arena arena{64};
    ParticleVector<int, particles::ArenaAllocator<int>> values{particles::ArenaAllocator<int>{arena}};
    values.reserve(2);
    values.push_back(11);
    auto* address = values.data();
    EXPECT_THROW(values.reserve(100), std::bad_alloc);
    EXPECT_EQ(values.data(), address);
    EXPECT_EQ(values.at(0), 11);
    EXPECT_EQ(arena.outstanding_allocations(), 1u);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ParticleVector, EqualNonPropagatingAllocatorsCanTransferStorageAndSwap) {
    particles::Arena arena{4096};
    using Vector = ParticleVector<int, NonPropagating<int>>;
    Vector first{NonPropagating<int>{arena}};
    Vector second{NonPropagating<int>{arena}};
    first.push_back(1);
    second.push_back(2);
    auto* address = first.data();
    second = std::move(first);
    EXPECT_EQ(second.data(), address);
    // Прямой вызов сохраняет проверку swap для moved-from; ADL проверен отдельно.
    first.swap(second);
    EXPECT_EQ(first.at(0), 1);
    EXPECT_TRUE(second.empty());
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

template <typename T> struct CopyPropagating : NonPropagating<T> {
    using value_type = T;
    using propagate_on_container_copy_assignment = std::true_type;
    using NonPropagating<T>::NonPropagating;
    template <typename U> struct rebind {
        using other = CopyPropagating<U>;
    };
};

TEST(ParticleVector, CopyPropagationReplacesAllocatorAndReturnsOldBuffer) {
    particles::Arena first{4096};
    particles::Arena second{4096};
    using Vector = ParticleVector<int, CopyPropagating<int>>;
    {
        Vector a{CopyPropagating<int>{first}};
        Vector b{CopyPropagating<int>{second}};
        a.push_back(1);
        b.push_back(2);
        b = a;
        EXPECT_EQ(b.at(0), 1);
        EXPECT_TRUE(b.get_allocator().allocator == particles::ArenaAllocator<int>{first});
        EXPECT_EQ(second.outstanding_allocations(), 0u);
    }
    EXPECT_EQ(first.outstanding_allocations(), 0u);
}

TEST(ParticleVector, SwapsPropagatingArenaAllocatorsWithTheirBuffers) {
    particles::Arena first{1024};
    particles::Arena second{1024};
    using Vector = ParticleVector<int, particles::ArenaAllocator<int>>;
    Vector a{particles::ArenaAllocator<int>{first}};
    Vector b{particles::ArenaAllocator<int>{second}};
    a.push_back(1);
    b.push_back(2);
    swap(a, b);
    EXPECT_EQ(a.at(0), 2);
    EXPECT_EQ(b.at(0), 1);
    EXPECT_TRUE(a.get_allocator() == particles::ArenaAllocator<int>{second});
    EXPECT_TRUE(b.get_allocator() == particles::ArenaAllocator<int>{first});
}

} // namespace
