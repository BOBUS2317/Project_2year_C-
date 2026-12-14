#pragma once

#include <particles/memory/aligned_memory.hpp>

#include <algorithm>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <utility>

namespace particles {
namespace detail {

struct PoolStorageDeleter {
    std::size_t alignment;
    void operator()(std::byte* pointer) const noexcept {
        ::operator delete(pointer, std::align_val_t{alignment});
    }
};

// Метаданные отдельно от payload: освобождение не записывает free-list поверх T.
struct PoolResourceState {
    struct Slot {
        std::size_t next;
        std::size_t bytes = 0;
    };
    struct Config {
        std::size_t blocks, block_bytes, alignment, stride;
    };
    static constexpr auto kEnd = std::numeric_limits<std::size_t>::max();

    static Config checked(std::size_t blocks, std::size_t bytes, std::size_t alignment) {
        if (bytes == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0) {
            throw std::invalid_argument("Pool requires nonzero block size and power-of-two alignment");
        }
        alignment = std::max(alignment, alignof(std::max_align_t));
        const auto limit = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
        if (alignment > limit || bytes > limit - (alignment - 1)) {
            throw std::bad_array_new_length{};
        }
        const auto stride = ((bytes + alignment - 1) / alignment) * alignment;
        if (blocks > limit / stride || blocks > limit / sizeof(Slot)) {
            throw std::bad_array_new_length{};
        }
        return {blocks, bytes, alignment, stride};
    }

    Config config;
    std::unique_ptr<std::byte[], PoolStorageDeleter> storage;
    std::unique_ptr<Slot[]> slots;
    std::size_t head;
    std::size_t available;
    std::size_t requested_bytes = 0;

    explicit PoolResourceState(Config value)
        : config(value), storage(nullptr, PoolStorageDeleter{value.alignment}),
          slots(value.blocks == 0 ? nullptr : std::make_unique<Slot[]>(value.blocks)),
          head(value.blocks == 0 ? kEnd : 0), available(value.blocks) {
        if (value.blocks != 0) {
            storage.reset(static_cast<std::byte*>(
                ::operator new(value.blocks * value.stride, std::align_val_t{value.alignment})));
        }
        for (std::size_t i = 0; i < value.blocks; ++i) {
            slots[i].next = i + 1 == value.blocks ? kEnd : i + 1;
        }
    }

    void* allocate(std::size_t bytes, std::size_t alignment) {
        if (bytes > config.block_bytes || alignment > config.alignment || head == kEnd) {
            throw std::bad_alloc{};
        }
        const auto index = head;
        head = slots[index].next;
        slots[index].bytes = bytes;
        --available;
        requested_bytes += bytes;
        return storage.get() + index * config.stride;
    }

    void deallocate(void* pointer, std::size_t bytes) noexcept {
        const auto address = reinterpret_cast<std::uintptr_t>(pointer);
        const auto base = reinterpret_cast<std::uintptr_t>(storage.get());
        if (address < base || (address - base) % config.stride != 0 ||
            (address - base) / config.stride >= config.blocks) {
            std::terminate();
        }
        const auto index = (address - base) / config.stride;
        if (slots[index].bytes == 0 || slots[index].bytes != bytes) {
            std::terminate();
        }
        slots[index].bytes = 0;
        slots[index].next = head;
        head = index;
        ++available;
        requested_bytes -= bytes;
    }
};
} // namespace detail

template <typename T, std::size_t Alignment = 64> class PoolSTLAllocator;

// Пул одинаковых сырых блоков. Один allocate(n) занимает один блок целиком;
// внутри блока n объектов T расположены непрерывно, без метаданных между ними.
// Ресурс не растёт и не обращается к системному аллокатору после подготовки.
class PoolResource {
    template <typename T, std::size_t Alignment> friend class PoolSTLAllocator;

  public:
    PoolResource(std::size_t blocks, std::size_t block_bytes, std::size_t alignment = 64)
        : state_(std::make_shared<detail::PoolResourceState>(
              detail::PoolResourceState::checked(blocks, block_bytes, alignment))) {}
    PoolResource(const PoolResource&) = delete;
    PoolResource& operator=(const PoolResource&) = delete;
    PoolResource(PoolResource&&) noexcept = default;
    PoolResource& operator=(PoolResource&&) noexcept = default;
    ~PoolResource() = default;

    [[nodiscard]] std::size_t block_count() const noexcept { return state_ ? state_->config.blocks : 0; }
    [[nodiscard]] std::size_t block_bytes() const noexcept { return state_ ? state_->config.block_bytes : 0; }
    [[nodiscard]] std::size_t alignment() const noexcept { return state_ ? state_->config.alignment : 0; }
    [[nodiscard]] std::size_t available_blocks() const noexcept { return state_ ? state_->available : 0; }
    [[nodiscard]] std::size_t outstanding_allocations() const noexcept {
        return block_count() - available_blocks();
    }
    [[nodiscard]] std::size_t requested_bytes() const noexcept {
        return state_ ? state_->requested_bytes : 0;
    }

  private:
    std::shared_ptr<detail::PoolResourceState> state_;
};

template <typename T, std::size_t Alignment> class PoolSTLAllocator {
    template <typename U, std::size_t OtherAlignment> friend class PoolSTLAllocator;
    static constexpr auto kAlignment = AlignedAllocator<T, Alignment>::kAlignment;

  public:
    using value_type = T;
    using is_always_equal = std::false_type;
    using propagate_on_container_copy_assignment = std::false_type;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap = std::true_type;
    template <typename U> struct rebind {
        using other = PoolSTLAllocator<U, Alignment>;
    };

    PoolSTLAllocator() noexcept = default;
    explicit PoolSTLAllocator(const PoolResource& pool) noexcept : state_(pool.state_) {}
    template <typename U>
    PoolSTLAllocator(const PoolSTLAllocator<U, Alignment>& other) noexcept : state_(other.state_) {}

    [[nodiscard]] T* allocate(std::size_t count) {
        if (count > static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()) / sizeof(T)) {
            throw std::bad_array_new_length{};
        }
        if (count == 0) {
            return nullptr;
        }
        if (!state_) {
            throw std::bad_alloc{};
        }
        void* address = state_->allocate(count * sizeof(T), kAlignment);
        // Начинаем lifetime подходящего массива; сами T конструирует контейнер.
        // Это также корректно при повторном использовании блока с другим T.
        auto* bytes = ::new (address) std::byte[count * sizeof(T)];
        return std::launder(reinterpret_cast<T*>(bytes));
    }
    void deallocate(T* pointer, std::size_t count) noexcept {
        if (pointer != nullptr) {
            if (!state_ || count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
                std::terminate();
            }
            state_->deallocate(pointer, count * sizeof(T));
        }
    }
    [[nodiscard]] std::size_t max_size() const noexcept {
        return state_ && kAlignment <= state_->config.alignment ? state_->config.block_bytes / sizeof(T) : 0;
    }
    template <typename U, std::size_t OtherAlignment>
    [[nodiscard]] bool operator==(const PoolSTLAllocator<U, OtherAlignment>& other) const noexcept {
        return state_ == other.state_;
    }

  private:
    std::shared_ptr<detail::PoolResourceState> state_;
};
} // namespace particles
