#include <particles/image/image_processor.hpp>

#include <benchmark/benchmark.h>

#include <algorithm>
#include <cstdint>

namespace {
using namespace particles::suik;
enum class Operation { Brightness, Tint, Overlay };

void arguments(benchmark::internal::Benchmark* benchmark) {
    for (std::int64_t side : {1024, 2048}) {
        for (std::int64_t threads : {1, 2, 4, 8}) {
            benchmark->Args({side, threads});
        }
    }
    benchmark->ArgNames({"side", "workers"})->UseRealTime()->Unit(benchmark::kMillisecond);
}

void process(benchmark::State& state, Operation operation) {
    const auto side = static_cast<std::uint32_t>(state.range(0));
    ImageProcessor processor(static_cast<std::size_t>(state.range(1)));
    Image original(side, side);
    Image layer(side, side);
    std::uint32_t random = 0x12345678;
    for (std::size_t i = 0; i < original.pixels().size(); ++i) {
        random = random * 1664525u + 1013904223u;
        original.pixels()[i] = {static_cast<std::uint8_t>(20 + random % 201),
                                static_cast<std::uint8_t>(20 + (random >> 8) % 201),
                                static_cast<std::uint8_t>(20 + (random >> 16) % 201), 255};
        layer.pixels()[i] = {static_cast<std::uint8_t>(random >> 16), static_cast<std::uint8_t>(random >> 8),
                             static_cast<std::uint8_t>(random), static_cast<std::uint8_t>(random >> 24)};
    }
    Image destination(original);
    const auto apply = [&](Image& target, bool serial) {
        if (operation == Operation::Brightness) {
            if (serial) {
                adjust_brightness(target, 20);
            } else {
                processor.adjust_brightness(target, 20);
            }
        } else if (operation == Operation::Tint) {
            if (serial) {
                tint(target, {1.1, 0.8, 0.6});
            } else {
                processor.tint(target, {1.1, 0.8, 0.6});
            }
        } else {
            if (serial) {
                overlay(target, layer, 0, 0, 0.625);
            } else {
                processor.overlay(target, layer, 0, 0, 0.625);
            }
        }
    };
    Image expected(original);
    apply(expected, true);
    apply(destination, false); // Прогрев workers до измерения.
    for ([[maybe_unused]] auto _ : state) {
        state.PauseTiming();
        std::copy(original.pixels().begin(), original.pixels().end(), destination.pixels().begin());
        state.ResumeTiming();
        apply(destination, false);
        benchmark::ClobberMemory();
    }
    if (!std::equal(destination.pixels().begin(), destination.pixels().end(), expected.pixels().begin())) {
        state.SkipWithError("Parallel image result differs from serial reference");
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(side) * side);
}

void BM_ImageBrightness(benchmark::State& state) {
    process(state, Operation::Brightness);
}
void BM_ImageTint(benchmark::State& state) {
    process(state, Operation::Tint);
}
void BM_ImageOverlay(benchmark::State& state) {
    process(state, Operation::Overlay);
}
BENCHMARK(BM_ImageBrightness)->Apply(arguments);
BENCHMARK(BM_ImageTint)->Apply(arguments);
BENCHMARK(BM_ImageOverlay)->Apply(arguments);
} // namespace
