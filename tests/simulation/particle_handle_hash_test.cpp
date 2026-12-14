#include <particles/simulation/particle_handle_hash.hpp>
#include <particles/simulation/particle_pool.hpp>

#include <gtest/gtest.h>

#include <unordered_map>
#include <unordered_set>

namespace {
using namespace particles;

TEST(ParticleHandleHash, EqualKeysHaveEqualHashesIncludingEmptyHandle) {
    const boost::hash<ParticleHandle> hash;
    for (const ParticleHandle key : {ParticleHandle{}, ParticleHandle{7, 42, 19}}) {
        const auto copy = key;
        EXPECT_EQ(hash(key), hash(copy));
        EXPECT_EQ(hash(key), hash_value(key));
    }
}

TEST(ParticleHandleHash, PoolSlotAndGenerationAreIndependentKeyComponents) {
    std::unordered_set<ParticleHandle, boost::hash<ParticleHandle>> keys;
    const ParticleHandle first{1, 2, 3};
    keys.insert(first);
    EXPECT_TRUE(keys.contains(first));
    EXPECT_FALSE(keys.contains(ParticleHandle{9, 2, 3}));
    EXPECT_FALSE(keys.contains(ParticleHandle{1, 9, 3}));
    EXPECT_FALSE(keys.contains(ParticleHandle{1, 2, 9}));
    keys.insert(ParticleHandle{9, 2, 3});
    keys.insert(ParticleHandle{1, 9, 3});
    keys.insert(ParticleHandle{1, 2, 9});
    EXPECT_EQ(keys.size(), 4u); // Не требуем отсутствия коллизий самих чисел hash.
}

TEST(ParticleHandleHash, ReusedSlotDoesNotAcquireOldLabel) {
    ParticlePool pool{1};
    const auto old = pool.spawn(kInitialStates[0]);
    ASSERT_TRUE(old);
    std::unordered_map<ParticleHandle, int, boost::hash<ParticleHandle>> labels;
    labels.emplace(*old, 42);
    ASSERT_TRUE(pool.kill(*old));
    const auto replacement = pool.spawn(kInitialStates[1]);
    ASSERT_TRUE(replacement);
    EXPECT_EQ(replacement->slot, old->slot);
    EXPECT_FALSE(labels.contains(*replacement));
    EXPECT_EQ(labels.at(*old), 42);
    labels.emplace(*replacement, 99);
    EXPECT_EQ(labels.size(), 2u);
    EXPECT_EQ(labels.at(*replacement), 99);
}

TEST(ParticleHandleHash, DistinctPoolsCanTrackSameSlotAndGeneration) {
    ParticlePool first{1}, second{1};
    const auto a = first.spawn(kInitialStates[0]);
    const auto b = second.spawn(kInitialStates[0]);
    ASSERT_TRUE(a);
    ASSERT_TRUE(b);
    ASSERT_EQ(a->slot, b->slot);
    ASSERT_EQ(a->generation, b->generation);
    std::unordered_map<ParticleHandle, int, boost::hash<ParticleHandle>> labels;
    labels.emplace(*a, 11);
    labels.emplace(*b, 22);
    EXPECT_EQ(labels.size(), 2u);
    EXPECT_EQ(labels.at(*a), 11);
    EXPECT_EQ(labels.at(*b), 22);
}

} // namespace
