#include <particles/engine.hpp>
#include <particles/image/particle_renderer.hpp>
#include <particles/simulation/effect_presets.hpp>

#include <charconv>
#include <cmath>
#include <format>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
using namespace particles;
template <class T> T checked(Result<T> value) {
    if (!value) {
        throw std::runtime_error(value.error().message);
    }
    return std::move(*value);
}
struct Options {
    std::filesystem::path output;
    std::uint32_t frames = 60, width = 480, height = 320, fps = 30, capacity = 10000;
    std::string_view effect = "both";
    UpdateBackend backend = UpdateBackend::automatic;
};
void usage() {
    std::cout << "Usage: particles_render --output DIRECTORY [--effect smoke|sparks|both]\n"
                 "  [--frames 60] [--width 480] [--height 320] [--fps 30]\n"
                 "  [--particles 10000] [--backend auto|scalar|avx2]\n"
                 "Exports 24-bit BMP frames. Existing frame files are rejected.\n";
}
std::uint32_t number(std::string_view text) {
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw std::invalid_argument("Expected a positive integer option");
    }
    return value;
}
Options parse(int argc, char** argv) {
    Options result;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (i + 1 == argc) {
            throw std::invalid_argument("Missing option value");
        }
        const std::string_view value = argv[++i];
        if (option == "--output") {
            result.output = argv[i];
        } else if (option == "--frames") {
            result.frames = number(value);
        } else if (option == "--width") {
            result.width = number(value);
        } else if (option == "--height") {
            result.height = number(value);
        } else if (option == "--fps") {
            result.fps = number(value);
        } else if (option == "--particles") {
            result.capacity = number(value);
        } else if (option == "--effect") {
            result.effect = value;
        } else if (option == "--backend") {
            if (value == "auto") {
                result.backend = UpdateBackend::automatic;
            } else if (value == "scalar") {
                result.backend = UpdateBackend::scalar;
            } else if (value == "avx2") {
                result.backend = UpdateBackend::avx2;
            } else {
                throw std::invalid_argument("Unknown update backend");
            }
        } else {
            throw std::invalid_argument("Unknown render option");
        }
    }
    if (result.output.empty() || result.frames == 0 || result.frames > 300 || result.width < 16 ||
        result.width > 2048 || result.height < 16 || result.height > 2048 || result.fps == 0 ||
        result.fps > 240 || result.capacity == 0 || result.capacity > 100000 ||
        (result.effect != "both" && result.effect != "smoke" && result.effect != "sparks")) {
        throw std::invalid_argument("Output directory or render options are outside supported limits");
    }
    const std::uint64_t stride = (static_cast<std::uint64_t>(result.width) * 3u + 3u) & ~std::uint64_t{3};
    const auto effects = result.effect == "both" ? 2u : 1u;
    if ((54 + stride * result.height) * result.frames * effects > 256u * 1024u * 1024u) {
        throw std::invalid_argument("Sequence exceeds 256 MiB; reduce frame count or resolution");
    }
    return result;
}

struct PreviewEffect {
    std::string_view name;
    Engine system;
    std::span<const Particle> table;
    RenderConfig view;
    double rate, carry = 0;
    std::size_t cursor = 0;
    PreviewEffect(std::string_view label, const EffectPreset& preset, std::span<const Particle> states,
                  RenderConfig config, const Options& options)
        : name(label), system(checked(Engine::create({options.capacity, preset.update, options.backend}))),
          table(states), view(config), rate(static_cast<double>(options.capacity) / preset.emitter.lifetime) {
    }
    void advance(float dt) {
        static_cast<void>(checked(system.update(dt)));
        carry += rate * dt;
        const auto count = static_cast<std::size_t>(std::floor(carry));
        carry -= static_cast<double>(count);
        for (std::size_t i = 0; i < count; ++i) {
            if (!checked(system.spawn_from_table(cursor, table))) {
                break;
            }
        }
    }
};

std::filesystem::path frame_path(const Options& options, std::string_view effect, std::uint32_t frame) {
    return options.output / std::format("{}_{:04}.bmp", effect, frame);
}
void export_frames(const Options& options) {
    std::vector<PreviewEffect> effects;
    effects.reserve(2);
    if (options.effect == "both" || options.effect == "smoke") {
        effects.emplace_back("smoke", kSmokePreset, kSmokeInitialStates,
                             RenderConfig{-2.5, 2.5, -0.5, 4.5, 4, 0.12, BlendMode::alpha, {8, 12, 22, 255}},
                             options);
    }
    if (options.effect == "both" || options.effect == "sparks") {
        effects.emplace_back("sparks", kSparksPreset, kSparksInitialStates,
                             RenderConfig{-5, 5, -10, 4, 1.8, 0.4, BlendMode::additive, {8, 12, 22, 255}},
                             options);
    }
    for (const auto& effect : effects) {
        for (std::uint32_t frame = 0; frame < options.frames; ++frame) {
            if (std::filesystem::exists(frame_path(options, effect.name, frame))) {
                throw std::runtime_error("Output frames already exist; choose another directory");
            }
        }
    }
    std::filesystem::create_directories(options.output);
    suik::Image image{options.width, options.height};
    const float dt = 1.0f / static_cast<float>(options.fps);
    for (auto& effect : effects) {
        // Прогрев создаёт распределение возрастов, а не один одновременный взрыв.
        const auto steps =
            static_cast<std::size_t>(std::ceil(static_cast<double>(effect.table[0].lifetime) * options.fps));
        for (std::size_t i = 0; i < steps; ++i) {
            effect.advance(dt);
        }
    }
    for (std::uint32_t frame = 0; frame < options.frames; ++frame) {
        for (auto& effect : effects) {
            effect.advance(dt);
            static_cast<void>(checked(effect.system.render(image, effect.view)));
            suik::save_bmp(image, frame_path(options, effect.name, frame));
        }
    }
    std::cout << std::format("Wrote {} BMP frames to {}\n", options.frames * effects.size(),
                             options.output.string());
    for (const auto& effect : effects) {
        std::cout << std::format("{}: {}/{} alive, backend={}\n", effect.name, effect.system.size(),
                                 effect.system.capacity(),
                                 checked(effect.system.backend()) == UpdateBackend::avx2 ? "AVX2" : "scalar");
    }
}
} // namespace

int run_render(int argc, char** argv) {
    if (argc == 1 || (argc == 2 && std::string_view{argv[1]} == "--help")) {
        usage();
        return 0;
    }
    try {
        export_frames(parse(argc, argv));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Render error: " << error.what() << '\n';
        return 1;
    }
}
