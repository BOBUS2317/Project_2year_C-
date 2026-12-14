#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace particles {

struct IntrusiveHook;
template <typename T, IntrusiveHook T::* Member, typename Storage = std::span<T>> class IntrusiveList;

// Инициализировать содержащие hook объекты через {}. Сохраняет POD-свойства.
// Связи индексные; owner служит только для проверки принадлежности списку.
struct IntrusiveHook {
    template <typename T, IntrusiveHook T::* Member, typename Storage> friend class IntrusiveList;

  private:
    std::uint32_t previous_;
    std::uint32_t next_;
    const void* owner_;
};

// Невладеющий список поверх стабильного массива. Хранилище обязано пережить
// список; нельзя перемещать/перезаписывать связанные элементы или их hooks.
template <typename T, IntrusiveHook T::* Member, typename Storage> class IntrusiveList {
    static_assert(std::is_trivially_copyable_v<Storage> && std::default_initializable<Storage> &&
                      std::is_nothrow_move_constructible_v<Storage> &&
                      std::is_nothrow_move_assignable_v<Storage>,
                  "Storage must be a non-owning view");
    static_assert(requires(const Storage& storage, std::size_t index) {
        { storage.size() } noexcept -> std::convertible_to<std::size_t>;
        { storage[index] } noexcept -> std::same_as<T&>;
    });

  public:
    using value_type = T;
    using index_type = std::uint32_t;
    using size_type = std::size_t;
    static constexpr index_type kEnd = std::numeric_limits<index_type>::max();

    template <bool Constant> class BasicIterator {
        friend class IntrusiveList;
        template <bool Other> friend class BasicIterator;
        using List = std::conditional_t<Constant, const IntrusiveList, IntrusiveList>;
        List* list_ = nullptr;
        index_type index_ = kEnd;

        BasicIterator(List* list, index_type index) noexcept : list_(list), index_(index) {}

      public:
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using pointer = std::conditional_t<Constant, const T*, T*>;
        using reference = std::conditional_t<Constant, const T&, T&>;
        using iterator_category = std::bidirectional_iterator_tag;
        using iterator_concept = std::bidirectional_iterator_tag;

        BasicIterator() noexcept = default;
        [[nodiscard]] index_type index() const noexcept { return index_; }
        template <bool Other>
            requires(Constant && !Other)
        BasicIterator(BasicIterator<Other> other) noexcept : list_(other.list_), index_(other.index_) {}

        reference operator*() const noexcept { return list_->storage_[index_]; }
        pointer operator->() const noexcept { return std::addressof(**this); }
        BasicIterator& operator++() noexcept {
            index_ = list_->hook(index_).next_;
            return *this;
        }
        BasicIterator operator++(int) noexcept {
            auto old = *this;
            ++*this;
            return old;
        }
        BasicIterator& operator--() noexcept {
            index_ = index_ == kEnd ? list_->tail_ : list_->hook(index_).previous_;
            return *this;
        }
        BasicIterator operator--(int) noexcept {
            auto old = *this;
            --*this;
            return old;
        }
        template <bool Other> bool operator==(BasicIterator<Other> other) const noexcept {
            return list_ == other.list_ && index_ == other.index_;
        }
    };

    using iterator = BasicIterator<false>;
    using const_iterator = BasicIterator<true>;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    explicit IntrusiveList(Storage storage) : storage_(std::move(storage)) {
        if (storage_.size() > kEnd) {
            throw std::length_error("IntrusiveList index range exceeded");
        }
    }

    IntrusiveList(const IntrusiveList&) = delete;
    IntrusiveList& operator=(const IntrusiveList&) = delete;
    // O(n): адрес owner в hooks обновляется; сами элементы остаются на месте.
    IntrusiveList(IntrusiveList&& other) noexcept { take(other); }
    IntrusiveList& operator=(IntrusiveList&& other) noexcept {
        if (this != &other) {
            clear();
            take(other);
        }
        return *this;
    }
    ~IntrusiveList() { clear(); }

    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
    [[nodiscard]] size_type size() const noexcept { return size_; }
    [[nodiscard]] bool contains(index_type index) const noexcept {
        return index < storage_.size() && hook(index).owner_ == this;
    }
    [[nodiscard]] index_type front_index() const noexcept { return head_; }
    [[nodiscard]] index_type back_index() const noexcept { return tail_; }

    // Диагностическая проверка без аллокаций; O(storage.size()).
    [[nodiscard]] bool validate() const noexcept {
        if (size_ > storage_.size()) {
            return false;
        }
        auto previous = kEnd;
        auto index = head_;
        size_type visited = 0;
        while (index != kEnd) {
            if (index >= storage_.size() || visited >= size_) {
                return false;
            }
            const auto& current = hook(index);
            if (current.owner_ != this || current.previous_ != previous) {
                return false;
            }
            previous = index;
            index = current.next_;
            ++visited;
        }
        if (visited != size_ || previous != tail_) {
            return false;
        }
        size_type owned = 0;
        for (size_type i = 0; i < storage_.size(); ++i) {
            owned += (storage_[i].*Member).owner_ == this ? 1u : 0u;
        }
        return owned == size_;
    }

    [[nodiscard]] bool try_push_front(index_type index) noexcept { return link(index, kEnd, head_); }
    [[nodiscard]] bool try_push_back(index_type index) noexcept { return link(index, tail_, kEnd); }
    [[nodiscard]] bool erase(index_type index) noexcept {
        if (!contains(index)) {
            return false;
        }
        auto& current = hook(index);
        if (current.previous_ == kEnd) {
            head_ = current.next_;
        } else {
            hook(current.previous_).next_ = current.next_;
        }
        if (current.next_ == kEnd) {
            tail_ = current.previous_;
        } else {
            hook(current.next_).previous_ = current.previous_;
        }
        current = IntrusiveHook{};
        --size_;
        return true;
    }
    // Возвращает следующий элемент — удаление в цикле не теряет продолжение.
    iterator erase(const_iterator position) {
        if (position.list_ != this || !contains(position.index_)) {
            throw std::out_of_range("Invalid IntrusiveList erase iterator");
        }
        const auto next = hook(position.index_).next_;
        static_cast<void>(erase(position.index_));
        return iterator{this, next};
    }
    void clear() noexcept {
        while (head_ != kEnd) {
            static_cast<void>(erase(head_));
        }
    }

    iterator begin() noexcept { return iterator{this, head_}; }
    iterator end() noexcept { return iterator{this, kEnd}; }
    const_iterator begin() const noexcept { return const_iterator{this, head_}; }
    const_iterator end() const noexcept { return const_iterator{this, kEnd}; }
    const_iterator cbegin() const noexcept { return begin(); }
    const_iterator cend() const noexcept { return end(); }
    reverse_iterator rbegin() noexcept { return reverse_iterator{end()}; }
    reverse_iterator rend() noexcept { return reverse_iterator{begin()}; }
    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator{end()}; }
    const_reverse_iterator rend() const noexcept { return const_reverse_iterator{begin()}; }

  private:
    IntrusiveHook& hook(index_type index) noexcept { return storage_[index].*Member; }
    const IntrusiveHook& hook(index_type index) const noexcept { return storage_[index].*Member; }

    bool link(index_type index, index_type previous, index_type next) noexcept {
        if (index >= storage_.size() || hook(index).owner_ != nullptr) {
            return false;
        }
        auto& current = hook(index);
        current.previous_ = previous;
        current.next_ = next;
        current.owner_ = this;
        if (previous == kEnd) {
            head_ = index;
        } else {
            hook(previous).next_ = index;
        }
        if (next == kEnd) {
            tail_ = index;
        } else {
            hook(next).previous_ = index;
        }
        ++size_;
        return true;
    }
    void take(IntrusiveList& other) noexcept {
        storage_ = std::exchange(other.storage_, {});
        head_ = std::exchange(other.head_, kEnd);
        tail_ = std::exchange(other.tail_, kEnd);
        size_ = std::exchange(other.size_, 0);
        for (auto index = head_; index != kEnd; index = hook(index).next_) {
            hook(index).owner_ = this;
        }
    }

    Storage storage_;
    index_type head_ = kEnd;
    index_type tail_ = kEnd;
    size_type size_ = 0;
};

} // namespace particles
