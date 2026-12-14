#pragma once

#include <particles/containers/particle_vector.hpp>
#include <particles/core/initial_state.hpp>
#include <particles/memory/pool_allocator.hpp>
#include <particles/simulation/particle_block.hpp>
#include <particles/simulation/particle_handle.hpp>

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>

namespace particles {

namespace detail {

inline std::atomic<std::uint64_t> next_particle_pool_id{1};
inline std::uint64_t allocate_particle_pool_id() {
    auto id = next_particle_pool_id.load(std::memory_order_relaxed);
    while (id != std::numeric_limits<std::uint64_t>::max()) {
        if (next_particle_pool_id.compare_exchange_weak(id, id + 1, std::memory_order_relaxed)) {
            return id;
        }
    }
    throw std::overflow_error("ParticlePool identity space exhausted");
}

} // namespace detail

class ParticlePool {
    friend class ParticleSystem;
    using Storage = PoolAllocator<ParticleBlock>;
    using Index = std::uint32_t;
    using ActiveList = IntrusiveList<ParticleBlock, &ParticleBlock::active_hook, Storage::View>;
    using AvailableList = IntrusiveList<ParticleBlock, &ParticleBlock::available_hook, Storage::View>;

    struct State {
        // Порядок важен: списки уничтожаются раньше leases и арены.
        Storage storage;
        ParticleVector<Storage::pointer> leases;
        ParticleVector<std::array<std::uint64_t, kParticleLanes>> generations;
        std::size_t capacity;
        std::size_t alive = 0;
        std::uint64_t id;
        ActiveList active;
        AvailableList available;

        static std::size_t checked_blocks(std::size_t capacity) {
            const auto count = particle_block_count(capacity);
            if (count > ActiveList::kEnd) {
                throw std::length_error("ParticlePool block index range exceeded");
            }
            return count;
        }

        State(std::size_t count, std::uint64_t identity)
            : storage(checked_blocks(count)), capacity(count), id(identity), active(storage.view()),
              available(storage.view()) {
            const auto blocks = storage.capacity();
            leases.reserve(blocks);
            generations.resize(blocks);
            for (std::size_t i = 0; i < blocks; ++i) {
                auto block = storage.try_acquire();
                if (!block) {
                    std::terminate();
                }
                const auto lanes =
                    i + 1 == blocks && count % kParticleLanes != 0 ? count % kParticleLanes : kParticleLanes;
                *block = make_particle_block(lanes);
                leases.emplace_back(std::move(block));
                require(available.try_push_back(static_cast<Index>(i)));
            }
        }

        static void require(bool success) noexcept {
            if (!success) {
                std::terminate();
            }
        }

        void sync_lists(Index index) noexcept {
            auto& block = *leases[index];
            const bool is_active = block.alive_mask != 0;
            if (is_active && !active.contains(index)) {
                require(active.try_push_back(index));
            }
            if (!is_active && active.contains(index)) {
                require(active.erase(index));
            }
            if (available.contains(index)) {
                require(available.erase(index));
            }
            if (free_lane_mask(block) != 0) {
                // Частичные блоки раньше пустых: сначала используем отверстия.
                require(is_active ? available.try_push_front(index) : available.try_push_back(index));
            }
        }

        std::size_t retain(Index index, LaneMask survivors) noexcept {
            auto& block = *leases[index];
            const auto removed = static_cast<LaneMask>(block.alive_mask & ~survivors);
            // Обычный шаг без смертей: подсчёт битов и синхронизация не нужны.
            if (removed == 0) {
                return 0;
            }
            const auto count = static_cast<std::size_t>(std::popcount(static_cast<unsigned>(removed)));
            set_alive_mask(block, static_cast<LaneMask>(block.alive_mask & survivors));
            for (std::size_t lane = 0; lane < kParticleLanes; ++lane) {
                if ((static_cast<unsigned>(removed) & (1u << lane)) != 0) {
                    block.lifetime[lane] = 0.0f;
                    block.color_a[lane] = 0.0f;
                }
            }
            alive -= count;
            sync_lists(index);
            return count;
        }
    };

  public:
    explicit ParticlePool(std::size_t capacity = 0)
        : state_(std::make_unique<State>(capacity, detail::allocate_particle_pool_id())) {}
    ParticlePool(const ParticlePool&) = delete;
    ParticlePool& operator=(const ParticlePool&) = delete;
    // Перемещается владелец State, а не связанные блоки/адреса списков.
    ParticlePool(ParticlePool&&) noexcept = default;
    ParticlePool& operator=(ParticlePool&&) noexcept = default;
    ~ParticlePool() = default;

    [[nodiscard]] std::size_t capacity() const noexcept { return state_ ? state_->capacity : 0; }
    [[nodiscard]] std::size_t size() const noexcept { return state_ ? state_->alive : 0; }
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }
    [[nodiscard]] std::size_t available() const noexcept { return capacity() - size(); }
    [[nodiscard]] std::size_t block_count() const noexcept { return state_ ? state_->leases.size() : 0; }
    [[nodiscard]] std::size_t active_block_count() const noexcept {
        return state_ ? state_->active.size() : 0;
    }
    [[nodiscard]] std::size_t available_block_count() const noexcept {
        return state_ ? state_->available.size() : 0;
    }

    [[nodiscard]] bool contains(ParticleHandle handle) const noexcept {
        if (!state_ || handle.pool_id != state_->id || handle.slot >= capacity()) {
            return false;
        }
        const auto block = handle.slot / kParticleLanes;
        const auto lane = handle.slot % kParticleLanes;
        return state_->generations[block][lane] == handle.generation &&
               lane_alive(*state_->leases[block], lane);
    }

    [[nodiscard]] std::optional<ParticleHandle> spawn(const Particle& particle) {
        const EmitterConfig config{particle.position, particle.velocity, particle.lifetime, particle.color,
                                   0.0f};
        if (!is_valid_config(config)) {
            throw std::invalid_argument("Invalid particle initial state");
        }
        if (!state_ || state_->available.empty()) {
            return std::nullopt;
        }
        const auto index = state_->available.front_index();
        auto& block = *state_->leases[index];
        const auto free = free_lane_mask(block);
        State::require(free != 0);
        const auto lane = static_cast<std::size_t>(std::countr_zero(static_cast<unsigned>(free)));
        auto& generation = state_->generations[index][lane];
        if (generation == std::numeric_limits<std::uint64_t>::max()) {
            throw std::overflow_error("Particle generation exhausted");
        }
        store_particle(block, lane, particle);
        ++generation;
        set_alive_mask(block, static_cast<LaneMask>(block.alive_mask | (1u << lane)));
        ++state_->alive;
        state_->sync_lists(index);
        return ParticleHandle{state_->id, static_cast<std::size_t>(index) * kParticleLanes + lane,
                              generation};
    }

    // Курсор принадлежит эмиттеру, не глобальному пулу. При заполнении не меняется.
    [[nodiscard]] std::optional<ParticleHandle>
    spawn_from_table(std::size_t& cursor, std::span<const Particle> table = kInitialStates) {
        if (table.empty()) {
            throw std::invalid_argument("Particle spawn table is empty");
        }
        const auto index = cursor % table.size();
        auto result = spawn(table[index]);
        if (result) {
            cursor = index + 1 == table.size() ? 0 : index + 1;
        }
        return result;
    }

    [[nodiscard]] std::optional<Particle> get(ParticleHandle handle) const {
        if (!contains(handle)) {
            return std::nullopt;
        }
        return load_particle(*state_->leases[handle.slot / kParticleLanes], handle.slot % kParticleLanes);
    }

    [[nodiscard]] bool kill(ParticleHandle handle) noexcept {
        if (!contains(handle)) {
            return false;
        }
        const auto index = static_cast<Index>(handle.slot / kParticleLanes);
        const auto bit = static_cast<unsigned>(1u << (handle.slot % kParticleLanes));
        state_->retain(index, static_cast<LaneMask>(~bit));
        return true;
    }

    // Массовое удаление после будущего шага симуляции. Не воскрешает мёртвые слоты.
    std::size_t retain_alive(std::size_t block, LaneMask survivors) {
        if (block >= block_count()) {
            throw std::out_of_range("ParticlePool block index out of range");
        }
        return state_->retain(static_cast<Index>(block), survivors);
    }
    void clear() noexcept {
        if (state_) {
            while (!state_->active.empty()) {
                state_->retain(state_->active.front_index(), 0);
            }
        }
    }

    // Наблюдающий доступ: маски и hooks меняются только методами пула.
    [[nodiscard]] const ParticleBlock& block(std::size_t index) const {
        if (index >= block_count()) {
            throw std::out_of_range("ParticlePool block index out of range");
        }
        return *state_->leases[index];
    }
    template <typename Function> void for_each_active_block(Function&& function) const {
        if (state_) {
            for (const auto& value : std::as_const(state_->active)) {
                function(value);
            }
        }
    }

    [[nodiscard]] bool validate_invariants() const noexcept {
        if (!state_) {
            return true;
        }
        if (!state_->active.validate() || !state_->available.validate()) {
            return false;
        }
        if (state_->leases.size() != particle_block_count(capacity()) ||
            state_->generations.size() != block_count() || state_->storage.size() != block_count()) {
            return false;
        }
        bool seen_empty = false;
        for (const auto& value : std::as_const(state_->available)) {
            if (value.alive_mask == 0) {
                seen_empty = true;
            } else if (seen_empty) {
                return false;
            }
        }
        std::size_t alive = 0;
        for (std::size_t i = 0; i < block_count(); ++i) {
            const auto& value = *state_->leases[i];
            const auto count = i + 1 == block_count() && capacity() % kParticleLanes != 0
                                   ? capacity() % kParticleLanes
                                   : kParticleLanes;
            const auto valid = static_cast<LaneMask>((1u << count) - 1u);
            if (value.valid_mask != valid || (value.alive_mask & ~valid) != 0 ||
                state_->active.contains(static_cast<Index>(i)) != (value.alive_mask != 0) ||
                state_->available.contains(static_cast<Index>(i)) != (free_lane_mask(value) != 0)) {
                return false;
            }
            for (std::size_t lane = 0; lane < kParticleLanes; ++lane) {
                if (lane_alive(value, lane) && state_->generations[i][lane] == 0) {
                    return false;
                }
            }
            alive += alive_lane_count(value);
        }
        return alive == size() && size() <= capacity();
    }

  private:
    std::unique_ptr<State> state_;
};

} // namespace particles
