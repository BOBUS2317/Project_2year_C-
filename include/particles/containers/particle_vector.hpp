#pragma once

#include <particles/memory/aligned_memory.hpp>

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace particles {

template <typename T> class VectorIterator {
    template <typename U> friend class VectorIterator;

  public:
    using value_type = std::remove_const_t<T>;
    using difference_type = std::ptrdiff_t;
    using pointer = T*;
    using reference = T&;
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept = std::contiguous_iterator_tag;

    constexpr VectorIterator() noexcept = default;
    constexpr explicit VectorIterator(pointer value) noexcept : pointer_(value) {}

    template <typename U>
        requires std::convertible_to<U*, T*>
    constexpr VectorIterator(VectorIterator<U> other) noexcept : pointer_(other.pointer_) {}

    constexpr reference operator*() const noexcept { return *pointer_; }
    constexpr pointer operator->() const noexcept { return pointer_; }
    constexpr reference operator[](difference_type n) const noexcept { return *(*this + n); }
    constexpr VectorIterator& operator++() noexcept {
        ++pointer_;
        return *this;
    }
    constexpr VectorIterator operator++(int) noexcept {
        auto old = *this;
        ++*this;
        return old;
    }
    constexpr VectorIterator& operator--() noexcept {
        --pointer_;
        return *this;
    }
    constexpr VectorIterator operator--(int) noexcept {
        auto old = *this;
        --*this;
        return old;
    }
    constexpr VectorIterator& operator+=(difference_type n) noexcept {
        // Пустой диапазон допускает begin()+0 без арифметики nullptr.
        if (n != 0) {
            pointer_ += n;
        }
        return *this;
    }
    constexpr VectorIterator& operator-=(difference_type n) noexcept {
        if (n != 0) {
            pointer_ -= n;
        }
        return *this;
    }
    constexpr VectorIterator operator+(difference_type n) const noexcept {
        auto result = *this;
        result += n;
        return result;
    }
    constexpr VectorIterator operator-(difference_type n) const noexcept {
        auto result = *this;
        result -= n;
        return result;
    }
    friend constexpr VectorIterator operator+(difference_type n, VectorIterator it) noexcept {
        return it + n;
    }
    template <typename U>
        requires std::same_as<std::remove_const_t<U>, value_type>
    constexpr difference_type operator-(VectorIterator<U> other) const noexcept {
        return pointer_ == other.pointer_ ? 0 : pointer_ - other.pointer_;
    }
    template <typename U>
        requires std::same_as<std::remove_const_t<U>, value_type>
    constexpr bool operator==(VectorIterator<U> other) const noexcept {
        return pointer_ == other.pointer_;
    }
    template <typename U>
        requires std::same_as<std::remove_const_t<U>, value_type>
    constexpr auto operator<=>(VectorIterator<U> other) const noexcept {
        return pointer_ <=> other.pointer_;
    }

  private:
    pointer pointer_ = nullptr;
};

// Контейнер общего назначения, несмотря на имя: блоки частиц, числа, строки.
// Ограничение релокации исключает move-only типы с бросающим move-конструктором.
template <typename T, typename Alloc = AlignedAllocator<T>> class ParticleVector {
    using Traits = std::allocator_traits<Alloc>;
    static_assert(std::same_as<typename Traits::value_type, T>);
    static_assert(std::same_as<typename Traits::pointer, T*>, "Fancy pointers are not supported");
    static_assert(std::is_nothrow_destructible_v<T>);
    static_assert(std::is_copy_constructible_v<T> || std::is_nothrow_move_constructible_v<T>,
                  "T must be copy constructible or nothrow move constructible");

    // Временный буфер гарантирует откат при исключении конструктора элемента.
    struct Buffer {
        Alloc& allocator;
        T* data;
        std::size_t capacity;
        std::size_t prefix = 0;
        std::size_t tail_index = 0;
        bool tail_constructed = false;

        Buffer(Alloc& alloc, std::size_t count)
            : allocator(alloc), data(count == 0 ? nullptr : Traits::allocate(alloc, count)), capacity(count) {
        }
        Buffer(const Buffer&) = delete;
        Buffer& operator=(const Buffer&) = delete;
        ~Buffer() {
            if (data != nullptr) {
                while (prefix != 0) {
                    Traits::destroy(allocator, data + --prefix);
                }
                if (tail_constructed) {
                    Traits::destroy(allocator, data + tail_index);
                }
                Traits::deallocate(allocator, data, capacity);
            }
        }
    };

  public:
    using value_type = T;
    using allocator_type = Alloc;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using reference = T&;
    using const_reference = const T&;
    using iterator = VectorIterator<T>;
    using const_iterator = VectorIterator<const T>;

    ParticleVector() noexcept(std::is_nothrow_default_constructible_v<Alloc>) = default;
    explicit ParticleVector(const Alloc& allocator) noexcept(std::is_nothrow_copy_constructible_v<Alloc>)
        : allocator_(allocator) {}

    ParticleVector(const ParticleVector& other)
        requires std::is_copy_constructible_v<T>
        : ParticleVector(other, Traits::select_on_container_copy_construction(other.allocator_)) {}

    ParticleVector(const ParticleVector& other, const Alloc& allocator)
        requires std::is_copy_constructible_v<T>
        : allocator_(allocator) {
        if (other.size_ > max_size()) {
            throw std::length_error("ParticleVector size overflow");
        }
        Buffer buffer{allocator_, other.size_};
        for (; buffer.prefix < other.size_; ++buffer.prefix) {
            Traits::construct(allocator_, buffer.data + buffer.prefix, other.data_[buffer.prefix]);
        }
        adopt(buffer, other.size_);
    }

    ParticleVector(ParticleVector&& other) noexcept(std::is_nothrow_move_constructible_v<Alloc>)
        : allocator_(std::move(other.allocator_)) {
        steal(other);
    }

    ParticleVector& operator=(const ParticleVector& other)
        requires std::is_copy_constructible_v<T>
    {
        if (this != &other) {
            if constexpr (Traits::propagate_on_container_copy_assignment::value) {
                ParticleVector copy{other, other.allocator_};
                release_storage();
                allocator_ = other.allocator_;
                steal(copy);
            } else {
                ParticleVector copy{other, allocator_};
                release_storage();
                steal(copy);
            }
        }
        return *this;
    }

    ParticleVector&
    operator=(ParticleVector&& other) noexcept(Traits::propagate_on_container_move_assignment::value
                                                   ? std::is_nothrow_move_assignable_v<Alloc>
                                                   : Traits::is_always_equal::value) {
        if (this == &other) {
            return *this;
        }
        if constexpr (Traits::propagate_on_container_move_assignment::value) {
            release_storage();
            allocator_ = std::move(other.allocator_);
            steal(other);
        } else if (allocator_ == other.allocator_) {
            release_storage();
            steal(other);
        } else {
            ParticleVector copy{allocator_};
            copy.reserve(other.size_);
            for (auto& value : other) {
                copy.emplace_back(std::move_if_noexcept(value));
            }
            release_storage();
            steal(copy);
            other.clear();
        }
        return *this;
    }

    ~ParticleVector() { release_storage(); }

    [[nodiscard]] size_type size() const noexcept { return size_; }
    [[nodiscard]] size_type capacity() const noexcept { return capacity_; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
    [[nodiscard]] T* data() noexcept { return data_; }
    [[nodiscard]] const T* data() const noexcept { return data_; }
    [[nodiscard]] Alloc get_allocator() const { return allocator_; }
    [[nodiscard]] size_type max_size() const noexcept {
        return std::min(Traits::max_size(allocator_),
                        static_cast<size_type>(std::numeric_limits<difference_type>::max()) / sizeof(T));
    }

    reference operator[](size_type index) noexcept { return data_[index]; }
    const_reference operator[](size_type index) const noexcept { return data_[index]; }
    reference at(size_type index) {
        if (index >= size_) {
            throw std::out_of_range("ParticleVector index out of range");
        }
        return data_[index];
    }
    const_reference at(size_type index) const {
        if (index >= size_) {
            throw std::out_of_range("ParticleVector index out of range");
        }
        return data_[index];
    }
    reference front() { return at(0); }
    const_reference front() const { return at(0); }
    reference back() { return at(size_ == 0 ? 0 : size_ - 1); }
    const_reference back() const { return at(size_ == 0 ? 0 : size_ - 1); }

    iterator begin() noexcept { return iterator{data_}; }
    const_iterator begin() const noexcept { return const_iterator{data_}; }
    const_iterator cbegin() const noexcept { return begin(); }
    iterator end() noexcept { return iterator{size_ == 0 ? data_ : data_ + size_}; }
    const_iterator end() const noexcept { return const_iterator{size_ == 0 ? data_ : data_ + size_}; }
    const_iterator cend() const noexcept { return end(); }

    void reserve(size_type requested) {
        if (requested > max_size()) {
            throw std::length_error("ParticleVector capacity overflow");
        }
        if (requested <= capacity_) {
            return;
        }
        Buffer buffer{allocator_, requested};
        relocate(buffer);
        const auto old_size = size_;
        release_storage();
        adopt(buffer, old_size);
    }

    template <typename... Args> reference emplace_back(Args&&... args) {
        if (size_ < capacity_) {
            Traits::construct(allocator_, data_ + size_, std::forward<Args>(args)...);
            return data_[size_++];
        }
        if (size_ == max_size()) {
            throw std::length_error("ParticleVector size overflow");
        }
        const auto next = capacity_ == 0 ? 1 : capacity_ > max_size() / 2 ? max_size() : capacity_ * 2;
        Buffer buffer{allocator_, next};
        // Сначала создаём новый элемент: args могут ссылаться на старый буфер.
        Traits::construct(allocator_, buffer.data + size_, std::forward<Args>(args)...);
        buffer.tail_index = size_;
        buffer.tail_constructed = true;
        relocate(buffer);
        const auto new_size = size_ + 1;
        release_storage();
        adopt(buffer, new_size);
        return back();
    }

    void push_back(const T& value)
        requires std::is_copy_constructible_v<T>
    {
        emplace_back(value);
    }
    void push_back(T&& value) { emplace_back(std::move(value)); }
    void pop_back() {
        if (empty()) {
            throw std::out_of_range("ParticleVector is empty");
        }
        Traits::destroy(allocator_, data_ + --size_);
    }
    void clear() noexcept {
        while (size_ != 0) {
            Traits::destroy(allocator_, data_ + --size_);
        }
    }
    void resize(size_type count)
        requires std::default_initializable<T>
    {
        if (count < size_) {
            while (size_ > count) {
                pop_back();
            }
            return;
        }
        reserve(count);
        const auto old_size = size_;
        try {
            while (size_ < count) {
                emplace_back();
            }
        } catch (...) {
            while (size_ > old_size) {
                pop_back();
            }
            throw;
        }
    }

    void swap(ParticleVector& other) noexcept(Traits::propagate_on_container_swap::value
                                                  ? std::is_nothrow_swappable_v<Alloc>
                                                  : Traits::is_always_equal::value) {
        using std::swap;
        if constexpr (Traits::propagate_on_container_swap::value) {
            swap(allocator_, other.allocator_);
        } else if constexpr (!Traits::is_always_equal::value) {
            if (allocator_ != other.allocator_) {
                throw std::invalid_argument("Cannot swap ParticleVectors with unequal allocators");
            }
        }
        swap(data_, other.data_);
        swap(size_, other.size_);
        swap(capacity_, other.capacity_);
    }
    friend void swap(ParticleVector& a, ParticleVector& b) noexcept(noexcept(a.swap(b))) { a.swap(b); }

  private:
    void relocate(Buffer& buffer) {
        for (; buffer.prefix < size_; ++buffer.prefix) {
            Traits::construct(allocator_, buffer.data + buffer.prefix,
                              std::move_if_noexcept(data_[buffer.prefix]));
        }
    }
    void release_storage() noexcept {
        clear();
        if (data_ != nullptr) {
            Traits::deallocate(allocator_, data_, capacity_);
        }
        data_ = nullptr;
        capacity_ = 0;
    }
    void adopt(Buffer& buffer, size_type count) noexcept {
        data_ = std::exchange(buffer.data, nullptr);
        capacity_ = buffer.capacity;
        size_ = count;
    }
    void steal(ParticleVector& other) noexcept {
        data_ = std::exchange(other.data_, nullptr);
        size_ = std::exchange(other.size_, 0);
        capacity_ = std::exchange(other.capacity_, 0);
    }

    [[no_unique_address]] Alloc allocator_{};
    T* data_ = nullptr;
    size_type size_ = 0;
    size_type capacity_ = 0;
};

} // namespace particles
