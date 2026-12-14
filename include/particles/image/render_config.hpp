#pragma once
#include <particles/image/suik_image.hpp>

namespace particles {
enum class BlendMode { alpha, additive };
struct RenderConfig {
    double left = -5, right = 5, bottom = -5, top = 5;
    double radius_pixels = 2;
    double opacity = 1;
    BlendMode blend = BlendMode::alpha;
    suik::Pixel background{8, 12, 22, 255};
};
struct RenderStats {
    std::size_t submitted = 0, drawn = 0, culled = 0, pixel_blends = 0;
};

} // namespace particles
