#pragma once

#include <particles/particle_pool.hpp>
#include <particles/render_config.hpp>

namespace particles {

// Ортографическая XY-проекция, мягкие диски; z не участвует в сортировке.
// Очищает заранее созданное изображение. Валидный вызов не выделяет память.
[[nodiscard]] RenderStats render_particles(const ParticlePool& pool, suik::Image& image,
                                           const RenderConfig& config = {});

} // namespace particles
