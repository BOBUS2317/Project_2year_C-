#pragma once

#include <atomic>
#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace particles::educational {

// Учебные single-object указатели. Без массивов и преобразований Base/Derived.
template <typename T, typename Deleter = std::default_delete<T>> class UniquePtr {
    static_assert(!std::is_array_v<T> && std::is_object_v<T>);
    static_assert(std::is_invocable_v<Deleter&, T*>);
    static_assert(std::is_nothrow_destructible_v<Deleter>);
    static_assert(std::is_nothrow_move_constructible_v<Deleter> &&
                  std::is_nothrow_move_assignable_v<Deleter> && std::is_nothrow_swappable_v<Deleter>);

  public:
    UniquePtr() noexcept(std::is_nothrow_default_constructible_v<Deleter>)
        requires std::default_initializable<Deleter>
    = default;
    explicit UniquePtr(T* pointer) noexcept
        requires std::is_nothrow_default_constructible_v<Deleter>
        : pointer_(pointer) {}
    UniquePtr(T* pointer, Deleter&& deleter) noexcept : deleter_(std::move(deleter)), pointer_(pointer) {}
    UniquePtr(T* pointer, const Deleter& deleter) noexcept
        requires std::is_nothrow_copy_constructible_v<Deleter>
        : deleter_(deleter), pointer_(pointer) {}

    UniquePtr(const UniquePtr&) = delete;
    UniquePtr& operator=(const UniquePtr&) = delete;
    UniquePtr(UniquePtr&& other) noexcept : deleter_(std::move(other.deleter_)), pointer_(other.release()) {}
    UniquePtr& operator=(UniquePtr&& other) noexcept {
        if (this != &other) {
            reset();
            deleter_ = std::move(other.deleter_);
            pointer_ = other.release();
        }
        return *this;
    }
    ~UniquePtr() { reset(); }

    [[nodiscard]] T* get() const noexcept { return pointer_; }
    T& operator*() const noexcept { return *pointer_; }
    T* operator->() const noexcept { return pointer_; }
    explicit operator bool() const noexcept { return pointer_ != nullptr; }
    Deleter& get_deleter() noexcept { return deleter_; }
    const Deleter& get_deleter() const noexcept { return deleter_; }
    [[nodiscard]] T* release() noexcept { return std::exchange(pointer_, nullptr); }
    void reset(T* next = nullptr) noexcept {
        if (next != pointer_) {
            if (auto* previous = std::exchange(pointer_, next)) {
                std::invoke(deleter_, previous);
            }
        }
    }
    void swap(UniquePtr& other) noexcept {
        using std::swap;
        swap(deleter_, other.deleter_);
        swap(pointer_, other.pointer_);
    }
    friend void swap(UniquePtr& a, UniquePtr& b) noexcept { a.swap(b); }

  private:
    [[no_unique_address]] Deleter deleter_{};
    T* pointer_ = nullptr;
};

template <typename T, typename... Args> [[nodiscard]] UniquePtr<T> make_unique(Args&&... args) {
    static_assert(std::is_nothrow_destructible_v<T>);
    return UniquePtr<T>{new T(std::forward<Args>(args)...)};
}

namespace detail {

struct ControlBlock {
    std::atomic<std::size_t> strong{1};
    // Одна неявная weak-ссылка удерживается всем множеством strong-владельцев.
    std::atomic<std::size_t> weak{1};
    virtual void destroy_object() noexcept = 0;
    virtual ~ControlBlock() = default;
};

inline void release_weak(ControlBlock* block) noexcept {
    if (block != nullptr && block->weak.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        delete block;
    }
}

inline void release_strong(ControlBlock* block) noexcept {
    if (block != nullptr && block->strong.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        block->destroy_object();
        release_weak(block);
    }
}

template <typename T, typename Deleter> struct PointerControl final : ControlBlock {
    T* pointer;
    [[no_unique_address]] Deleter deleter;

    template <typename D>
    PointerControl(T* value, D&& destroy) noexcept : pointer(value), deleter(std::forward<D>(destroy)) {}
    void destroy_object() noexcept override { std::invoke(deleter, pointer); }
};

template <typename T> struct InplaceControl final : ControlBlock {
    alignas(T) std::byte storage[sizeof(T)];

    template <typename... Args> explicit InplaceControl(Args&&... args) {
        std::construct_at(reinterpret_cast<T*>(storage), std::forward<Args>(args)...);
    }
    T* get() noexcept { return std::launder(reinterpret_cast<T*>(storage)); }
    void destroy_object() noexcept override { std::destroy_at(get()); }
};

struct AdoptStrong {};

} // namespace detail

template <typename T> class SharedPtr;
template <typename T> class WeakPtr;
template <typename T, typename... Args> SharedPtr<T> make_shared(Args&&... args);

template <typename T> class SharedPtr {
    static_assert(!std::is_array_v<T> && std::is_object_v<T>);
    friend class WeakPtr<T>;
    template <typename U, typename... Args> friend SharedPtr<U> make_shared(Args&&... args);

    SharedPtr(T* pointer, detail::ControlBlock* block, detail::AdoptStrong) noexcept
        : pointer_(pointer), block_(block) {}

  public:
    SharedPtr() noexcept = default;
    SharedPtr(std::nullptr_t) noexcept {}
    explicit SharedPtr(T* pointer) : SharedPtr(pointer, std::default_delete<T>{}) {}

    template <typename D>
        requires std::is_invocable_v<std::decay_t<D>&, T*> &&
                 std::is_nothrow_constructible_v<std::decay_t<D>, D&&> &&
                 std::is_nothrow_destructible_v<std::decay_t<D>>
    SharedPtr(T* pointer, D&& deleter) {
        try {
            block_ = new detail::PointerControl<T, std::decay_t<D>>(pointer, std::forward<D>(deleter));
            pointer_ = pointer;
        } catch (...) {
            // Если выделение control block не удалось, указатель уже принят
            // во владение и тоже должен быть освобождён.
            std::invoke(deleter, pointer);
            throw;
        }
    }

    SharedPtr(const SharedPtr& other) noexcept : pointer_(other.pointer_), block_(other.block_) {
        if (block_ != nullptr) {
            block_->strong.fetch_add(1, std::memory_order_relaxed);
        }
    }
    SharedPtr(SharedPtr&& other) noexcept
        : pointer_(std::exchange(other.pointer_, nullptr)), block_(std::exchange(other.block_, nullptr)) {}
    SharedPtr& operator=(const SharedPtr& other) noexcept {
        SharedPtr copy{other};
        swap(copy);
        return *this;
    }
    SharedPtr& operator=(SharedPtr&& other) noexcept {
        if (this != &other) {
            SharedPtr moved{std::move(other)};
            swap(moved);
        }
        return *this;
    }
    ~SharedPtr() { detail::release_strong(block_); }

    [[nodiscard]] T* get() const noexcept { return pointer_; }
    T& operator*() const noexcept { return *pointer_; }
    T* operator->() const noexcept { return pointer_; }
    explicit operator bool() const noexcept { return pointer_ != nullptr; }
    [[nodiscard]] std::size_t use_count() const noexcept {
        return block_ == nullptr ? 0 : block_->strong.load(std::memory_order_acquire);
    }
    void reset() noexcept { SharedPtr{}.swap(*this); }
    void reset(T* pointer) {
        SharedPtr replacement{pointer};
        swap(replacement);
    }
    void swap(SharedPtr& other) noexcept {
        using std::swap;
        swap(pointer_, other.pointer_);
        swap(block_, other.block_);
    }
    friend void swap(SharedPtr& a, SharedPtr& b) noexcept { a.swap(b); }

  private:
    T* pointer_ = nullptr;
    detail::ControlBlock* block_ = nullptr;
};

template <typename T> class WeakPtr {
  public:
    WeakPtr() noexcept = default;
    WeakPtr(const SharedPtr<T>& shared) noexcept : pointer_(shared.pointer_), block_(shared.block_) {
        if (block_ != nullptr) {
            block_->weak.fetch_add(1, std::memory_order_relaxed);
        }
    }
    WeakPtr(const WeakPtr& other) noexcept : pointer_(other.pointer_), block_(other.block_) {
        if (block_ != nullptr) {
            block_->weak.fetch_add(1, std::memory_order_relaxed);
        }
    }
    WeakPtr(WeakPtr&& other) noexcept
        : pointer_(std::exchange(other.pointer_, nullptr)), block_(std::exchange(other.block_, nullptr)) {}
    WeakPtr& operator=(const WeakPtr& other) noexcept {
        WeakPtr copy{other};
        swap(copy);
        return *this;
    }
    WeakPtr& operator=(WeakPtr&& other) noexcept {
        if (this != &other) {
            WeakPtr moved{std::move(other)};
            swap(moved);
        }
        return *this;
    }
    WeakPtr& operator=(const SharedPtr<T>& shared) noexcept {
        WeakPtr replacement{shared};
        swap(replacement);
        return *this;
    }
    ~WeakPtr() { detail::release_weak(block_); }

    [[nodiscard]] std::size_t use_count() const noexcept {
        return block_ == nullptr ? 0 : block_->strong.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool expired() const noexcept { return use_count() == 0; }
    [[nodiscard]] SharedPtr<T> lock() const noexcept {
        if (block_ != nullptr) {
            auto count = block_->strong.load(std::memory_order_relaxed);
            while (count != 0) {
                if (block_->strong.compare_exchange_weak(count, count + 1, std::memory_order_acquire,
                                                         std::memory_order_relaxed)) {
                    return SharedPtr<T>{pointer_, block_, detail::AdoptStrong{}};
                }
            }
        }
        return {};
    }
    void reset() noexcept { WeakPtr{}.swap(*this); }
    void swap(WeakPtr& other) noexcept {
        using std::swap;
        swap(pointer_, other.pointer_);
        swap(block_, other.block_);
    }
    friend void swap(WeakPtr& a, WeakPtr& b) noexcept { a.swap(b); }

  private:
    T* pointer_ = nullptr;
    detail::ControlBlock* block_ = nullptr;
};

template <typename T, typename... Args> [[nodiscard]] SharedPtr<T> make_shared(Args&&... args) {
    static_assert(std::is_nothrow_destructible_v<T>);
    auto* block = new detail::InplaceControl<T>(std::forward<Args>(args)...);
    return SharedPtr<T>{block->get(), block, detail::AdoptStrong{}};
}

} // namespace particles::educational
