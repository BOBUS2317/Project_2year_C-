#pragma once

#include <particles/suik_image.hpp>

#include <cstdint>
#include <cstddef>
#include <memory>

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

// Постоянные workers; threads включает вызывающий поток, допустимо 1..64.
// Один экземпляр обслуживает одну операцию за раз: внешняя синхронизация
// нужна при конкурентных вызовах. Возврат означает завершение всех записей.
class ImageProcessor {
public:
    explicit ImageProcessor(std::size_t threads = 1);
    ~ImageProcessor();
    ImageProcessor(const ImageProcessor&) = delete;
    ImageProcessor& operator=(const ImageProcessor&) = delete;
    ImageProcessor(ImageProcessor&&) noexcept;
    ImageProcessor& operator=(ImageProcessor&&) noexcept;
    [[nodiscard]] std::size_t thread_count() const noexcept;
    void adjust_brightness(Image& image, int offset);
    void tint(Image& image, Tint factors);
    void overlay(Image& destination, const Image& source,
                 std::int64_t x, std::int64_t y, double opacity = 1);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    Impl& implementation(); // moved-from: logic_error
};

} // namespace particles::suik
