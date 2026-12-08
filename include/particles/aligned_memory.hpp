#pragma once

#include <concepts>
#include <cstddef>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>

namespace particles {

// Получает сырую память. Конструирование элементов — обязанность контейнера
// или make_aligned_array. Это основа пула, а не сам PoolAllocator.
template <typename T, std::size_t Alignment = 64>
class AlignedAllocator {
    static_assert(std::is_object_v<T> && !std::is_array_v<T>);
    static_assert(!std::is_const_v<T> && !std::is_volatile_v<T>);
    static_assert(Alignment != 0 && (Alignment & (Alignment - 1)) == 0,
                  "Alignment must be a nonzero power of two");

public:
    using value_type = T;
    using is_always_equal = std::true_type;

    static constexpr std::size_t kAlignment =
        Alignment < alignof(T) ? alignof(T) : Alignment;

    template <typename U>
    struct rebind {
        using other = AlignedAllocator<U, Alignment>;
    };

    constexpr AlignedAllocator() noexcept = default;

    template <typename U>
    constexpr AlignedAllocator(const AlignedAllocator<U, Alignment>&) noexcept {}

    [[nodiscard]] T* allocate(std::size_t count) {
        if (count > max_size()) {
            throw std::bad_array_new_length{};
        }
        if (count == 0) {
            return nullptr;
        }
        return static_cast<T*>(::operator new(count * sizeof(T),
                                              std::align_val_t{kAlignment}));
    }

    // Указатель должен быть получен от совместимого аллокатора и ещё не освобождён.
    void deallocate(T* pointer, std::size_t /*count*/) noexcept {
        ::operator delete(pointer, std::align_val_t{kAlignment});
    }

    [[nodiscard]] constexpr std::size_t max_size() const noexcept {
        return std::numeric_limits<std::size_t>::max() / sizeof(T);
    }

    template <typename U>
    constexpr bool operator==(const AlignedAllocator<U, Alignment>&) const noexcept {
        return true;
    }
};

template <typename T, std::size_t Alignment = 64>
struct AlignedArrayDeleter {
    static_assert(std::is_nothrow_destructible_v<T>);

    std::size_t count{};

    void operator()(T* pointer) const noexcept {
        if (pointer != nullptr) {
            std::destroy_n(pointer, count);
            AlignedAllocator<T, Alignment>{}.deallocate(pointer, count);
        }
    }
};

template <typename T, std::size_t Alignment = 64>
using AlignedArray = std::unique_ptr<T[], AlignedArrayDeleter<T, Alignment>>;

// Создаёт count объектов с инициализацией значениями: POD-поля будут нулевыми.
// Если конструктор бросит исключение, алгоритм уничтожит созданные элементы,
// а catch освободит выделенную память.
template <typename T, std::size_t Alignment = 64>
    requires std::default_initializable<T>
[[nodiscard]] AlignedArray<T, Alignment> make_aligned_array(std::size_t count) {
    AlignedAllocator<T, Alignment> allocator;
    T* pointer = allocator.allocate(count);
    if (pointer != nullptr) {
        try {
            std::uninitialized_value_construct_n(pointer, count);
        } catch (...) {
            allocator.deallocate(pointer, count);
            throw;
        }
    }
    return AlignedArray<T, Alignment>{pointer, AlignedArrayDeleter<T, Alignment>{count}};
}

} // namespace particles
