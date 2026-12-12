// Отдельный процесс: перехват new не затрагивает GoogleTest.
#include <particles/pool_allocator.hpp>
#include <particles/arena_allocator.hpp>
#include <particles/particle_vector.hpp>
#include <particles/intrusive_list.hpp>
#include <particles/educational/smart_ptr.hpp>
#include <particles/particle_block.hpp>
#include <particles/particle_pool.hpp>
#include <particles/particle_system.hpp>
#include <particles/effect_presets.hpp>
#include <array>
#include <particles/particle.hpp>
#include <cstdlib>
#include <cstdio>
#include <new>
#include <cstddef>
#include <limits>
#ifdef _WIN32
#include <malloc.h>
#endif

// Не даём оптимизатору сворачивать перехват в malloc/free в вызывающем коде:
// это сохраняет границу измерения и исключает ложный mismatched-new-delete.
#ifdef _MSC_VER
#define PARTICLES_PROBE_NOINLINE __declspec(noinline)
#else
#define PARTICLES_PROBE_NOINLINE __attribute__((noinline))
#endif

namespace {
bool measuring = false;
// Измерительные чтения/сбросы должны оставаться наблюдаемыми и при -O3.
volatile std::size_t allocations = 0;
volatile std::size_t deallocations = 0;
bool fail_next_allocation = false;
struct ProbeBlock {
    particles::IntrusiveHook active;
    particles::IntrusiveHook available;
};
void free_aligned(void* p) noexcept {
    if (measuring && p != nullptr) deallocations = deallocations + 1;
#ifdef _WIN32
    _aligned_free(p);
#else
    std::free(p);
#endif
}
}
PARTICLES_PROBE_NOINLINE void* operator new(std::size_t bytes) {
    if (measuring) allocations = allocations + 1;
    if (std::exchange(fail_next_allocation, false)) throw std::bad_alloc{};
    if (void* p = std::malloc(bytes == 0 ? 1 : bytes)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept {
    if (measuring && p != nullptr) deallocations = deallocations + 1;
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
PARTICLES_PROBE_NOINLINE void* operator new(std::size_t bytes, std::align_val_t align) {
    if (measuring) allocations = allocations + 1;
    if (std::exchange(fail_next_allocation, false)) throw std::bad_alloc{};
    const auto a = static_cast<std::size_t>(align);
    if (bytes > std::numeric_limits<std::size_t>::max() - (a - 1)) {
        throw std::bad_alloc{};
    }
    const auto size = bytes == 0 ? a : ((bytes + a - 1) / a) * a;
#ifdef _WIN32
    if (void* p = _aligned_malloc(size, a)) return p;
#else
    if (void* p = std::aligned_alloc(a, size)) return p;
#endif
    throw std::bad_alloc{};
}
void operator delete(void* p, std::align_val_t) noexcept { free_aligned(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { free_aligned(p); }
PARTICLES_PROBE_NOINLINE void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
PARTICLES_PROBE_NOINLINE void* operator new[](std::size_t n, std::align_val_t a) { return ::operator new(n, a); }
void operator delete[](void* p, std::align_val_t a) noexcept { ::operator delete(p, a); }
void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept { ::operator delete(p, a); }
int main() {
    measuring = true;
    particles::PoolAllocator<particles::Particle> pool{3};
    const auto setup = allocations;
    allocations = 0;
    for (int i = 0; i < 10000; ++i) {
        auto a = pool.try_acquire();
        auto b = pool.try_acquire();
        auto c = pool.try_acquire();
        if (!a || !b || !c || pool.try_acquire()) return 2;
        b.reset();
        auto d = pool.try_acquire();
        if (!d) return 3;
    }
    const auto pool_allocations = allocations;
    allocations = 0;
    particles::Arena arena{256};
    particles::ArenaAllocator<int> allocator{arena};
    const auto arena_setup = allocations;
    allocations = 0;
    for (int i = 0; i < 10000; ++i) {
        auto* data = allocator.allocate(3);
        for (std::size_t j = 0; j < 3; ++j) {
            std::construct_at(data + j, i);
        }
        std::destroy_n(data, 3);
        allocator.deallocate(data, 3);
        if (!arena.try_reset()) return 4;
    }
    const auto arena_allocations = allocations;
    allocations = 0;
    particles::Arena vector_arena{8192};
    particles::ParticleVector<int, particles::ArenaAllocator<int>> values{
        particles::ArenaAllocator<int>{vector_arena}};
    values.reserve(64);
    const auto vector_setup = allocations;
    allocations = 0;
    for (int cycle = 0; cycle < 10000; ++cycle) {
        values.clear();
        for (int i = 0; i < 64; ++i) { values.push_back(i); }
    }
    const auto vector_allocations = allocations;
    allocations = 0;
    std::array<ProbeBlock, 16> blocks{};
    particles::IntrusiveList<ProbeBlock, &ProbeBlock::active> active{blocks};
    particles::IntrusiveList<ProbeBlock, &ProbeBlock::available> available{blocks};
    for (int cycle = 0; cycle < 10000; ++cycle) {
        for (std::uint32_t i = 0; i < blocks.size(); ++i) {
            if (!active.try_push_back(i) || !available.try_push_front(i)) return 5;
        }
        for (auto it = active.begin(); it != active.end();) { it = active.erase(it); }
        available.clear();
    }
    const auto list_allocations = allocations;
    allocations = 0;
    namespace edu = particles::educational;
    auto shared = edu::make_shared<int>(17);
    const auto shared_setup = allocations;
    allocations = 0;
    edu::WeakPtr<int> observer{shared};
    for (int cycle = 0; cycle < 10000; ++cycle) {
        auto copy = shared;
        auto locked = observer.lock();
        if (!locked || *locked != 17 || copy.use_count() != 3) return 6;
    }
    const auto shared_cycle_allocations = allocations;
    deallocations = 0;
    shared.reset();
    if (!observer.expired() || deallocations != 0) return 7;
    observer.reset();
    const auto control_frees = deallocations;
    int calls = 0;
    auto* raw = new int{7};
    fail_next_allocation = true;
    bool allocation_failed = false;
    try {
        edu::SharedPtr<int> failed{raw, [&calls](int* pointer) noexcept {
            ++calls;
            delete pointer;
        }};
    } catch (const std::bad_alloc&) {
        allocation_failed = true;
    }
    allocations = 0;
    std::array<particles::ParticleBlock, 2> layouts{
        particles::make_particle_block(), particles::make_particle_block(3)};
    const particles::Particle state{{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f},
                                    7.0f, {0.1f, 0.2f, 0.3f, 1.0f}};
    for (int cycle = 0; cycle < 10000; ++cycle) {
        for (std::size_t lane = 0; lane < particles::kParticleLanes; ++lane) {
            particles::store_particle(layouts[0], lane, state);
            if (particles::load_particle(layouts[0], lane).lifetime != state.lifetime) return 8;
        }
        particles::set_alive_mask(layouts[0], 255);
        particles::set_alive_mask(layouts[1], 255);
        if (layouts[1].alive_mask != 7) return 9;
        particles::set_alive_mask(layouts[0], 0);
        particles::set_alive_mask(layouts[1], 0);
    }
    const auto block_allocations = allocations;
    allocations = 0;
    particles::ParticlePool particle_pool{65};
    const auto particle_pool_setup = allocations;
    allocations = 0;
    std::array<particles::ParticleHandle, 65> handles{};
    std::size_t cursor = 0;
    for (int cycle = 0; cycle < 10000; ++cycle) {
        for (auto& handle : handles) {
            const auto born = particle_pool.spawn_from_table(cursor);
            if (!born) return 10;
            handle = *born;
        }
        for (std::size_t i = 0; i < handles.size(); i += 2) {
            if (!particle_pool.kill(handles[i])) return 11;
        }
        for (std::size_t i = 0; i < (handles.size() + 1) / 2; ++i) {
            if (!particle_pool.spawn_from_table(cursor)) return 12;
        }
        if (particle_pool.spawn_from_table(cursor) || !particle_pool.validate_invariants()) return 13;
        particle_pool.clear();
        if (!particle_pool.empty() || !particle_pool.validate_invariants()) return 14;
    }
    const auto particle_pool_allocations = allocations;
    allocations = 0;
    particles::ParticleSystem smoke{65, particles::kSmokePreset.update};
    particles::ParticleSystem sparks{65, particles::kSparksPreset.update};
    const auto update_setup = allocations;
    allocations = 0;
    std::size_t smoke_cursor = 0;
    std::size_t spark_cursor = 0;
    for (int cycle = 0; cycle < 10000; ++cycle) {
        for (int i = 0; i < 65; ++i) {
            if (!smoke.spawn_from_table(smoke_cursor, particles::kSmokeInitialStates)
                || !sparks.spawn_from_table(spark_cursor, particles::kSparksInitialStates)) return 15;
        }
        const auto mist = cycle % 2 == 0 ? smoke.update_scalar(0.1f) : smoke.update(0.1f);
        const auto spark = cycle % 2 == 0 ? sparks.update_scalar(10.0f) : sparks.update(10.0f);
        if (mist.updated != 65 || mist.expired != 0 || mist.numerical_failures != 0
            || spark.updated != 65 || spark.expired != 65 || spark.numerical_failures != 0) return 16;
        smoke.clear();
        sparks.clear();
        if (!smoke.pool().validate_invariants() || !sparks.pool().validate_invariants()) return 17;
    }
    const auto update_allocations = allocations;
    measuring = false;
    std::printf("Pool setup: %zu; acquire/release allocations: %zu\n", setup, pool_allocations);
    std::printf("Arena setup: %zu; allocate/deallocate/reset allocations: %zu\n",
                arena_setup, arena_allocations);
    std::printf("Reserved vector setup: %zu; clear/push_back allocations: %zu\n",
                vector_setup, vector_allocations);
    std::printf("Intrusive lists insert/erase allocations: %zu\n", list_allocations);
    std::printf("Educational make_shared allocations: %zu; copy/lock allocations: %zu\n",
                shared_setup, shared_cycle_allocations);
    std::printf("Control block frees after weak reset: %zu; failed-control cleanup calls: %d\n",
                control_frees, calls);
    std::printf("ParticleBlock size: %zu; align: %zu; data/mask allocations: %zu\n",
                sizeof(particles::ParticleBlock), alignof(particles::ParticleBlock), block_allocations);
    std::printf("ParticlePool setup: %zu; spawn/kill/clear allocations: %zu\n",
                particle_pool_setup, particle_pool_allocations);
    std::printf("Two effects setup: %zu; spawn/scalar-or-selected-update/clear allocations: %zu\n",
                update_setup, update_allocations);
    return setup > 0 && pool_allocations == 0 && pool.available() == 3
        && arena_setup > 0 && arena_allocations == 0
        && vector_setup > 0 && vector_allocations == 0 && values.size() == 64
        && list_allocations == 0 && active.empty() && available.empty()
        && shared_setup == 1 && shared_cycle_allocations == 0
        && control_frees == 1 && allocation_failed && calls == 1
        && block_allocations == 0 && particle_pool_setup > 0 && particle_pool_allocations == 0
        && update_setup > 0 && update_allocations == 0 ? 0 : 1;
}
