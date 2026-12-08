// Отдельный процесс: перехват new не затрагивает GoogleTest.
#include <particles/pool_allocator.hpp>
#include <particles/arena_allocator.hpp>
#include <particles/particle_vector.hpp>
#include <particles/intrusive_list.hpp>
#include <array>
#include <particles/particle.hpp>
#include <cstdlib>
#include <cstdio>
#include <new>
#include <cstddef>
#include <limits>
#ifdef _MSC_VER
#include <malloc.h>
#endif

namespace {
bool measuring = false;
std::size_t allocations = 0;
struct ProbeBlock {
    particles::IntrusiveHook active;
    particles::IntrusiveHook available;
};
void free_aligned(void* p) noexcept {
#ifdef _MSC_VER
    _aligned_free(p);
#else
    std::free(p);
#endif
}
}
void* operator new(std::size_t bytes) {
    if (measuring) ++allocations;
    if (void* p = std::malloc(bytes == 0 ? 1 : bytes)) return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void* operator new(std::size_t bytes, std::align_val_t align) {
    if (measuring) ++allocations;
    const auto a = static_cast<std::size_t>(align);
    if (bytes > std::numeric_limits<std::size_t>::max() - (a - 1)) {
        throw std::bad_alloc{};
    }
    const auto size = bytes == 0 ? a : ((bytes + a - 1) / a) * a;
#ifdef _MSC_VER
    if (void* p = _aligned_malloc(size, a)) return p;
#else
    if (void* p = std::aligned_alloc(a, size)) return p;
#endif
    throw std::bad_alloc{};
}
void operator delete(void* p, std::align_val_t) noexcept { free_aligned(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { free_aligned(p); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }
void* operator new[](std::size_t n, std::align_val_t a) { return ::operator new(n, a); }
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
    measuring = false;
    std::printf("Pool setup: %zu; acquire/release allocations: %zu\n", setup, pool_allocations);
    std::printf("Arena setup: %zu; allocate/deallocate/reset allocations: %zu\n",
                arena_setup, arena_allocations);
    std::printf("Reserved vector setup: %zu; clear/push_back allocations: %zu\n",
                vector_setup, vector_allocations);
    std::printf("Intrusive lists insert/erase allocations: %zu\n", allocations);
    return setup > 0 && pool_allocations == 0 && pool.available() == 3
        && arena_setup > 0 && arena_allocations == 0
        && vector_setup > 0 && vector_allocations == 0 && values.size() == 64
        && allocations == 0 && active.empty() && available.empty() ? 0 : 1;
}
