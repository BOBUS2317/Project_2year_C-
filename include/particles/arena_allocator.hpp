#pragma once

#include <particles/aligned_memory.hpp>

#include <cstddef>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>

namespace particles {

namespace detail {

struct ArenaState {
    AlignedArray<std::byte> bytes;
    std::size_t capacity;
    std::size_t used = 0;
    std::size_t outstanding = 0;

    explicit ArenaState(std::size_t size)
        : bytes(make_aligned_array<std::byte>(size)), capacity(size) {}

    void* allocate(std::size_t size, std::size_t alignment) {
        if (size == 0) {
            return nullptr;
        }
        if (used == capacity) {
            throw std::bad_alloc{};
        }
        void* address = bytes.get() + used;
        auto space = capacity - used;
        if (std::align(alignment, size, address, space) == nullptr) {
            throw std::bad_alloc{};
        }
        // std::align вычитает padding из space, но не size.
        used = capacity - space + size;
        ++outstanding;
        return address;
    }
};

} // namespace detail

template <typename T, std::size_t Alignment = 64>
class ArenaAllocator;

// Владелец фиксированной арены в байтах. Состояние разделяется с аллокаторами,
// поэтому их память сохраняется после перемещения/уничтожения этого фасада.
class Arena {
    template <typename T, std::size_t Alignment>
    friend class ArenaAllocator;

public:
    explicit Arena(std::size_t capacity)
        : state_(std::make_shared<detail::ArenaState>(capacity)) {}

    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    Arena(Arena&&) noexcept = default;
    Arena& operator=(Arena&&) noexcept = default;
    ~Arena() = default;

    [[nodiscard]] std::size_t capacity() const noexcept {
        return state_ ? state_->capacity : 0;
    }

    // Включает padding и ранее возвращённые участки.
    [[nodiscard]] std::size_t used_bytes() const noexcept {
        return state_ ? state_->used : 0;
    }

    [[nodiscard]] std::size_t remaining_bytes() const noexcept {
        return capacity() - used_bytes();
    }

    [[nodiscard]] std::size_t outstanding_allocations() const noexcept {
        return state_ ? state_->outstanding : 0;
    }

    // Объекты должны быть уничтожены, а все участки возвращены через deallocate.
    // Даже vector.clear() недостаточно: его capacity ещё занимает участок.
    [[nodiscard]] bool try_reset() noexcept {
        if (outstanding_allocations() != 0) {
            return false;
        }
        if (state_) {
            state_->used = 0;
        }
        return true;
    }

private:
    std::shared_ptr<detail::ArenaState> state_;
};

template <typename T, std::size_t Alignment>
class ArenaAllocator {
    template <typename U, std::size_t OtherAlignment>
    friend class ArenaAllocator;

    // Проверки T/Alignment и выбор более строгого выравнивания переиспользуются.
    static constexpr std::size_t kAlignment = AlignedAllocator<T, Alignment>::kAlignment;

public:
    using value_type = T;
    using is_always_equal = std::false_type;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap = std::true_type;

    template <typename U>
    struct rebind {
        using other = ArenaAllocator<U, Alignment>;
    };

    // Пустой аллокатор: ненулевое выделение бросает bad_alloc.
    ArenaAllocator() noexcept = default;
    explicit ArenaAllocator(const Arena& arena) noexcept : state_(arena.state_) {}

    template <typename U>
    ArenaAllocator(const ArenaAllocator<U, Alignment>& other) noexcept
        : state_(other.state_) {}

    [[nodiscard]] T* allocate(std::size_t count) {
        if (count > max_size()) {
            throw std::bad_array_new_length{};
        }
        if (count == 0) {
            return nullptr;
        }
        if (!state_) {
            throw std::bad_alloc{};
        }
        return static_cast<T*>(state_->allocate(count * sizeof(T), kAlignment));
    }

    // Контракт STL: pointer/count получены от совместимого аллокатора и
    // возвращаются ровно один раз после уничтожения объектов. Место не отматываем.
    void deallocate(T* pointer, std::size_t /*count*/) noexcept {
        if (pointer != nullptr) {
            --state_->outstanding;
        }
    }

    [[nodiscard]] constexpr std::size_t max_size() const noexcept {
        return std::numeric_limits<std::size_t>::max() / sizeof(T);
    }

    template <typename U>
    [[nodiscard]] bool operator==(const ArenaAllocator<U, Alignment>& other) const noexcept {
        return state_ == other.state_;
    }

private:
    std::shared_ptr<detail::ArenaState> state_;
};

} // namespace particles
