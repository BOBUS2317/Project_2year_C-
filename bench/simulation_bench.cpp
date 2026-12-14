#include <particles/simulation/effect_presets.hpp>
#include <particles/simulation/particle_system.hpp>

#include <benchmark/benchmark.h>

#include <stdexcept>

namespace {

void simulation(benchmark::State& state, particles::UpdateBackend backend, bool sparks) {
    if (backend == particles::UpdateBackend::avx2 && !particles::avx2_available()) {
        state.SkipWithMessage("AVX2 unavailable in this build/CPU/OS");
        return;
    }
    const auto count = static_cast<std::size_t>(state.range(0));
    const auto& config = sparks ? particles::kSparksPreset.update : particles::kSmokePreset.update;
    const auto& table = sparks ? particles::kSparksInitialStates : particles::kSmokeInitialStates;
    particles::ParticleSystem system{count, config, backend};
    const auto refill = [&] {
        system.clear();
        std::size_t cursor = 0;
        for (std::size_t i = 0; i < count; ++i) {
            if (!system.spawn_from_table(cursor, table)) {
                throw std::runtime_error("Benchmark refill failed");
            }
        }
    };
    refill();
    unsigned frames = 0;
    for ([[maybe_unused]] auto _ : state) {
        // Равные задачи для обоих ядер; перезапуск вне измерения до смерти искр.
        if (frames == 100) {
            state.PauseTiming();
            refill();
            state.ResumeTiming();
            frames = 0;
        }
        auto stats = system.update(1.0f / 120.0f);
        if (stats.updated != count || stats.expired != 0 || stats.numerical_failures != 0) {
            state.SkipWithError("Unexpected particle loss during update benchmark");
            break;
        }
        benchmark::DoNotOptimize(stats);
        benchmark::ClobberMemory();
        ++frames;
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(count));
}

void BM_Smoke_Scalar(benchmark::State& state) {
    simulation(state, particles::UpdateBackend::scalar, false);
}
void BM_Smoke_AVX2(benchmark::State& state) {
    simulation(state, particles::UpdateBackend::avx2, false);
}
void BM_Sparks_Scalar(benchmark::State& state) {
    simulation(state, particles::UpdateBackend::scalar, true);
}
void BM_Sparks_AVX2(benchmark::State& state) {
    simulation(state, particles::UpdateBackend::avx2, true);
}
BENCHMARK(BM_Smoke_Scalar)->Arg(10000)->Arg(10003)->Arg(100000);
BENCHMARK(BM_Smoke_AVX2)->Arg(10000)->Arg(10003)->Arg(100000);
BENCHMARK(BM_Sparks_Scalar)->Arg(10000)->Arg(10003)->Arg(100000);
BENCHMARK(BM_Sparks_AVX2)->Arg(10000)->Arg(10003)->Arg(100000);
} // namespace
