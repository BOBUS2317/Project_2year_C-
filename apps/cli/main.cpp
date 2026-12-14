#include "commands.hpp"
#include <particles/engine.hpp>
#include <particles/image/image_processor.hpp>
#include <particles/simulation/effect_presets.hpp>

#include <charconv>
#include <cmath>
#include <format>
#include <iostream>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace {
using namespace particles;
using namespace particles::suik;
void usage() {
    std::cout << "Usage: particles_cli COMMAND ...\n"
                 "  demo\n  simulate [--effect smoke|sparks] [--particles 10000] [--steps 60]\n"
                 "    [--dt 0.016666667] [--backend auto|scalar|avx2]\n"
                 "  render --output DIRECTORY [options: particles_cli render --help]\n"
                 "  brightness INPUT OUTPUT OFFSET [--threads 1]\n"
                 "  tint INPUT OUTPUT R G B [--threads 1]\n"
                 "  overlay INPUT LAYER OUTPUT X Y OPACITY [--threads 1]\n"
                 "Image output must not exist; BMP output is RGB24 (alpha discarded).\n";
}
template <class T> T number(std::string_view text) {
    T value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw std::invalid_argument("Invalid numeric argument");
    }
    if constexpr (std::is_floating_point_v<T>) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Expected finite number");
        }
    }
    return value;
}
template <class T> T checked(Result<T> value) {
    if (!value) {
        throw std::runtime_error(value.error().message);
    }
    return std::move(*value);
}
UpdateBackend backend(std::string_view name) {
    if (name == "auto") {
        return UpdateBackend::automatic;
    }
    if (name == "scalar") {
        return UpdateBackend::scalar;
    }
    if (name == "avx2") {
        return UpdateBackend::avx2;
    }
    throw std::invalid_argument("Unknown backend");
}
struct Brightness {
    int offset;
};
struct ColorTint {
    Tint factors;
};
struct Overlay {
    std::filesystem::path layer;
    std::int64_t x, y;
    double opacity;
};
using Operation = std::variant<Brightness, ColorTint, Overlay>;
struct ImageCommand {
    std::filesystem::path input, output;
    Operation operation;
    std::size_t threads = 1;
};
ImageCommand parse_image(int argc, char** argv) {
    const std::string_view name = argv[1];
    const int required = name == "brightness" ? 5 : name == "tint" ? 7 : 8;
    if (argc != required && argc != required + 2) {
        throw std::invalid_argument("Wrong image argument count");
    }
    ImageCommand command{argv[2], {}, Brightness{0}, 1};
    if (name == "brightness") {
        command.output = argv[3];
        command.operation = Brightness{number<int>(argv[4])};
    } else if (name == "tint") {
        command.output = argv[3];
        command.operation =
            ColorTint{{number<double>(argv[4]), number<double>(argv[5]), number<double>(argv[6])}};
    } else {
        command.output = argv[4];
        command.operation = Overlay{argv[3], number<std::int64_t>(argv[5]), number<std::int64_t>(argv[6]),
                                    number<double>(argv[7])};
    }
    if (argc == required + 2) {
        if (std::string_view{argv[required]} != "--threads") {
            throw std::invalid_argument("Expected --threads");
        }
        command.threads = number<std::size_t>(argv[required + 1]);
    }
    return command;
}
void process_image(const ImageCommand& command) {
    if (command.output.empty() || std::filesystem::exists(command.output)) {
        throw std::invalid_argument("Output must be a new file");
    }
    ImageProcessor processor(command.threads);
    auto image = checked(read_image(command.input));
    std::visit(
        [&](const auto& operation) {
            using T = std::decay_t<decltype(operation)>;
            if constexpr (std::is_same_v<T, Brightness>) {
                processor.adjust_brightness(image, operation.offset);
            } else if constexpr (std::is_same_v<T, ColorTint>) {
                processor.tint(image, operation.factors);
            } else {
                const auto layer = checked(read_image(operation.layer));
                processor.overlay(image, layer, operation.x, operation.y, operation.opacity);
            }
        },
        command.operation);
    const auto saved = write_image(image, command.output);
    if (!saved) {
        throw std::runtime_error(saved.error().message);
    }
    std::cout << std::format("Wrote {}x{} BMP to {} using {} threads\n", image.width(), image.height(),
                             command.output.string(), processor.thread_count());
}
void simulate(int argc, char** argv) {
    std::size_t capacity = 10000, steps = 60;
    float dt = 1.0f / 60;
    UpdateBackend requested = UpdateBackend::automatic;
    std::string_view effect = "smoke";
    for (int i = 2; i < argc; ++i) {
        const std::string_view option = argv[i];
        if (++i == argc) {
            throw std::invalid_argument("Missing simulation option value");
        }
        const std::string_view value = argv[i];
        if (option == "--particles") {
            capacity = number<std::size_t>(value);
        } else if (option == "--steps") {
            steps = number<std::size_t>(value);
        } else if (option == "--dt") {
            dt = number<float>(value);
        } else if (option == "--effect") {
            effect = value;
        } else if (option == "--backend") {
            requested = backend(value);
        } else {
            throw std::invalid_argument("Unknown simulation option");
        }
    }
    if (capacity == 0 || capacity > 100000 || steps == 0 || steps > 100000 || steps > 100000000 / capacity ||
        dt < 0 || dt > 10 || (effect != "smoke" && effect != "sparks")) {
        throw std::invalid_argument("Simulation limits exceeded or unknown effect");
    }
    const auto& preset = effect == "smoke" ? kSmokePreset : kSparksPreset;
    const auto& table = effect == "smoke" ? kSmokeInitialStates : kSparksInitialStates;
    auto engine = checked(Engine::create({capacity, preset.update, requested}));
    std::size_t cursor = 0;
    for (std::size_t i = 0; i < capacity; ++i) {
        if (!checked(engine.spawn_from_table(cursor, table))) {
            throw std::runtime_error("Pool unexpectedly full");
        }
    }
    StepStats total;
    for (std::size_t i = 0; i < steps; ++i) {
        const auto stats = checked(engine.update(dt));
        total.updated += stats.updated;
        total.expired += stats.expired;
        total.numerical_failures += stats.numerical_failures;
    }
    std::cout << std::format(
        "effect={}, backend={}, steps={}, alive={}/{}, expired={}, numerical_failures={}\n", effect,
        checked(engine.backend()) == UpdateBackend::avx2 ? "avx2" : "scalar", steps, engine.size(),
        engine.capacity(), total.expired, total.numerical_failures);
}
} // namespace
int main(int argc, char** argv) {
    if (argc == 1 || (argc == 2 && std::string_view{argv[1]} == "--help")) {
        usage();
        return 0;
    }
    try {
        const std::string_view command = argv[1];
        if (argc == 3 && std::string_view{argv[2]} == "--help" &&
            (command == "demo" || command == "simulate" || command == "brightness" || command == "tint" ||
             command == "overlay")) {
            usage();
            return 0;
        }
        if (command == "demo" && argc == 2) {
            return run_demo();
        }
        if (command == "render") {
            return run_render(argc - 1, argv + 1);
        }
        if (command == "simulate") {
            simulate(argc, argv);
            return 0;
        }
        if (command == "brightness" || command == "tint" || command == "overlay") {
            process_image(parse_image(argc, argv));
            return 0;
        }
        throw std::invalid_argument("Unknown command; use --help");
    } catch (const std::exception& error) {
        std::cerr << std::format("Error: {}\n", error.what());
        return 1;
    }
}
