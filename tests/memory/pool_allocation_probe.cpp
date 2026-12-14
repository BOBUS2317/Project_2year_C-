// Отдельный процесс: перехват new не затрагивает GoogleTest.
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <particles/containers/intrusive_list.hpp>
#include <particles/containers/particle_vector.hpp>
#include <particles/core/particle.hpp>
#include <particles/educational/smart_ptr.hpp>
#include <particles/engine.hpp>
#include <particles/image/image_processor.hpp>
#include <particles/image/particle_renderer.hpp>
#include <particles/memory/arena_allocator.hpp>
#include <particles/memory/pool_allocator.hpp>
#include <particles/memory/pool_stl_allocator.hpp>
#include <particles/simulation/effect_presets.hpp>
#include <particles/simulation/particle_block.hpp>
#include <particles/simulation/particle_pool.hpp>
#include <particles/simulation/particle_system.hpp>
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
    if (measuring && p != nullptr)
        deallocations = deallocations + 1;
#ifdef _WIN32
    _aligned_free(p);
#else
    std::free(p);
#endif
}
} // namespace
PARTICLES_PROBE_NOINLINE void* operator new(std::size_t bytes) {
    if (measuring)
        allocations = allocations + 1;
    if (std::exchange(fail_next_allocation, false))
        throw std::bad_alloc{};
    if (void* p = std::malloc(bytes == 0 ? 1 : bytes))
        return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept {
    if (measuring && p != nullptr)
        deallocations = deallocations + 1;
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    ::operator delete(p);
}
PARTICLES_PROBE_NOINLINE void* operator new(std::size_t bytes, std::align_val_t align) {
    if (measuring)
        allocations = allocations + 1;
    if (std::exchange(fail_next_allocation, false))
        throw std::bad_alloc{};
    const auto a = static_cast<std::size_t>(align);
    if (bytes > std::numeric_limits<std::size_t>::max() - (a - 1)) {
        throw std::bad_alloc{};
    }
    const auto size = bytes == 0 ? a : ((bytes + a - 1) / a) * a;
#ifdef _WIN32
    if (void* p = _aligned_malloc(size, a))
        return p;
#else
    if (void* p = std::aligned_alloc(a, size))
        return p;
#endif
    throw std::bad_alloc{};
}
void operator delete(void* p, std::align_val_t) noexcept {
    free_aligned(p);
}
void operator delete(void* p, std::size_t, std::align_val_t) noexcept {
    free_aligned(p);
}
PARTICLES_PROBE_NOINLINE void* operator new[](std::size_t n) {
    return ::operator new(n);
}
void operator delete[](void* p) noexcept {
    ::operator delete(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    ::operator delete(p);
}
PARTICLES_PROBE_NOINLINE void* operator new[](std::size_t n, std::align_val_t a) {
    return ::operator new(n, a);
}
void operator delete[](void* p, std::align_val_t a) noexcept {
    ::operator delete(p, a);
}
void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept {
    ::operator delete(p, a);
}
int main() {
    measuring = true;
    particles::PoolAllocator<particles::Particle> pool{3};
    const auto setup = allocations;
    allocations = 0;
    for (int i = 0; i < 10000; ++i) {
        auto a = pool.try_acquire();
        auto b = pool.try_acquire();
        auto c = pool.try_acquire();
        if (!a || !b || !c || pool.try_acquire())
            return 2;
        b.reset();
        auto d = pool.try_acquire();
        if (!d)
            return 3;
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
        if (!arena.try_reset())
            return 4;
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
        for (int i = 0; i < 64; ++i) {
            values.push_back(i);
        }
    }
    const auto vector_allocations = allocations;
    allocations = 0;
    std::array<ProbeBlock, 16> blocks{};
    particles::IntrusiveList<ProbeBlock, &ProbeBlock::active> active{blocks};
    particles::IntrusiveList<ProbeBlock, &ProbeBlock::available> available{blocks};
    for (int cycle = 0; cycle < 10000; ++cycle) {
        for (std::uint32_t i = 0; i < blocks.size(); ++i) {
            if (!active.try_push_back(i) || !available.try_push_front(i))
                return 5;
        }
        for (auto it = active.begin(); it != active.end();) {
            it = active.erase(it);
        }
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
        if (!locked || *locked != 17 || copy.use_count() != 3)
            return 6;
    }
    const auto shared_cycle_allocations = allocations;
    deallocations = 0;
    shared.reset();
    if (!observer.expired() || deallocations != 0)
        return 7;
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
    std::array<particles::ParticleBlock, 2> layouts{particles::make_particle_block(),
                                                    particles::make_particle_block(3)};
    const particles::Particle state{{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}, 7.0f, {0.1f, 0.2f, 0.3f, 1.0f}};
    for (int cycle = 0; cycle < 10000; ++cycle) {
        for (std::size_t lane = 0; lane < particles::kParticleLanes; ++lane) {
            particles::store_particle(layouts[0], lane, state);
            if (particles::load_particle(layouts[0], lane).lifetime != state.lifetime)
                return 8;
        }
        particles::set_alive_mask(layouts[0], 255);
        particles::set_alive_mask(layouts[1], 255);
        if (layouts[1].alive_mask != 7)
            return 9;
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
            if (!born)
                return 10;
            handle = *born;
        }
        for (std::size_t i = 0; i < handles.size(); i += 2) {
            if (!particle_pool.kill(handles[i]))
                return 11;
        }
        for (std::size_t i = 0; i < (handles.size() + 1) / 2; ++i) {
            if (!particle_pool.spawn_from_table(cursor))
                return 12;
        }
        if (particle_pool.spawn_from_table(cursor) || !particle_pool.validate_invariants())
            return 13;
        particle_pool.clear();
        if (!particle_pool.empty() || !particle_pool.validate_invariants())
            return 14;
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
            if (!smoke.spawn_from_table(smoke_cursor, particles::kSmokeInitialStates) ||
                !sparks.spawn_from_table(spark_cursor, particles::kSparksInitialStates))
                return 15;
        }
        const auto mist = cycle % 2 == 0 ? smoke.update_scalar(0.1f) : smoke.update(0.1f);
        const auto spark = cycle % 2 == 0 ? sparks.update_scalar(10.0f) : sparks.update(10.0f);
        if (mist.updated != 65 || mist.expired != 0 || mist.numerical_failures != 0 || spark.updated != 65 ||
            spark.expired != 65 || spark.numerical_failures != 0)
            return 16;
        smoke.clear();
        sparks.clear();
        if (!smoke.pool().validate_invariants() || !sparks.pool().validate_invariants())
            return 17;
    }
    const auto update_allocations = allocations;
    allocations = 0;
    particles::PoolResource stl_pool{1000, 16 * sizeof(int)};
    particles::PoolSTLAllocator<int> stl_allocator{stl_pool};
    const auto stl_pool_setup = allocations;
    allocations = 0;
    std::array<int*, 1000> arrays{};
    const auto array_batches = [&arrays](auto& array_allocator, auto reset) {
        for (int cycle = 0; cycle < 1000; ++cycle) {
            for (auto& pointer : arrays) {
                pointer = array_allocator.allocate(16);
                std::construct_at(pointer, cycle);
                std::construct_at(pointer + 15, cycle + 1);
            }
            for (auto* pointer : arrays) {
                if (pointer[15] != cycle + 1)
                    return false;
                std::destroy_at(pointer);
                std::destroy_at(pointer + 15);
                array_allocator.deallocate(pointer, 16);
            }
            if (!reset())
                return false;
        }
        return true;
    };
    if (!array_batches(stl_allocator, [] { return true; }))
        return 18;
    const auto stl_pool_allocations = allocations;
    allocations = 0;
    particles::Arena batch_arena{1000 * 16 * sizeof(int)};
    particles::ArenaAllocator<int> batch_allocator{batch_arena};
    const auto batch_arena_setup = allocations;
    allocations = 0;
    if (!array_batches(batch_allocator, [&] { return batch_arena.try_reset(); }))
        return 21;
    const auto batch_arena_allocations = allocations;
    allocations = 0;
    particles::PoolResource vector_pool{3, 4096};
    const auto pool_vector_setup = allocations;
    allocations = 0;
    for (int cycle = 0; cycle < 1000; ++cycle) {
        particles::ParticleVector<int, particles::PoolSTLAllocator<int>> data{
            particles::PoolSTLAllocator<int>{vector_pool}};
        for (int i = 0; i < 1000; ++i) {
            data.push_back(i);
        }
        if (data.size() != 1000 || data[999] != 999)
            return 19;
    }
    const auto pool_vector_allocations = allocations;
    allocations = 0;
    std::allocator<int> standard_allocator;
    for (std::size_t i = 0; i < arrays.size(); ++i) {
        arrays[i] = standard_allocator.allocate(16);
        std::construct_at(arrays[i], static_cast<int>(i));
    }
    int total = 0;
    for (auto* pointer : arrays) {
        total += *pointer;
        std::destroy_at(pointer);
        standard_allocator.deallocate(pointer, 16);
    }
    if (total != 499500)
        return 20;
    const auto standard_batch_allocations = allocations;
    allocations = 0;
    particles::ParticlePool visual_pool{65};
    for (int i = 0; i < 65; ++i) {
        if (!visual_pool.spawn_from_table(cursor))
            return 22;
    }
    particles::suik::Image canvas{32, 24};
    const auto render_setup = allocations;
    allocations = 0;
    for (int cycle = 0; cycle < 1000; ++cycle) {
        const auto stats = particles::render_particles(visual_pool, canvas);
        if (stats.submitted != 65 || stats.drawn != 65)
            return 22;
    }
    const auto render_allocations = allocations;
    particles::suik::Image source_image{3, 2, {1, 2, 3, 4}};
    particles::suik::Image target_image{1, 1, {9, 8, 7, 6}};
    fail_next_allocation = true;
    bool image_copy_failed = false;
    try {
        target_image = source_image;
    } catch (const std::bad_alloc&) {
        image_copy_failed = true;
    }
    if (!image_copy_failed || target_image.width() != 1 || target_image.height() != 1 ||
        target_image.at(0, 0) != particles::suik::Pixel{9, 8, 7, 6})
        return 23;
    allocations = 0;
    for (int cycle = 0; cycle < 1000; ++cycle) {
        particles::suik::adjust_brightness(canvas, 1);
        particles::suik::tint(canvas, {0.9, 0.8, 1});
        particles::suik::overlay(canvas, source_image, -1, 0, 0.5);
    }
    const auto image_operation_allocations = allocations;
    const auto original_pixel = source_image.at(0, 0);
    fail_next_allocation = true;
    bool self_overlay_failed = false;
    try {
        particles::suik::overlay(source_image, source_image, 1, 0);
    } catch (const std::bad_alloc&) {
        self_overlay_failed = true;
    }
    if (!self_overlay_failed || source_image.at(0, 0) != original_pixel ||
        source_image.at(1, 0) != original_pixel)
        return 24;
    fail_next_allocation = true;
    auto failed_engine = particles::Engine::create();
    if (failed_engine || failed_engine.error().code != particles::ErrorCode::out_of_memory)
        return 25;
    measuring = false;
    std::printf("Pool setup: %zu; acquire/release allocations: %zu\n", setup, pool_allocations);
    std::printf("Arena setup: %zu; allocate/deallocate/reset allocations: %zu\n", arena_setup,
                arena_allocations);
    std::printf("Reserved vector setup: %zu; clear/push_back allocations: %zu\n", vector_setup,
                vector_allocations);
    std::printf("Intrusive lists insert/erase allocations: %zu\n", list_allocations);
    std::printf("Educational make_shared allocations: %zu; copy/lock allocations: %zu\n", shared_setup,
                shared_cycle_allocations);
    std::printf("Control block frees after weak reset: %zu; failed-control cleanup calls: %d\n",
                control_frees, calls);
    std::printf("ParticleBlock size: %zu; align: %zu; data/mask allocations: %zu\n",
                sizeof(particles::ParticleBlock), alignof(particles::ParticleBlock), block_allocations);
    std::printf("ParticlePool setup: %zu; spawn/kill/clear allocations: %zu\n", particle_pool_setup,
                particle_pool_allocations);
    std::printf("Two effects setup: %zu; spawn/scalar-or-selected-update/clear allocations: %zu\n",
                update_setup, update_allocations);
    std::printf("STL pool setup: %zu; 1000 batches of 1000 arrays allocations: %zu\n", stl_pool_setup,
                stl_pool_allocations);
    std::printf("Batch arena setup: %zu; 1000 batches of 1000 arrays allocations: %zu\n", batch_arena_setup,
                batch_arena_allocations);
    std::printf("Pool vector setup: %zu; 1000 growing vectors allocations: %zu\n", pool_vector_setup,
                pool_vector_allocations);
    std::printf("std::allocator operator new calls for one batch of 1000 arrays: %zu\n",
                standard_batch_allocations);
    std::printf("Renderer setup: %zu; 1000 renders allocations: %zu; image copy rollback: %s\n", render_setup,
                render_allocations, image_copy_failed ? "yes" : "no");
    std::printf("1000 image pipelines allocations: %zu; self-overlay rollback: %s\n",
                image_operation_allocations, self_overlay_failed ? "yes" : "no");
    return setup > 0 && pool_allocations == 0 && pool.available() == 3 && arena_setup > 0 &&
                   arena_allocations == 0 && vector_setup > 0 && vector_allocations == 0 &&
                   values.size() == 64 && list_allocations == 0 && active.empty() && available.empty() &&
                   shared_setup == 1 && shared_cycle_allocations == 0 && control_frees == 1 &&
                   allocation_failed && calls == 1 && block_allocations == 0 && particle_pool_setup > 0 &&
                   particle_pool_allocations == 0 && update_setup > 0 && update_allocations == 0 &&
                   stl_pool_setup > 0 && stl_pool_allocations == 0 && stl_pool.available_blocks() == 1000 &&
                   batch_arena_setup > 0 && batch_arena_allocations == 0 && pool_vector_setup > 0 &&
                   pool_vector_allocations == 0 && vector_pool.available_blocks() == 3 &&
                   standard_batch_allocations == 1000 && render_setup > 0 && render_allocations == 0 &&
                   image_operation_allocations == 0
               ? 0
               : 1;
}
