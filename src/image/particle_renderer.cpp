#include <particles/image/particle_renderer.hpp>

#include <algorithm>
#include <cmath>

namespace particles {
namespace {
void validate(const RenderConfig& c) {
    if (!std::isfinite(c.left) || !std::isfinite(c.right) || !std::isfinite(c.bottom) ||
        !std::isfinite(c.top) || c.right <= c.left || c.top <= c.bottom || !std::isfinite(c.right - c.left) ||
        !std::isfinite(c.top - c.bottom) || !std::isfinite(c.radius_pixels) || c.radius_pixels <= 0 ||
        c.radius_pixels > 256 || !std::isfinite(c.opacity) || c.opacity < 0 || c.opacity > 1 ||
        (c.blend != BlendMode::alpha && c.blend != BlendMode::additive)) {
        throw std::invalid_argument("Invalid particle render configuration");
    }
}
std::uint8_t quantize(double value) noexcept {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 255.0)));
}
void blend(suik::Pixel& destination, Color source, double source_alpha, BlendMode mode) noexcept {
    const double da = destination.a / 255.0;
    const double alpha = source_alpha + da * (1.0 - source_alpha);
    const double factor = mode == BlendMode::alpha ? 1.0 - source_alpha : 1.0;
    const auto channel = [&](std::uint8_t dst, float src) {
        // Считаем в единицах байта: не делим dst на 255 с обратным умножением,
        // которое могло превратить точный полутон 147.5 в 147.49999999999997.
        return quantize(alpha == 0 ? 0 : (255.0 * src * source_alpha + dst * da * factor) / alpha);
    };
    destination = {channel(destination.r, source.r), channel(destination.g, source.g),
                   channel(destination.b, source.b), quantize(alpha * 255.0)};
}
} // namespace

RenderStats render_particles(const ParticlePool& pool, suik::Image& image, const RenderConfig& config) {
    validate(config); // До очистки изображения.
    if (image.empty()) {
        throw std::invalid_argument("Cannot render into an empty image");
    }
    image.fill(config.background);
    RenderStats stats;
    const auto width = image.width(), height = image.height();
    const auto radius = config.radius_pixels;
    const auto radius_squared = radius * radius;
    pool.for_each_active_block([&](const ParticleBlock& block) {
        for (std::size_t lane = 0; lane < kParticleLanes; ++lane) {
            if (!lane_alive(block, lane)) {
                continue;
            }
            ++stats.submitted;
            const auto sx =
                ((static_cast<double>(block.position_x[lane]) - config.left) / (config.right - config.left)) *
                width;
            const auto sy =
                ((config.top - static_cast<double>(block.position_y[lane])) / (config.top - config.bottom)) *
                height;
            const double opacity = block.color_a[lane] * config.opacity;
            if (opacity == 0 || !std::isfinite(sx) || !std::isfinite(sy) || sx + radius <= 0 ||
                sy + radius <= 0 || sx - radius >= width || sy - radius >= height) {
                ++stats.culled;
                continue;
            }
            // Сначала ограничиваем double, только затем преобразуем в индекс.
            const auto x0 = static_cast<std::uint32_t>(std::max(0.0, std::floor(sx - radius)));
            const auto y0 = static_cast<std::uint32_t>(std::max(0.0, std::floor(sy - radius)));
            const auto x1 = static_cast<std::uint32_t>(std::min<double>(width - 1, std::floor(sx + radius)));
            const auto y1 = static_cast<std::uint32_t>(std::min<double>(height - 1, std::floor(sy + radius)));
            const Color color{block.color_r[lane], block.color_g[lane], block.color_b[lane],
                              block.color_a[lane]};
            bool drawn = false;
            for (auto y = y0; y <= y1; ++y) {
                auto row = image.row(y);
                for (auto x = x0; x <= x1; ++x) {
                    const double dx = (x + 0.5) - sx, dy = (y + 0.5) - sy;
                    const double squared = dx * dx + dy * dy;
                    if (squared >= radius_squared) {
                        continue;
                    }
                    const double coverage = 1.0 - squared / radius_squared;
                    blend(row[x], color, opacity * coverage * coverage, config.blend);
                    ++stats.pixel_blends;
                    drawn = true;
                }
            }
            if (drawn) {
                ++stats.drawn;
            } else {
                ++stats.culled;
            }
        }
    });
    return stats;
}
} // namespace particles
