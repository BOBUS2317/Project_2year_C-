#include <particles/core/particle.hpp>
#include <particles/memory/aligned_memory.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

struct alignas(128) Overaligned {
    float value;
};

TEST(AlignedMemory, AlignsBaseAndValueInitializesParticles) {
    const auto particles = particles::make_aligned_array<particles::Particle>(17);
    ASSERT_NE(particles.get(), nullptr);
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(particles.get()) % 64u, 0u);
    for (std::size_t i = 0; i < 17; ++i) {
        EXPECT_EQ(particles[i].position.x, 0.0f);
        EXPECT_EQ(particles[i].lifetime, 0.0f);
        EXPECT_EQ(particles[i].color.a, 0.0f);
    }
    particles[16].lifetime = 5.0f;
    EXPECT_EQ(particles[16].lifetime, 5.0f);
}

TEST(AlignedMemory, RespectsStrongerTypeAlignment) {
    const auto values = particles::make_aligned_array<Overaligned, 32>(3);
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(reinterpret_cast<std::uintptr_t>(&values[i]) % 128u, 0u);
        EXPECT_EQ(values[i].value, 0.0f);
    }
}

TEST(AlignedMemory, EmptyArrayHasNoAllocation) {
    const auto empty = particles::make_aligned_array<float>(0);
    EXPECT_EQ(empty.get(), nullptr);
    EXPECT_EQ(empty.get_deleter().count, 0u);
}

TEST(AlignedMemory, RejectsSizeOverflowBeforeAllocation) {
    particles::AlignedAllocator<particles::Particle> allocator;
    EXPECT_THROW(static_cast<void>(allocator.allocate(allocator.max_size() + 1)), std::bad_array_new_length);
    EXPECT_THROW(static_cast<void>(particles::make_aligned_array<particles::Particle>(
                     std::numeric_limits<std::size_t>::max())),
                 std::bad_array_new_length);
}

struct Tracked {
    inline static int alive = 0;
    Tracked() { ++alive; }
    ~Tracked() { --alive; }
};

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(AlignedMemory, MoveAssignmentReleasesOldObjectsAndTransfersOwnership) {
    ASSERT_EQ(Tracked::alive, 0);
    {
        auto source = particles::make_aligned_array<Tracked>(3);
        auto target = particles::make_aligned_array<Tracked>(2);
        auto* address = source.get();
        EXPECT_EQ(Tracked::alive, 5);
        target = std::move(source);
        EXPECT_EQ(source.get(), nullptr);
        EXPECT_EQ(target.get(), address);
        EXPECT_EQ(target.get_deleter().count, 3u);
        EXPECT_EQ(Tracked::alive, 3);
        target.reset();
        EXPECT_EQ(Tracked::alive, 0);
    }
    EXPECT_EQ(Tracked::alive, 0);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

struct Throwing {
    inline static int alive = 0;
    inline static int attempts = 0;
    Throwing() {
        if (++attempts == 3) {
            throw std::runtime_error("construction failed");
        }
        ++alive;
    }
    ~Throwing() { --alive; }
};

TEST(AlignedMemory, RollsBackPartialConstruction) {
    Throwing::attempts = 0;
    ASSERT_EQ(Throwing::alive, 0);
    EXPECT_THROW(static_cast<void>(particles::make_aligned_array<Throwing>(5)), std::runtime_error);
    EXPECT_EQ(Throwing::attempts, 3);
    EXPECT_EQ(Throwing::alive, 0);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(AlignedMemory, WorksWithAllocatorTraitsAndVectorGrowth) {
    using Allocator = particles::AlignedAllocator<int>;
    using Rebound = std::allocator_traits<Allocator>::rebind_alloc<double>;
    static_assert(std::same_as<Rebound, particles::AlignedAllocator<double>>);
    static_assert(std::allocator_traits<Allocator>::is_always_equal::value);
    std::vector<int, Allocator> values;
    for (int i = 0; i < 100; ++i) {
        values.push_back(i);
    }
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(values.data()) % 64u, 0u);
    EXPECT_EQ(values.front(), 0);
    EXPECT_EQ(values.back(), 99);
    auto moved = std::move(values);
    EXPECT_EQ(moved.size(), 100u);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

} // namespace
