#pragma once

#include <particles/containers/particle_vector.hpp>

#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>

// Собственный учебный модуль SuikImage: без внешних кодеков и Windows API.
namespace particles::suik {

struct Pixel {
    std::uint8_t r, g, b, a;
    bool operator==(const Pixel&) const = default;
};
static_assert(sizeof(Pixel) == 4);

enum class ImageErrorCode { io, malformed, unsupported, size_limit };
class ImageError final : public std::runtime_error {
  public:
    ImageError(ImageErrorCode code, const char* message) : std::runtime_error(message), code_(code) {}
    [[nodiscard]] ImageErrorCode code() const noexcept { return code_; }

  private:
    ImageErrorCode code_;
};

class Image {
  public:
    static constexpr std::uint32_t kMaxDimension = 16384;
    static constexpr std::size_t kMaxPixels = 16'777'216;
    Image() noexcept = default;
    Image(std::uint32_t width, std::uint32_t height, Pixel fill = {0, 0, 0, 255});
    Image(const Image&) = default;
    Image& operator=(const Image& other);
    Image(Image&& other) noexcept;
    Image& operator=(Image&& other) noexcept;
    ~Image() = default;
    void swap(Image& other) noexcept;
    [[nodiscard]] std::uint32_t width() const noexcept { return width_; }
    [[nodiscard]] std::uint32_t height() const noexcept { return height_; }
    [[nodiscard]] bool empty() const noexcept { return pixels_.empty(); }
    [[nodiscard]] std::span<Pixel> pixels() noexcept { return {pixels_.data(), pixels_.size()}; }
    [[nodiscard]] std::span<const Pixel> pixels() const noexcept { return {pixels_.data(), pixels_.size()}; }
    [[nodiscard]] std::span<Pixel> row(std::uint32_t y);
    [[nodiscard]] std::span<const Pixel> row(std::uint32_t y) const;
    Pixel& at(std::uint32_t x, std::uint32_t y);
    const Pixel& at(std::uint32_t x, std::uint32_t y) const;
    void fill(Pixel value) noexcept;

  private:
    std::uint32_t width_ = 0, height_ = 0;
    ParticleVector<Pixel> pixels_;
};

// Чтение BITMAPINFOHEADER (40), BI_RGB, 24/32 bpp, оба направления строк.
// У 32-bit BI_RGB старший байт не является alpha; результат имеет a=255.
[[nodiscard]] Image load_bmp(const std::filesystem::path& path);
// Запись 24-bit BI_RGB: RGB сохраняется, alpha отбрасывается. Перезаписывает файл.
void save_bmp(const Image& image, const std::filesystem::path& path);

} // namespace particles::suik
