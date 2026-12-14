#include <benchmark/benchmark.h>

#include <array>
#include <numeric>

// Заглушка: проверяет, что Google Benchmark собирается и запускается.
static void BM_Smoke_Accumulate(benchmark::State& state) {
    std::array<float, 1024> data{};
    data.fill(1.0f);
    for ([[maybe_unused]] auto _ : state) {
        float sum = std::accumulate(data.begin(), data.end(), 0.0f);
        benchmark::DoNotOptimize(sum); // не даёт компилятору выкинуть вычисление
    }
    state.SetItemsProcessed(state.iterations() * static_cast<long long>(data.size()));
}
BENCHMARK(BM_Smoke_Accumulate);

BENCHMARK_MAIN();
