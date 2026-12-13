#pragma once

#include <particles/suik_image.hpp>

#include <cstdint>

namespace particles::suik {

struct Tint {
    double r = 1, g = 1, b = 1;
};

// RGB изменяется, alpha сохраняется. Проверка аргументов предшествует записи.
void adjust_brightness(Image& image, int offset); // [-255, 255]
void tint(Image& image, Tint factors);             // finite [0, 16]
// Straight alpha, clipping; opacity [0,1] округляется к шагу 1/65536.
// При &destination == &source используется снимок исходного изображения.
void overlay(Image& destination, const Image& source,
             std::int64_t x, std::int64_t y, double opacity = 1);

} // namespace particles::suik
