#pragma once

#include <particles/aligned_memory.hpp>

#include <concepts>
#include <cstddef>
#include <exception>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>

namespace particles {

// В этом пуле объекты существуют всё время жизни арены. acquire/release меняют
// занятость слотов; пользовательские конструкторы/деструкторы здесь не нужны.
template <typename T>
concept PoolValue = std::is_trivial_v<T> && std::is_standard_layout_v<T>
    && std::default_initializable<T> && std::is_nothrow_assignable_v<T&, T>;

template <PoolValue T, std::size_t Alignment = 64>
class PoolAllocator {
    static constexpr std::size_t kAlignment = AlignedAllocator<T, Alignment>::kAlignment;
    static constexpr std::size_t kEnd = std::numeric_limits<std::size_t>::max();

    // Каждый слот выровнен отдельно. Метаданные не занимают байты значения T.
    struct alignas(kAlignment) Slot {
        T value;
        std::size_t next;
        bool occupied;
    };

    struct State {
        AlignedArray<Slot, Alignment> slots;
        std::size_t capacity;
        std::size_t free_count;
        std::size_t head;

        explicit State(std::size_t count)
            : slots(make_aligned_array<Slot, Alignment>(count)), capacity(count),
              free_count(count), head(count == 0 ? kEnd : 0) {
            for (std::size_t i = 0; i < count; ++i) {
                slots[i].next = i + 1 == count ? kEnd : i + 1;
            }
        }

        void release(std::size_t index, T* pointer) noexcept {
            // Защита от подмены адреса через низкоуровневый unique_ptr::reset.
            if (index >= capacity || pointer != &slots[index].value
                || !slots[index].occupied) {
                std::terminate();
            }
            slots[index].occupied = false;
            slots[index].next = head;
            head = index;
            ++free_count;
        }
    };

public:
    // Невладеющий индексный вид. Слоты имеют собственный stride с метаданными,
    // поэтому их значения T нельзя ошибочно представлять как std::span<T>.
    class View {
        friend class PoolAllocator;
        State* state_ = nullptr;
        explicit View(State* state) noexcept : state_(state) {}

    public:
        View() noexcept = default;
        [[nodiscard]] std::size_t size() const noexcept { return state_ ? state_->capacity : 0; }
        T& operator[](std::size_t index) const noexcept { return state_->slots[index].value; }
    };

    // Вид действует, пока арена удерживается пулом или выданными владельцами.
    [[nodiscard]] View view() noexcept { return View{state_.get()}; }

    class Deleter {
        friend class PoolAllocator;

        // shared_ptr продлевает жизнь арены, но не делает операции потокобезопасными.
        std::shared_ptr<State> state_;
        std::size_t index_ = kEnd;

        Deleter(std::shared_ptr<State> state, std::size_t index) noexcept
            : state_(std::move(state)), index_(index) {}

    public:
        Deleter() noexcept = default;

        void operator()(T* pointer) const noexcept {
            if (pointer != nullptr) {
                if (!state_) {
                    std::terminate();
                }
                state_->release(index_, pointer);
            }
        }
    };

    using pointer = std::unique_ptr<T, Deleter>;

    explicit PoolAllocator(std::size_t capacity) {
        // Отклоняем переполнение до создания State и его control block.
        if (capacity > AlignedAllocator<Slot, Alignment>{}.max_size()) {
            throw std::bad_array_new_length{};
        }
        // Пустой пул не создаёт даже control block shared_ptr.
        if (capacity != 0) {
            state_ = std::make_shared<State>(capacity);
        }
    }

    PoolAllocator(const PoolAllocator&) = delete;
    PoolAllocator& operator=(const PoolAllocator&) = delete;
    PoolAllocator(PoolAllocator&&) noexcept = default;
    PoolAllocator& operator=(PoolAllocator&&) noexcept = default;
    ~PoolAllocator() = default;

    [[nodiscard]] std::size_t capacity() const noexcept {
        return state_ ? state_->capacity : 0;
    }

    [[nodiscard]] std::size_t available() const noexcept {
        return state_ ? state_->free_count : 0;
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return capacity() - available();
    }

    // O(1), без аллокаций. При заполнении возвращает пустой unique_ptr.
    [[nodiscard]] pointer try_acquire() noexcept {
        if (!state_ || state_->head == kEnd) {
            return pointer{};
        }
        const auto index = state_->head;
        auto& slot = state_->slots[index];
        state_->head = slot.next;
        slot.occupied = true;
        --state_->free_count;
        slot.value = T{};
        return pointer{&slot.value, Deleter{state_, index}};
    }

private:
    std::shared_ptr<State> state_;
};

} // namespace particles
