#include <particles/containers/particle_vector.hpp>
#include <particles/core/particle.hpp>
#include <particles/memory/arena_allocator.hpp>
#include <particles/memory/pool_stl_allocator.hpp>

#include <benchmark/benchmark.h>

#include <vector>

namespace {
using particles::Particle;
enum class Memory { Std, Pool, Arena };
enum class Scenario { Grow, ReservedFill, Traverse };

Particle value_at(std::size_t index) {
    return {{static_cast<float>(index % 251), 2, 3}, {4, 5, 6}, 7, {0.1f, 0.2f, 0.3f, 1}};
}

template <template <typename, typename> class Vector, typename Allocator, typename Reset>
void fill(benchmark::State& state, const Allocator& allocator, Reset reset, bool reserve) {
    const auto count = static_cast<std::size_t>(state.range(0));
    std::size_t capacity = 0;
    for ([[maybe_unused]] auto _ : state) {
        {
            Vector<Particle, Allocator> values{allocator};
            if (reserve) {
                values.reserve(count);
            }
            for (std::size_t i = 0; i < count; ++i) {
                values.push_back(value_at(i));
            }
            capacity = values.capacity();
            auto* pointer = values.data();
            benchmark::DoNotOptimize(pointer);
            benchmark::ClobberMemory();
        } // Деструктор и возврат буфера входят в измерение для обоих контейнеров.
        if (!reset()) {
            state.SkipWithError("Arena reset before vector storage was returned");
            break;
        }
    }
    state.counters["final_capacity"] = static_cast<double>(capacity);
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(count));
}

template <template <typename, typename> class Vector, typename Allocator>
void traverse(benchmark::State& state, const Allocator& allocator) {
    const auto count = static_cast<std::size_t>(state.range(0));
    Vector<Particle, Allocator> values{allocator};
    values.reserve(count);
    double expected = 0;
    for (std::size_t i = 0; i < count; ++i) {
        values.push_back(value_at(i));
        expected += value_at(i).position.x;
    }
    for ([[maybe_unused]] auto _ : state) {
        // Заставляем каждую итерацию читать память заново, без изменения данных.
        benchmark::ClobberMemory();
        double sum = 0;
        for (const auto& particle : values) {
            sum += particle.position.x;
        }
        benchmark::DoNotOptimize(sum);
        if (sum != expected) {
            state.SkipWithError("Incorrect traversal checksum");
            break;
        }
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(count));
}

template <template <typename, typename> class Vector>
void run(benchmark::State& state, Memory memory, Scenario scenario) {
    const auto count = static_cast<std::size_t>(state.range(0));
    const auto execute = [&](const auto& allocator, auto reset) {
        if (scenario == Scenario::Traverse) {
            traverse<Vector>(state, allocator);
        } else {
            fill<Vector>(state, allocator, reset, scenario == Scenario::ReservedFill);
        }
    };
    if (memory == Memory::Std) {
        execute(std::allocator<Particle>{}, [] { return true; });
    } else if (memory == Memory::Pool) {
        // Два блока нужны для одновременного старого/нового буфера при росте.
        // 2*N элементов в блоке вмещают штатные политики роста обеих реализаций.
        particles::PoolResource pool{2, 2 * count * sizeof(Particle)};
        execute(particles::PoolSTLAllocator<Particle>{pool}, [] { return true; });
    } else {
        // Арена удерживает память прошлых буферов до уничтожения вектора/reset.
        particles::Arena arena{8 * count * sizeof(Particle) + 4096};
        execute(particles::ArenaAllocator<Particle>{arena}, [&] { return arena.try_reset(); });
    }
}

// Имена явно разделяют контейнер, аллокатор и сценарий; одинаковые N для пар.
#define PARTICLES_VECTOR_BENCH(Type, Name, Alloc, Operation)                                                 \
    void BM_##Name##_##Alloc##_##Operation(benchmark::State& state) {                                        \
        run<Type>(state, Memory::Alloc, Scenario::Operation);                                                \
    }                                                                                                        \
    BENCHMARK(BM_##Name##_##Alloc##_##Operation)->Arg(1000)->Arg(10000)

PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Std, Grow);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Std, Grow);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Pool, Grow);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Pool, Grow);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Arena, Grow);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Arena, Grow);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Std, ReservedFill);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Std, ReservedFill);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Pool, ReservedFill);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Pool, ReservedFill);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Arena, ReservedFill);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Arena, ReservedFill);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Std, Traverse);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Std, Traverse);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Pool, Traverse);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Pool, Traverse);
PARTICLES_VECTOR_BENCH(particles::ParticleVector, OwnVector, Arena, Traverse);
PARTICLES_VECTOR_BENCH(std::vector, StdVector, Arena, Traverse);
#undef PARTICLES_VECTOR_BENCH
} // namespace
