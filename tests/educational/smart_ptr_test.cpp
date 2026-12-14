#include <particles/educational/smart_ptr.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>

namespace {

namespace edu = particles::educational;
static_assert(!std::is_copy_constructible_v<edu::UniquePtr<int>>);
static_assert(std::is_nothrow_move_constructible_v<edu::UniquePtr<int>>);
static_assert(std::is_copy_constructible_v<edu::SharedPtr<int>>);

struct Tracked {
    inline static int alive = 0;
    int value;
    explicit Tracked(int n) : value(n) { ++alive; }
    ~Tracked() { --alive; }
};

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(EducationalUniquePtr, EmptyMoveReleaseAndReset) {
    edu::UniquePtr<int> empty;
    EXPECT_FALSE(empty);
    auto first = edu::make_unique<int>(42);
    auto* address = first.get();
    edu::UniquePtr<int> second{std::move(first)};
    EXPECT_FALSE(first);
    EXPECT_EQ(second.get(), address);
    EXPECT_EQ(*second, 42);
    second.reset(second.get()); // Защищённый self-reset учебного указателя.
    EXPECT_EQ(*second, 42);
    std::unique_ptr<int> external{second.release()};
    EXPECT_FALSE(second);
    EXPECT_EQ(*external, 42);
    second.reset(new int{7});
    EXPECT_EQ(*second, 7);
    second.reset();
    EXPECT_FALSE(second);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

struct CountingDeleter {
    int* calls;
    void operator()(Tracked* pointer) const noexcept {
        ++*calls;
        delete pointer;
    }
};

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(EducationalUniquePtr, MoveAssignmentUsesCorrectStatefulDeleters) {
    ASSERT_EQ(Tracked::alive, 0);
    int first_calls = 0;
    int second_calls = 0;
    {
        edu::UniquePtr<Tracked, CountingDeleter> first{new Tracked{1}, CountingDeleter{&first_calls}};
        edu::UniquePtr<Tracked, CountingDeleter> second{new Tracked{2}, CountingDeleter{&second_calls}};
        second = std::move(first);
        EXPECT_EQ(second_calls, 1);
        EXPECT_EQ(second->value, 1);
        EXPECT_FALSE(first);
        auto& alias = second;
        second = std::move(alias);
        EXPECT_EQ(second->value, 1);
    }
    EXPECT_EQ(first_calls, 1);
    EXPECT_EQ(second_calls, 1);
    EXPECT_EQ(Tracked::alive, 0);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(EducationalUniquePtr, SwapPreservesPairingAndUnwindingReleasesResource) {
    ASSERT_EQ(Tracked::alive, 0);
    int a = 0;
    int b = 0;
    try {
        edu::UniquePtr<Tracked, CountingDeleter> first{new Tracked{1}, CountingDeleter{&a}};
        edu::UniquePtr<Tracked, CountingDeleter> second{new Tracked{2}, CountingDeleter{&b}};
        swap(first, second);
        EXPECT_EQ(first->value, 2);
        EXPECT_EQ(second->value, 1);
        throw std::runtime_error("test");
    } catch (const std::runtime_error&) {
    }
    EXPECT_EQ(a, 1);
    EXPECT_EQ(b, 1);
    EXPECT_EQ(Tracked::alive, 0);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(EducationalSharedPtr, CopyMoveAndSelfAssignmentHaveCorrectCounts) {
    ASSERT_EQ(Tracked::alive, 0);
    {
        auto first = edu::make_shared<Tracked>(42);
        EXPECT_EQ(first.use_count(), 1u);
        auto second = first;
        EXPECT_EQ(first.use_count(), 2u);
        edu::SharedPtr<Tracked> third{std::move(second)};
        EXPECT_FALSE(second);
        EXPECT_EQ(second.use_count(), 0u);
        EXPECT_EQ(third->value, 42);
        auto& alias = third;
        third = alias;
        third = std::move(alias);
        EXPECT_EQ(third.use_count(), 2u);
        first.reset();
        EXPECT_EQ(third.use_count(), 1u);
        EXPECT_EQ(Tracked::alive, 1);
        third.reset();
        EXPECT_EQ(Tracked::alive, 0);
    }
    EXPECT_EQ(Tracked::alive, 0);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(EducationalSharedPtr, CustomDeleterSurvivesCopiesAndRunsExactlyOnce) {
    int calls = 0;
    edu::WeakPtr<Tracked> weak;
    {
        edu::SharedPtr<Tracked> owner{new Tracked{8}, CountingDeleter{&calls}};
        weak = owner;
        auto copy = owner;
        owner.reset();
        EXPECT_EQ(calls, 0);
        EXPECT_EQ(copy.use_count(), 1u);
    }
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(Tracked::alive, 0);
    EXPECT_TRUE(weak.expired());
    EXPECT_FALSE(weak.lock());
    weak.reset();
    EXPECT_EQ(calls, 1);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(EducationalSharedPtr, AcceptsMoveOnlyDeleter) {
    int calls = 0;
    {
        // Clang19 теряет RAII-владение unique_ptr при переносе lambda в control block.
        // Время жизни проверяется счётчиками ниже и ASan/LeakSanitizer.
        // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
        auto deleter = [token = std::make_unique<int>(99), &calls](Tracked* pointer) noexcept {
            calls += *token == 99 ? 1 : 0;
            delete pointer;
        };
        edu::SharedPtr<Tracked> owner{new Tracked{4}, std::move(deleter)};
        EXPECT_EQ(owner->value, 4);
    }
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(Tracked::alive, 0);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(EducationalSharedPtr, NullPointerAndEmptyOwnershipAreDifferent) {
    edu::SharedPtr<int> empty{nullptr};
    EXPECT_FALSE(empty);
    EXPECT_EQ(empty.use_count(), 0u);
    int calls = 0;
    {
        edu::SharedPtr<int> owner{nullptr, [&calls](int* pointer) noexcept {
                                      EXPECT_EQ(pointer, nullptr);
                                      ++calls;
                                  }};
        EXPECT_FALSE(owner);
        EXPECT_EQ(owner.use_count(), 1u);
        edu::WeakPtr<int> weak{owner};
        EXPECT_FALSE(weak.expired());
        auto locked = weak.lock();
        EXPECT_FALSE(locked);
        EXPECT_EQ(locked.use_count(), 2u);
    }
    EXPECT_EQ(calls, 1);
}

TEST(EducationalSharedPtr, ResetAndSwapReleasePreviousResources) {
    ASSERT_EQ(Tracked::alive, 0);
    {
        auto first = edu::make_shared<Tracked>(1);
        auto second = edu::make_shared<Tracked>(2);
        swap(first, second);
        EXPECT_EQ(first->value, 2);
        first.reset(new Tracked{3});
        EXPECT_EQ(first->value, 3);
        EXPECT_EQ(Tracked::alive, 2);
        second = first;
        EXPECT_EQ(Tracked::alive, 1);
        EXPECT_EQ(first.use_count(), 2u);
        first = edu::SharedPtr<Tracked>{};
        EXPECT_EQ(second.use_count(), 1u);
    }
    EXPECT_EQ(Tracked::alive, 0);
}

TEST(EducationalWeakPtr, LockExtendsLifetimeUntilItsOwnReset) {
    ASSERT_EQ(Tracked::alive, 0);
    auto owner = edu::make_shared<Tracked>(5);
    edu::WeakPtr<Tracked> weak{owner};
    EXPECT_EQ(owner.use_count(), 1u);
    auto locked = weak.lock();
    EXPECT_EQ(owner.use_count(), 2u);
    owner.reset();
    EXPECT_EQ(locked->value, 5);
    EXPECT_FALSE(weak.expired());
    locked.reset();
    EXPECT_EQ(Tracked::alive, 0);
    EXPECT_TRUE(weak.expired());
    EXPECT_FALSE(weak.lock());
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(EducationalWeakPtr, CopyMoveAssignmentAndSwapDoNotOwnObject) {
    edu::WeakPtr<int> empty;
    EXPECT_TRUE(empty.expired());
    EXPECT_FALSE(empty.lock());
    auto owner = edu::make_shared<int>(17);
    edu::WeakPtr<int> first{owner};
    auto second = first;
    edu::WeakPtr<int> third{std::move(second)};
    EXPECT_TRUE(second.expired());
    auto& alias = third;
    third = alias;
    third = std::move(alias);
    swap(first, empty);
    EXPECT_TRUE(first.expired());
    second = empty;
    third.reset();
    EXPECT_EQ(owner.use_count(), 1u);
    owner.reset();
    EXPECT_TRUE(second.expired());
    EXPECT_TRUE(empty.expired());
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

struct Node {
    inline static int alive = 0;
    edu::SharedPtr<Node> child;
    edu::WeakPtr<Node> parent;
    Node() { ++alive; }
    ~Node() { --alive; }
};

TEST(EducationalWeakPtr, BackReferenceBreaksOwnershipCycle) {
    ASSERT_EQ(Node::alive, 0);
    {
        auto parent = edu::make_shared<Node>();
        auto child = edu::make_shared<Node>();
        parent->child = child;
        child->parent = parent;
        EXPECT_EQ(parent.use_count(), 1u);
        EXPECT_EQ(child.use_count(), 2u);
    }
    EXPECT_EQ(Node::alive, 0);
}

struct Throwing {
    Throwing() { throw std::runtime_error("constructor failed"); }
};

TEST(EducationalFactories, ConstructorExceptionsDoNotPublishOwner) {
    EXPECT_THROW(static_cast<void>(edu::make_unique<Throwing>()), std::runtime_error);
    EXPECT_THROW(static_cast<void>(edu::make_shared<Throwing>()), std::runtime_error);
}

struct alignas(256) Overaligned {
    int value;
};

TEST(EducationalFactories, CombinedAllocationRespectsObjectAlignment) {
    auto owner = edu::make_shared<Overaligned>();
    EXPECT_EQ(reinterpret_cast<std::uintptr_t>(owner.get()) % 256u, 0u);
    EXPECT_EQ(owner->value, 0);
}

// Потоки работают с разными экземплярами указателей. Сам общий объект
// содержит только atomic-данные: refcount не синхронизирует поля объекта.
TEST(EducationalSharedPtr, DistinctHandlesCanCopyAndLockConcurrently) {
    auto owner = edu::make_shared<std::atomic<int>>(0);
    edu::WeakPtr<std::atomic<int>> weak{owner};
    {
        std::array<std::jthread, 4> workers;
        for (auto& worker : workers) {
            worker = std::jthread([copy = owner, observer = weak] {
                for (int i = 0; i < 1000; ++i) {
                    auto another = copy;
                    auto locked = observer.lock();
                    if (locked) {
                        locked->fetch_add(1, std::memory_order_relaxed);
                    }
                }
            });
        }
    }
    EXPECT_EQ(owner->load(), 4000);
    EXPECT_EQ(owner.use_count(), 1u);
    owner.reset();
    EXPECT_TRUE(weak.expired());
}

struct ConcurrentObject {
    std::atomic<int>* destroyed;
    const int value = 17;
    explicit ConcurrentObject(std::atomic<int>* count) : destroyed(count) {}
    ~ConcurrentObject() { destroyed->fetch_add(1, std::memory_order_relaxed); }
};

TEST(EducationalWeakPtr, LockRacingWithLastOwnerCannotResurrectObject) {
    std::atomic<int> destroyed{0};
    std::atomic<int> errors{0};
    std::atomic<bool> start{false};
    auto owner = edu::make_shared<ConcurrentObject>(&destroyed);
    edu::WeakPtr<ConcurrentObject> weak{owner};
    {
        std::array<std::jthread, 4> workers;
        for (auto& worker : workers) {
            worker = std::jthread([observer = weak, &start, &errors] {
                while (!start.load(std::memory_order_acquire)) {
                    std::this_thread::yield();
                }
                for (int i = 0; i < 1000; ++i) {
                    auto locked = observer.lock();
                    if (locked && locked->value != 17) {
                        errors.fetch_add(1);
                    }
                }
            });
        }
        start.store(true, std::memory_order_release);
        owner.reset();
    }
    EXPECT_EQ(errors.load(), 0);
    EXPECT_EQ(destroyed.load(), 1);
    EXPECT_TRUE(weak.expired());
    EXPECT_FALSE(weak.lock());
}

} // namespace
