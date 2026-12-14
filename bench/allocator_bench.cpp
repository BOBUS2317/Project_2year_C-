#include <particles/core/particle.hpp>
#include <particles/memory/arena_allocator.hpp>
#include <particles/memory/pool_stl_allocator.hpp>

#include <benchmark/benchmark.h>

#include <array>

namespace {
constexpr std::size_t kRequests = 1000;
using particles::Particle;

template <typename Allocator, typename Reset>
void batches(benchmark::State& state, Allocator& allocator, Reset reset) {
    using Traits = std::allocator_traits<Allocator>;
    const auto count = static_cast<std::size_t>(state.range(0));
    std::array<Particle*, kRequests> pointers{};
    const Particle value{{1, 2, 3}, {4, 5, 6}, 7, {0.1f, 0.2f, 0.3f, 1}};
    for ([[maybe_unused]] auto _ : state) {
        for (auto& pointer : pointers) {
            pointer = Traits::allocate(allocator, count);
            for (std::size_t i = 0; i < count; ++i) {
                Traits::construct(allocator, pointer + i, value);
            }
            benchmark::DoNotOptimize(pointer);
        }
        benchmark::ClobberMemory();
        for (auto* pointer : pointers) {
            std::destroy_n(pointer, count);
            Traits::deallocate(allocator, pointer, count);
        }
        if (!reset()) {
            state.SkipWithError("Arena still has outstanding allocations");
            break;
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(kRequests * count));
    state.counters["requests/batch"] = static_cast<double>(kRequests);
    state.counters["objects/batch"] = static_cast<double>(kRequests * count);
}

void BM_Allocate_Std(benchmark::State& state) {
    std::allocator<Particle> allocator;
    batches(state, allocator, [] { return true; });
}
void BM_Allocate_Pool(benchmark::State& state) {
    particles::PoolResource resource{kRequests, static_cast<std::size_t>(state.range(0)) * sizeof(Particle)};
    particles::PoolSTLAllocator<Particle> allocator{resource};
    batches(state, allocator, [] { return true; });
}
void BM_Allocate_Arena(benchmark::State& state) {
    particles::Arena arena{kRequests * (static_cast<std::size_t>(state.range(0)) * sizeof(Particle) + 63)};
    particles::ArenaAllocator<Particle> allocator{arena};
    batches(state, allocator, [&] { return arena.try_reset(); });
}
BENCHMARK(BM_Allocate_Std)->Arg(1)->Arg(16);
BENCHMARK(BM_Allocate_Pool)->Arg(1)->Arg(16);
BENCHMARK(BM_Allocate_Arena)->Arg(1)->Arg(16);
} // namespace
