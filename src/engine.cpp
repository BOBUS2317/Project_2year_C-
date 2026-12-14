#include <particles/engine.hpp>
#include <particles/image/particle_renderer.hpp>
#include <particles/simulation/particle_system.hpp>

#include <type_traits>
#include <utility>

namespace particles {
namespace {
constexpr Error moved{ErrorCode::moved_from, "Engine has been moved from"};
template <class Function> auto attempt(Function&& function) noexcept -> Result<decltype(function())> {
    try {
        if constexpr (std::is_void_v<decltype(function())>) {
            function();
            return {};
        } else {
            return function();
        }
    } catch (const std::bad_alloc&) {
        return std::unexpected(Error{ErrorCode::out_of_memory, "Allocation failed"});
    } catch (const suik::ImageError& error) {
        return std::unexpected(
            Error{error.code() == suik::ImageErrorCode::io ? ErrorCode::io : ErrorCode::image,
                  "BMP read/write failed"});
    } catch (const std::invalid_argument&) {
        return std::unexpected(Error{ErrorCode::invalid_argument, "Invalid configuration or argument"});
    } catch (const std::length_error&) {
        return std::unexpected(Error{ErrorCode::resource_limit, "Capacity limit exceeded"});
    } catch (const std::overflow_error&) {
        return std::unexpected(Error{ErrorCode::resource_limit, "Identity space exhausted"});
    } catch (const std::filesystem::filesystem_error&) {
        return std::unexpected(Error{ErrorCode::io, "Filesystem operation failed"});
    } catch (...) {
        return std::unexpected(Error{ErrorCode::internal, "Unexpected engine failure"});
    }
}
} // namespace

struct Engine::Impl {
    ParticleSystem system;
    explicit Impl(EngineConfig config) : system(config.capacity, config.update, config.backend) {}
};
Engine::Engine(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Engine::~Engine() = default;
Engine::Engine(Engine&&) noexcept = default;
Engine& Engine::operator=(Engine&&) noexcept = default;

Result<Engine> Engine::create(EngineConfig config) noexcept {
    return attempt([&] { return Engine(std::make_unique<Impl>(config)); });
}
Result<std::optional<ParticleHandle>> Engine::spawn(const Particle& particle) noexcept {
    if (!impl_) {
        return std::unexpected(moved);
    }
    return attempt([&] { return impl_->system.spawn(particle); });
}
Result<std::optional<ParticleHandle>> Engine::spawn_from_table(std::size_t& cursor,
                                                               std::span<const Particle> table) noexcept {
    if (!impl_) {
        return std::unexpected(moved);
    }
    return attempt([&] { return impl_->system.spawn_from_table(cursor, table); });
}
std::optional<Particle> Engine::get(ParticleHandle handle) const noexcept {
    return impl_ ? impl_->system.get(handle) : std::nullopt;
}
bool Engine::kill(ParticleHandle handle) noexcept {
    return impl_ && impl_->system.kill(handle);
}
void Engine::clear() noexcept {
    if (impl_) {
        impl_->system.clear();
    }
}
std::size_t Engine::size() const noexcept {
    return impl_ ? impl_->system.size() : 0;
}
std::size_t Engine::capacity() const noexcept {
    return impl_ ? impl_->system.capacity() : 0;
}
Result<UpdateBackend> Engine::backend() const noexcept {
    if (!impl_) {
        return std::unexpected(moved);
    }
    return impl_->system.backend();
}
Result<void> Engine::configure(UpdateConfig config, UpdateBackend requested) noexcept {
    if (!impl_) {
        return std::unexpected(moved);
    }
    return attempt([&] {
        // Обе проверки до изменения состояния.
        if (!is_valid_update_config(config)) {
            throw std::invalid_argument("Invalid update config");
        }
        const auto selected = select_backend(requested);
        impl_->system.set_backend(selected);
        impl_->system.set_update_config(config);
    });
}
Result<StepStats> Engine::update(float dt) noexcept {
    if (!impl_) {
        return std::unexpected(moved);
    }
    return attempt([&] { return impl_->system.update(dt); });
}
Result<RenderStats> Engine::render(suik::Image& image, const RenderConfig& config) const noexcept {
    if (!impl_) {
        return std::unexpected(moved);
    }
    return attempt([&] { return render_particles(impl_->system.pool(), image, config); });
}
Result<suik::Image> read_image(const std::filesystem::path& path) noexcept {
    return attempt([&] { return suik::load_bmp(path); });
}
Result<void> write_image(const suik::Image& image, const std::filesystem::path& path) noexcept {
    return attempt([&] { suik::save_bmp(image, path); });
}
} // namespace particles
