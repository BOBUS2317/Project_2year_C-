#pragma once

#include <particles/image/render_config.hpp>
#include <particles/simulation/particle_pool.hpp>

namespace particles {

// Ортографическая XY-проекция, мягкие диски; z не участвует в сортировке.
// Очищает заранее созданное изображение. Валидный вызов не выделяет память.
[[nodiscard]] RenderStats render_particles(const ParticlePool& pool, suik::Image& image,
                                           const RenderConfig& config = {});

} // namespace particles
