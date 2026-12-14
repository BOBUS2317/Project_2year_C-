#include <particles/image/image_processor.hpp>

#include <algorithm>
#include <barrier>
#include <cmath>
#include <latch>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace particles::suik {
namespace {

std::uint8_t channel(double value) noexcept {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 255.0)));
}

void validate_brightness(int offset) {
    if (offset < -255 || offset > 255) {
        throw std::invalid_argument("Brightness must be in [-255,255]");
    }
}

void validate_tint(Tint factors) {
    for (double value : {factors.r, factors.g, factors.b}) {
        if (!std::isfinite(value) || value < 0 || value > 16) {
            throw std::invalid_argument("Tint factors must be finite and in [0,16]");
        }
    }
}

struct BrightnessJob {
    Image& image;
    int offset;
    void apply(std::size_t begin, std::size_t end) noexcept {
        auto pixels = image.pixels().subspan(begin * image.width(), (end - begin) * image.width());
        for (auto& p : pixels) {
            p.r = static_cast<std::uint8_t>(std::clamp(static_cast<int>(p.r) + offset, 0, 255));
            p.g = static_cast<std::uint8_t>(std::clamp(static_cast<int>(p.g) + offset, 0, 255));
            p.b = static_cast<std::uint8_t>(std::clamp(static_cast<int>(p.b) + offset, 0, 255));
        }
    }
};

struct TintJob {
    Image& image;
    Tint factors;
    void apply(std::size_t begin, std::size_t end) noexcept {
        auto pixels = image.pixels().subspan(begin * image.width(), (end - begin) * image.width());
        for (auto& p : pixels) {
            p.r = channel(p.r * factors.r);
            p.g = channel(p.g * factors.g);
            p.b = channel(p.b * factors.b);
        }
    }
};

constexpr std::uint64_t kOpacityScale = 65536;
constexpr std::uint64_t kAlphaScale = 255 * kOpacityScale;

Pixel blend(Pixel dst, Pixel src, std::uint64_t opacity) noexcept {
    const auto alpha = static_cast<std::uint64_t>(src.a) * opacity;
    if (alpha == 0) {
        return dst;
    }
    if (alpha == kAlphaScale) {
        return src;
    }
    const auto inverse = kAlphaScale - alpha;
    if (dst.a == 255) {
        const auto mix = [=](std::uint64_t d, std::uint64_t s) {
            return static_cast<std::uint8_t>((s * alpha + d * inverse + kAlphaScale / 2) / kAlphaScale);
        };
        return {mix(dst.r, src.r), mix(dst.g, src.g), mix(dst.b, src.b), 255};
    }
    const auto alpha_numerator = alpha * 255 + dst.a * inverse;
    const auto mix = [=](std::uint64_t d, std::uint64_t s) {
        return static_cast<std::uint8_t>((s * alpha * 255 + d * dst.a * inverse + alpha_numerator / 2) /
                                         alpha_numerator);
    };
    return {mix(dst.r, src.r), mix(dst.g, src.g), mix(dst.b, src.b),
            static_cast<std::uint8_t>((alpha_numerator + kAlphaScale / 2) / kAlphaScale)};
}

struct OverlayJob {
    Image& destination;
    const Image* source;
    std::size_t dx = 0, dy = 0, sx = 0, sy = 0, width = 0, height = 0;
    std::uint64_t opacity = 0;
    std::optional<Image> snapshot;

    OverlayJob(Image& dst, const Image& src, std::int64_t x, std::int64_t y, double value)
        : destination(dst), source(&src) {
        if (!std::isfinite(value) || value < 0 || value > 1) {
            throw std::invalid_argument("Opacity must be finite and in [0,1]");
        }
        opacity = static_cast<std::uint64_t>(std::lround(value * static_cast<double>(kOpacityScale)));
        // Сначала отсечение: даже INT64_MIN не попадёт в отрицание/вычитание.
        if (opacity == 0 || dst.empty() || src.empty() || x <= -static_cast<std::int64_t>(src.width()) ||
            y <= -static_cast<std::int64_t>(src.height()) || x >= dst.width() || y >= dst.height()) {
            return;
        }
        dx = static_cast<std::size_t>(std::max<std::int64_t>(0, x));
        dy = static_cast<std::size_t>(std::max<std::int64_t>(0, y));
        sx = static_cast<std::size_t>(std::max<std::int64_t>(0, -x));
        sy = static_cast<std::size_t>(std::max<std::int64_t>(0, -y));
        width = std::min(dst.width() - dx, src.width() - sx);
        height = std::min(dst.height() - dy, src.height() - sy);
        if (&dst == &src) {
            snapshot.emplace(src); // До первой записи; strong guarantee при bad_alloc.
            source = &*snapshot;
        }
    }

    void apply(std::size_t begin, std::size_t end) noexcept {
        for (auto row = begin; row < end; ++row) {
            auto dst = destination.pixels().subspan((dy + row) * destination.width() + dx, width);
            auto src = source->pixels().subspan((sy + row) * source->width() + sx, width);
            for (std::size_t col = 0; col < width; ++col) {
                dst[col] = blend(dst[col], src[col], opacity);
            }
        }
    }
};

} // namespace

void adjust_brightness(Image& image, int offset) {
    validate_brightness(offset);
    BrightnessJob{image, offset}.apply(0, image.height());
}

void tint(Image& image, Tint factors) {
    validate_tint(factors);
    TintJob{image, factors}.apply(0, image.height());
}

void overlay(Image& destination, const Image& source, std::int64_t x, std::int64_t y, double opacity) {
    OverlayJob job(destination, source, x, y, opacity);
    job.apply(0, job.height);
}

struct ImageProcessor::Impl {
    using Task = void (*)(void*, std::size_t, std::size_t) noexcept;
    static std::size_t validate_count(std::size_t value) {
        if (value == 0 || value > 64) {
            throw std::invalid_argument("Threads must be in [1,64]");
        }
        return value;
    }

    const std::size_t count;
    std::barrier<> phase;
    std::latch startup{1};
    bool abort_startup = false;
    bool stopping = false;
    Task task = nullptr;
    void* context = nullptr;
    std::size_t rows = 0;
    std::vector<std::jthread> workers;

    explicit Impl(std::size_t threads)
        : count(validate_count(threads)), phase(static_cast<std::ptrdiff_t>(count)) {
        try {
            workers.reserve(count - 1);
            for (std::size_t id = 1; id < count; ++id) {
                workers.emplace_back([this, id] {
                    // Ни один worker не входит в barrier до успешного запуска всех.
                    startup.wait();
                    if (abort_startup) {
                        return;
                    }
                    for (;;) {
                        phase.arrive_and_wait(); // Публикация job / остановки.
                        if (stopping) {
                            return;
                        }
                        apply(id);
                        phase.arrive_and_wait(); // Все записи завершены.
                    }
                });
            }
        } catch (...) {
            abort_startup = true;
            startup.count_down();
            workers.clear(); // join до уничтожения startup/phase при unwind.
            throw;
        }
        startup.count_down();
    }

    ~Impl() {
        if (count > 1) {
            stopping = true;
            phase.arrive_and_wait();
            workers.clear(); // Не оставляем jthread ждать разрушенный barrier.
        }
    }

    void apply(std::size_t id) noexcept { task(context, rows * id / count, rows * (id + 1) / count); }

    template <class Job> void run(Job& job, std::size_t height) noexcept {
        if (height == 0) {
            return;
        }
        if (count == 1) {
            job.apply(0, height);
            return;
        }
        task = [](void* data, std::size_t begin, std::size_t end) noexcept {
            static_cast<Job*>(data)->apply(begin, end);
        };
        context = &job;
        rows = height;
        phase.arrive_and_wait();
        apply(0); // Вызывающий поток — участник, общее число потоков равно count.
        phase.arrive_and_wait();
    }
};

ImageProcessor::ImageProcessor(std::size_t threads) : impl_(std::make_unique<Impl>(threads)) {}
ImageProcessor::~ImageProcessor() = default;
ImageProcessor::ImageProcessor(ImageProcessor&&) noexcept = default;
ImageProcessor& ImageProcessor::operator=(ImageProcessor&&) noexcept = default;

ImageProcessor::Impl& ImageProcessor::implementation() {
    if (!impl_) {
        throw std::logic_error("ImageProcessor has been moved from");
    }
    return *impl_;
}

std::size_t ImageProcessor::thread_count() const noexcept {
    return impl_ ? impl_->count : 0;
}

void ImageProcessor::adjust_brightness(Image& image, int offset) {
    auto& executor = implementation();
    validate_brightness(offset);
    BrightnessJob job{image, offset};
    executor.run(job, image.height());
}

void ImageProcessor::tint(Image& image, Tint factors) {
    auto& executor = implementation();
    validate_tint(factors);
    TintJob job{image, factors};
    executor.run(job, image.height());
}

void ImageProcessor::overlay(Image& destination, const Image& source, std::int64_t x, std::int64_t y,
                             double opacity) {
    auto& executor = implementation();
    OverlayJob job(destination, source, x, y, opacity);
    executor.run(job, job.height);
}

} // namespace particles::suik
