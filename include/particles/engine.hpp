#pragma once

#include <particles/image/render_config.hpp>
#include <particles/simulation/backend_type.hpp>
#include <particles/simulation/particle_handle.hpp>
#include <particles/simulation/step_stats.hpp>
#include <particles/simulation/update_config.hpp>

#include <expected>
#include <memory>
#include <optional>
#include <span>

namespace particles {

enum class ErrorCode { invalid_argument, out_of_memory, resource_limit, image, io, moved_from, internal };
struct Error {
    ErrorCode code;
    const char* message; // Статическая строка; ошибка не выделяет память.
};
template <class T> using Result = std::expected<T, Error>;

struct EngineConfig {
    std::size_t capacity = 10000;
    UpdateConfig update = kDefaultUpdateConfig;
    UpdateBackend backend = UpdateBackend::automatic;
};

// Однопоточный фасад общего ядра; Impl и пул определены только в .cpp.
class Engine {
  public:
    [[nodiscard]] static Result<Engine> create(EngineConfig config = {}) noexcept;
    ~Engine();
    Engine(Engine&&) noexcept;
    Engine& operator=(Engine&&) noexcept;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    [[nodiscard]] Result<std::optional<ParticleHandle>> spawn(const Particle&) noexcept;
    [[nodiscard]] Result<std::optional<ParticleHandle>>
    spawn_from_table(std::size_t& cursor, std::span<const Particle> table) noexcept;
    [[nodiscard]] std::optional<Particle> get(ParticleHandle) const noexcept;
    [[nodiscard]] bool kill(ParticleHandle) noexcept;
    void clear() noexcept;
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::size_t capacity() const noexcept;
    [[nodiscard]] Result<UpdateBackend> backend() const noexcept;
    [[nodiscard]] Result<void> configure(UpdateConfig, UpdateBackend) noexcept;
    [[nodiscard]] Result<StepStats> update(float dt) noexcept;
    [[nodiscard]] Result<RenderStats> render(suik::Image&, const RenderConfig& = {}) const noexcept;

  private:
    struct Impl;
    explicit Engine(std::unique_ptr<Impl>) noexcept;
    std::unique_ptr<Impl> impl_;
};

[[nodiscard]] Result<suik::Image> read_image(const std::filesystem::path&) noexcept;
// Как низкоуровневый save_bmp: существующий файл перезаписывается.
[[nodiscard]] Result<void> write_image(const suik::Image&, const std::filesystem::path&) noexcept;

} // namespace particles
