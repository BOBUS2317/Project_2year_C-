#include <particles/image/suik_image.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <fstream>
#include <utility>

namespace particles::suik {
namespace {
bool valid_size(std::uint32_t width, std::uint32_t height) noexcept {
    return width != 0 && height != 0 && width <= Image::kMaxDimension && height <= Image::kMaxDimension &&
           static_cast<std::uint64_t>(width) * height <= Image::kMaxPixels;
}
using Header = std::array<unsigned char, 54>;
std::uint16_t u16(const Header& h, std::size_t offset) noexcept {
    return static_cast<std::uint16_t>(static_cast<unsigned>(h[offset]) |
                                      (static_cast<unsigned>(h[offset + 1]) << 8u));
}
std::uint32_t u32(const Header& h, std::size_t offset) noexcept {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(h[offset + i]) << (8u * i);
    }
    return value;
}
void put16(Header& h, std::size_t offset, std::uint16_t value) noexcept {
    for (unsigned i = 0; i < 2; ++i) {
        h[offset + i] = static_cast<unsigned char>(value >> (8u * i));
    }
}
void put32(Header& h, std::size_t offset, std::uint32_t value) noexcept {
    for (unsigned i = 0; i < 4; ++i) {
        h[offset + i] = static_cast<unsigned char>(value >> (8u * i));
    }
}
} // namespace

Image::Image(std::uint32_t width, std::uint32_t height, Pixel color) {
    if (!valid_size(width, height)) {
        throw std::invalid_argument("Image dimensions exceed supported limits");
    }
    pixels_.resize(static_cast<std::size_t>(width) * height);
    width_ = width;
    height_ = height;
    fill(color);
}
Image& Image::operator=(const Image& other) {
    if (this != &other) {
        Image copy{other};
        swap(copy);
    }
    return *this;
}
Image::Image(Image&& other) noexcept
    : width_(std::exchange(other.width_, 0)), height_(std::exchange(other.height_, 0)),
      pixels_(std::move(other.pixels_)) {}
Image& Image::operator=(Image&& other) noexcept {
    if (this != &other) {
        pixels_ = std::move(other.pixels_);
        width_ = std::exchange(other.width_, 0);
        height_ = std::exchange(other.height_, 0);
    }
    return *this;
}
void Image::swap(Image& other) noexcept {
    std::swap(width_, other.width_);
    std::swap(height_, other.height_);
    pixels_.swap(other.pixels_);
}
std::span<Pixel> Image::row(std::uint32_t y) {
    if (y >= height_) {
        throw std::out_of_range("Image row out of range");
    }
    return {pixels_.data() + static_cast<std::size_t>(y) * width_, width_};
}
std::span<const Pixel> Image::row(std::uint32_t y) const {
    if (y >= height_) {
        throw std::out_of_range("Image row out of range");
    }
    return {pixels_.data() + static_cast<std::size_t>(y) * width_, width_};
}
Pixel& Image::at(std::uint32_t x, std::uint32_t y) {
    if (x >= width_) {
        throw std::out_of_range("Image column out of range");
    }
    return row(y)[x];
}
const Pixel& Image::at(std::uint32_t x, std::uint32_t y) const {
    if (x >= width_) {
        throw std::out_of_range("Image column out of range");
    }
    return row(y)[x];
}
void Image::fill(Pixel value) noexcept {
    std::fill(pixels_.begin(), pixels_.end(), value);
}

Image load_bmp(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw ImageError(ImageErrorCode::io, "Cannot open BMP input");
    }
    input.seekg(0, std::ios::end);
    const auto length = static_cast<std::streamoff>(input.tellg());
    if (length < 0) {
        throw ImageError(ImageErrorCode::io, "Cannot determine BMP size");
    }
    if (length < 54) {
        throw ImageError(ImageErrorCode::malformed, "Truncated BMP header");
    }
    input.seekg(0);
    Header header{};
    input.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size()));
    if (!input || header[0] != 'B' || header[1] != 'M' || u32(header, 6) != 0) {
        throw ImageError(ImageErrorCode::malformed, "Invalid BMP file header");
    }
    if (u32(header, 14) != 40 || (u16(header, 28) != 24 && u16(header, 28) != 32) || u32(header, 30) != 0) {
        throw ImageError(ImageErrorCode::unsupported, "Only 24/32-bit BI_RGB BITMAPINFOHEADER is supported");
    }
    const auto signed_width = std::bit_cast<std::int32_t>(u32(header, 18));
    const auto signed_height = std::bit_cast<std::int32_t>(u32(header, 22));
    if (u16(header, 26) != 1 || signed_width <= 0 || signed_height == 0) {
        throw ImageError(ImageErrorCode::malformed, "Invalid BMP planes or dimensions");
    }
    const auto width = static_cast<std::uint32_t>(signed_width);
    const auto height = static_cast<std::uint32_t>(
        signed_height < 0 ? -static_cast<std::int64_t>(signed_height) : signed_height);
    if (!valid_size(width, height)) {
        throw ImageError(ImageErrorCode::size_limit, "BMP dimensions exceed limits");
    }
    const std::size_t bytes_per_pixel = u16(header, 28) / 8u;
    const auto stride = (static_cast<std::size_t>(width) * bytes_per_pixel + 3u) & ~std::size_t{3};
    const auto offset = u32(header, 10);
    const auto end = static_cast<std::uint64_t>(offset) + static_cast<std::uint64_t>(stride) * height;
    if (offset < 54 || end > u32(header, 2) || u32(header, 2) > static_cast<std::uint64_t>(length)) {
        throw ImageError(ImageErrorCode::malformed, "BMP pixel range is outside the file");
    }
    // Проверки диапазона предшествуют выделению памяти по данным из файла.
    Image image{width, height};
    ParticleVector<unsigned char> buffer;
    buffer.resize(stride);
    input.seekg(static_cast<std::streamoff>(offset));
    for (std::uint32_t file_y = 0; file_y < height; ++file_y) {
        input.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(stride));
        if (!input) {
            throw ImageError(ImageErrorCode::malformed, "Truncated BMP pixels");
        }
        auto row = image.row(signed_height > 0 ? height - 1 - file_y : file_y);
        for (std::size_t x = 0; x < width; ++x) {
            const auto start = x * bytes_per_pixel;
            row[x] = Pixel{buffer[start + 2], buffer[start + 1], buffer[start], 255};
        }
    }
    return image;
}

void save_bmp(const Image& image, const std::filesystem::path& path) {
    if (image.empty()) {
        throw std::invalid_argument("Cannot save an empty image");
    }
    const auto stride = (static_cast<std::size_t>(image.width()) * 3u + 3u) & ~std::size_t{3};
    const auto pixel_bytes = stride * image.height();
    Header header{};
    header[0] = 'B';
    header[1] = 'M';
    put32(header, 2, static_cast<std::uint32_t>(54 + pixel_bytes));
    put32(header, 10, 54);
    put32(header, 14, 40);
    put32(header, 18, image.width());
    put32(header, 22, image.height());
    put16(header, 26, 1);
    put16(header, 28, 24);
    put32(header, 34, static_cast<std::uint32_t>(pixel_bytes));
    ParticleVector<unsigned char> buffer;
    buffer.resize(stride); // Padding остаётся нулевым между строками.
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw ImageError(ImageErrorCode::io, "Cannot open BMP output");
    }
    output.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
    for (std::uint32_t file_y = 0; file_y < image.height(); ++file_y) {
        const auto row = image.row(image.height() - 1 - file_y);
        for (std::size_t x = 0; x < image.width(); ++x) {
            buffer[x * 3] = row[x].b;
            buffer[x * 3 + 1] = row[x].g;
            buffer[x * 3 + 2] = row[x].r;
        }
        output.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(stride));
        if (!output) {
            throw ImageError(ImageErrorCode::io, "Cannot write BMP pixels");
        }
    }
    output.close();
    if (!output) {
        throw ImageError(ImageErrorCode::io, "Cannot finish BMP output");
    }
}
} // namespace particles::suik
