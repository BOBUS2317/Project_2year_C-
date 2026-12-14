#include <particles/containers/intrusive_list.hpp>
#include <particles/containers/particle_vector.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <iterator>
#include <list>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

struct Block {
    int value;
    particles::IntrusiveHook active;
    particles::IntrusiveHook available;
};
using List = particles::IntrusiveList<Block, &Block::active>;
using FreeList = particles::IntrusiveList<Block, &Block::available>;
static_assert(std::is_trivial_v<Block> && std::is_standard_layout_v<Block>);
static_assert(std::bidirectional_iterator<List::iterator>);
static_assert(std::bidirectional_iterator<List::const_iterator>);
static_assert(!std::random_access_iterator<List::iterator>);
static_assert(std::ranges::bidirectional_range<const List>);
static_assert(!std::is_copy_constructible_v<List>);
static_assert(std::is_nothrow_move_constructible_v<List>);
static_assert(!std::convertible_to<List::const_iterator, List::iterator>);

template <typename L> std::vector<int> values(const L& list) {
    std::vector<int> result;
    for (const auto& block : list) {
        result.push_back(block.value);
    }
    return result;
}

TEST(IntrusiveList, EmptyStorageRejectsIndicesAndHasEmptyRange) {
    List list{std::span<Block>{}};
    EXPECT_TRUE(list.empty());
    EXPECT_TRUE(list.validate());
    EXPECT_EQ(list.begin(), list.end());
    EXPECT_EQ(list.rbegin(), list.rend());
    EXPECT_EQ(list.front_index(), List::kEnd);
    EXPECT_EQ(list.back_index(), List::kEnd);
    EXPECT_FALSE(list.try_push_back(0));
    EXPECT_FALSE(list.erase(0));
    EXPECT_THROW(list.erase(list.end()), std::out_of_range);
}

TEST(IntrusiveList, FrontBackInsertionAndReverseIteration) {
    std::array<Block, 3> blocks{};
    blocks[0].value = 10;
    blocks[1].value = 20;
    blocks[2].value = 30;
    List list{blocks};
    EXPECT_TRUE(list.try_push_back(1));
    EXPECT_TRUE(list.try_push_front(0));
    EXPECT_TRUE(list.try_push_back(2));
    EXPECT_EQ(values(list), (std::vector<int>{10, 20, 30}));
    EXPECT_EQ(list.size(), 3u);
    EXPECT_EQ(list.front_index(), 0u);
    EXPECT_EQ(list.back_index(), 2u);
    std::vector<int> reversed;
    const auto& constant = list;
    for (auto it = constant.rbegin(); it != constant.rend(); ++it) {
        reversed.push_back(it->value);
    }
    EXPECT_EQ(reversed, (std::vector<int>{30, 20, 10}));
    auto it = list.end();
    EXPECT_EQ((--it)->value, 30);
    EXPECT_EQ((it--)->value, 30);
    EXPECT_EQ(it->value, 20);
    List::const_iterator read = list.begin();
    EXPECT_EQ(read++, constant.cbegin());
    EXPECT_EQ(read->value, 20);
    EXPECT_EQ(std::ranges::distance(list.begin(), constant.cend()), 3);
}

TEST(IntrusiveList, RejectsDuplicateForeignAndOutOfRangeOperations) {
    std::array<Block, 2> blocks{};
    List first{blocks};
    List second{blocks};
    EXPECT_TRUE(first.try_push_back(0));
    EXPECT_FALSE(first.try_push_front(0));
    EXPECT_FALSE(second.try_push_back(0));
    EXPECT_FALSE(second.erase(0));
    EXPECT_FALSE(first.try_push_back(2));
    EXPECT_FALSE(first.try_push_back(List::kEnd));
    EXPECT_FALSE(first.erase(List::kEnd));
    EXPECT_THROW(second.erase(first.begin()), std::out_of_range);
    EXPECT_TRUE(first.contains(0));
    EXPECT_FALSE(second.contains(0));
    EXPECT_TRUE(first.erase(0));
    EXPECT_FALSE(first.erase(0));
    EXPECT_TRUE(second.try_push_back(0));
}

TEST(IntrusiveList, ErasesMiddleHeadTailAndReusesHooks) {
    std::array<Block, 4> blocks{};
    List list{blocks};
    for (List::index_type i = 0; i < 4; ++i) {
        ASSERT_TRUE(list.try_push_back(i));
    }
    EXPECT_TRUE(list.erase(1));
    EXPECT_TRUE(list.erase(0));
    EXPECT_EQ(list.front_index(), 2u);
    EXPECT_TRUE(list.erase(3));
    EXPECT_EQ(list.back_index(), 2u);
    EXPECT_TRUE(list.erase(2));
    EXPECT_TRUE(list.empty());
    EXPECT_EQ(list.front_index(), List::kEnd);
    EXPECT_EQ(list.back_index(), List::kEnd);
    EXPECT_TRUE(list.try_push_front(1));
    EXPECT_TRUE(list.contains(1));
}

TEST(IntrusiveList, EraseDuringIterationReturnsNextElement) {
    std::array<Block, 8> blocks{};
    List list{blocks};
    for (List::index_type i = 0; i < 8; ++i) {
        blocks[i].value = static_cast<int>(i);
        ASSERT_TRUE(list.try_push_back(i));
    }
    for (auto it = list.begin(); it != list.end();) {
        if (it->value % 2 == 0) {
            it = list.erase(it);
        } else {
            ++it;
        }
    }
    EXPECT_EQ(values(list), (std::vector<int>{1, 3, 5, 7}));
    while (!list.empty()) {
        static_cast<void>(list.erase(list.begin()));
    }
    EXPECT_EQ(list.begin(), list.end());
}

TEST(IntrusiveList, TwoHooksKeepMembershipIndependent) {
    std::array<Block, 3> blocks{};
    List active{blocks};
    FreeList available{blocks};
    ASSERT_TRUE(active.try_push_back(1));
    ASSERT_TRUE(available.try_push_back(1));
    ASSERT_TRUE(available.try_push_back(2));
    EXPECT_TRUE(active.erase(1));
    EXPECT_TRUE(available.contains(1));
    EXPECT_EQ(available.size(), 2u);
    active.clear();
    EXPECT_EQ(available.size(), 2u);
    EXPECT_TRUE(active.try_push_back(2));
    available.clear();
    EXPECT_TRUE(active.contains(2));
}

TEST(IntrusiveList, DestructionUnlinksButDoesNotDestroyElements) {
    std::array<Block, 2> blocks{};
    blocks[0].value = 42;
    {
        List list{blocks};
        ASSERT_TRUE(list.try_push_back(0));
    }
    EXPECT_EQ(blocks[0].value, 42);
    List other{blocks};
    EXPECT_TRUE(other.try_push_back(0));
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(IntrusiveList, MoveRelabelsHooksAndLeavesSourceUnbound) {
    std::array<Block, 2> blocks{};
    List source{blocks};
    ASSERT_TRUE(source.try_push_back(1));
    auto destination = std::move(source);
    EXPECT_TRUE(source.empty());
    EXPECT_FALSE(source.try_push_back(0));
    EXPECT_TRUE(destination.contains(1));
    EXPECT_TRUE(destination.erase(1));
    EXPECT_TRUE(destination.try_push_back(0));
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(IntrusiveList, MoveAssignmentUnlinksPreviousStorage) {
    std::array<Block, 2> first{};
    std::array<Block, 2> second{};
    List source{first};
    List destination{second};
    ASSERT_TRUE(source.try_push_back(0));
    ASSERT_TRUE(destination.try_push_back(1));
    destination = std::move(source);
    EXPECT_TRUE(destination.contains(0));
    EXPECT_FALSE(source.contains(0));
    List previous{second};
    EXPECT_TRUE(previous.try_push_back(1));
    auto& alias = destination;
    destination = std::move(alias);
    EXPECT_TRUE(destination.contains(0));
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(IntrusiveList, WorksWithReservedParticleVector) {
    particles::ParticleVector<Block> blocks;
    blocks.reserve(3);
    blocks.resize(3);
    // После связывания размер/адреса блоков не меняем.
    List list{std::span<Block>{blocks.data(), blocks.size()}};
    ASSERT_TRUE(list.try_push_back(2));
    list.begin()->value = 7;
    EXPECT_EQ(blocks[2].value, 7);
    EXPECT_EQ(list.cbegin(), list.begin());
}

TEST(IntrusiveList, MixedOperationsMatchStandardListModel) {
    std::array<Block, 16> blocks{};
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        blocks[i].value = static_cast<int>(i);
    }
    List actual{blocks};
    std::list<int> expected;
    std::uint32_t random = 42;
    for (int step = 0; step < 300; ++step) {
        random = static_cast<std::uint32_t>(std::uint64_t{random} * 1664525u + 1013904223u);
        const auto index = (random >> 8u) % 16u;
        auto position = std::find(expected.begin(), expected.end(), static_cast<int>(index));
        const bool present = position != expected.end();
        switch ((random >> 24u) % 3u) {
        case 0:
            EXPECT_EQ(actual.try_push_front(index), !present);
            if (!present) {
                expected.push_front(static_cast<int>(index));
            }
            break;
        case 1:
            EXPECT_EQ(actual.try_push_back(index), !present);
            if (!present) {
                expected.push_back(static_cast<int>(index));
            }
            break;
        default:
            EXPECT_EQ(actual.erase(index), present);
            if (present) {
                expected.erase(position);
            }
        }
        ASSERT_EQ(actual.size(), expected.size());
        ASSERT_TRUE(actual.validate());
        EXPECT_EQ(values(actual), (std::vector<int>{expected.begin(), expected.end()}));
        for (List::index_type i = 0; i < 16; ++i) {
            EXPECT_EQ(actual.contains(i),
                      std::find(expected.begin(), expected.end(), static_cast<int>(i)) != expected.end());
        }
    }
}

} // namespace
