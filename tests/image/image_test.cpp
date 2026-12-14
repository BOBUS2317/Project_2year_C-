#include <particles/image/suik_image.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <vector>

namespace {
using namespace particles::suik;

class ImageIO : public testing::Test {
  protected:
    std::filesystem::path root;
    bool owns_root = false;
    void SetUp() override {
        static std::atomic<unsigned> counter{0};
        for (int attempt = 0; attempt < 100; ++attempt) {
            root = std::filesystem::temp_directory_path() /
                   ("particles_bmp_" +
                    std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_" +
                    std::to_string(counter.fetch_add(1)));
            if (std::filesystem::create_directory(root)) {
                owns_root = true;
                return;
            }
        }
        throw std::runtime_error("Cannot create test directory");
    }
    void TearDown() override {
        if (owns_root) {
            std::error_code error;
            std::filesystem::remove_all(root, error);
        }
    }
    std::filesystem::path path() const { return root / "image.bmp"; }
    void write(const std::vector<unsigned char>& bytes) {
        std::ofstream out(path(), std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        ASSERT_TRUE(out.good());
    }
    std::vector<unsigned char> read() const {
        std::ifstream in(path(), std::ios::binary);
        return {std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    }
    static std::vector<unsigned char> golden() {
        // Независимый эталон: 1x1 BGR(33,22,11), 24 bpp, строка 4 байта.
        return {0x42, 0x4d, 58, 0, 0, 0, 0, 0, 0,  0, 54, 0, 0, 0, 40,   0,    0,    0, 1, 0,
                0,    0,    1,  0, 0, 0, 1, 0, 24, 0, 0,  0, 0, 0, 4,    0,    0,    0, 0, 0,
                0,    0,    0,  0, 0, 0, 0, 0, 0,  0, 0,  0, 0, 0, 0x33, 0x22, 0x11, 0};
    }
    static void field(std::vector<unsigned char>& bytes, std::size_t offset, std::uint32_t value) {
        for (unsigned i = 0; i < 4; ++i) {
            bytes[offset + i] = static_cast<unsigned char>(value >> (8u * i));
        }
    }
    void expect_error(ImageErrorCode code) {
        try {
            static_cast<void>(load_bmp(path()));
            FAIL() << "Malformed BMP accepted";
        } catch (const ImageError& error) {
            EXPECT_EQ(error.code(), code);
        }
    }
};

TEST(Image, DimensionsRowsAndFillPreserveShape) {
    Image image{3, 2, Pixel{1, 2, 3, 4}};
    EXPECT_EQ(image.pixels().size(), 6u);
    EXPECT_EQ(image.row(1).size(), 3u);
    image.at(2, 1) = {5, 6, 7, 8};
    const auto& view = image;
    EXPECT_EQ(view.row(1)[2], (Pixel{5, 6, 7, 8}));
    EXPECT_THROW(image.at(3, 0), std::out_of_range);
    EXPECT_THROW(image.at(0, 2), std::out_of_range);
    EXPECT_THROW(static_cast<void>(view.row(2)), std::out_of_range);
    image.fill({9, 8, 7, 6});
    for (auto pixel : view.pixels()) {
        EXPECT_EQ(pixel, (Pixel{9, 8, 7, 6}));
    }
}
TEST(Image, RejectsInvalidAndOversizedDimensionsBeforeAllocation) {
    EXPECT_THROW((Image{0, 1}), std::invalid_argument);
    EXPECT_THROW((Image{1, 0}), std::invalid_argument);
    EXPECT_THROW((Image{Image::kMaxDimension + 1, 1}), std::invalid_argument);
    EXPECT_THROW((Image{8192, 8192}), std::invalid_argument);
    Image empty;
    EXPECT_TRUE(empty.empty());
    EXPECT_TRUE(empty.pixels().empty());
    EXPECT_THROW(static_cast<void>(empty.row(0)), std::out_of_range);
}
// Только здесь специально вызываем документированные методы moved-from Image.

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(Image, CopiesAreIndependentAndMovesLeaveEmptyShape) {
    Image original{2, 3, Pixel{1, 2, 3, 255}};
    auto copy = original;
    copy.at(0, 0).r = 9;
    EXPECT_EQ(original.at(0, 0).r, 1);
    Image assigned{1, 1};
    assigned = copy;
    EXPECT_EQ(assigned.height(), 3u);
    auto* address = assigned.pixels().data();
    Image moved{std::move(assigned)};
    EXPECT_EQ(moved.pixels().data(), address);
    EXPECT_TRUE(assigned.empty());
    EXPECT_EQ(assigned.width(), 0u);
    EXPECT_EQ(assigned.height(), 0u);
    original = std::move(moved);
    EXPECT_EQ(original.pixels().data(), address);
    EXPECT_TRUE(moved.empty());
    EXPECT_EQ(moved.width(), 0u);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST_F(ImageIO, WritesExactIndependentGoldenBytesAndDiscardsAlpha) {
    save_bmp(Image{1, 1, Pixel{0x11, 0x22, 0x33, 17}}, path());
    EXPECT_EQ(read(), golden());
}
TEST_F(ImageIO, ReadsIndependentGoldenFile) {
    write(golden());
    const auto image = load_bmp(path());
    EXPECT_EQ(image.width(), 1u);
    EXPECT_EQ(image.height(), 1u);
    EXPECT_EQ(image.at(0, 0), (Pixel{0x11, 0x22, 0x33, 255}));
}
TEST_F(ImageIO, ReadsBothRowOrientationsAndIgnoresPadding) {
    for (bool top_down : {false, true}) {
        auto bytes = golden();
        bytes.resize(54);
        field(bytes, 2, 70);
        field(bytes, 18, 2);
        field(bytes, 22, top_down ? 0xfffffffeu : 2);
        field(bytes, 34, 0); // BI_RGB: biSizeImage разрешён как 0.
        const std::vector<unsigned char> top{0, 0, 255, 0, 255, 0, 0xa5, 0xa5};
        const std::vector<unsigned char> bottom{255, 0, 0, 255, 255, 255, 0x5a, 0x5a};
        const auto& first = top_down ? top : bottom;
        const auto& second = top_down ? bottom : top;
        bytes.insert(bytes.end(), first.begin(), first.end());
        bytes.insert(bytes.end(), second.begin(), second.end());
        write(bytes);
        auto image = load_bmp(path());
        EXPECT_EQ(image.at(0, 0), (Pixel{255, 0, 0, 255}));
        EXPECT_EQ(image.at(1, 0), (Pixel{0, 255, 0, 255}));
        EXPECT_EQ(image.at(0, 1), (Pixel{0, 0, 255, 255}));
        EXPECT_EQ(image.at(1, 1), (Pixel{255, 255, 255, 255}));
    }
}
TEST_F(ImageIO, Reads32BitRgbWithUnusedHighByteAsOpaque) {
    auto bytes = golden();
    bytes[28] = 32;
    bytes[57] = 0; // Обычный BI_RGB с нулевым старшим байтом не прозрачен.
    write(bytes);
    EXPECT_EQ(load_bmp(path()).at(0, 0), (Pixel{0x11, 0x22, 0x33, 255}));
    bytes[57] = 128;
    write(bytes);
    EXPECT_EQ(load_bmp(path()).at(0, 0).a, 255);
}
TEST_F(ImageIO, RoundTripsEveryPaddingRemainderAndAllRows) {
    for (std::uint32_t width = 1; width <= 5; ++width) {
        Image original{width, 3};
        for (std::uint32_t y = 0; y < 3; ++y) {
            for (std::uint32_t x = 0; x < width; ++x) {
                original.at(x, y) = {static_cast<std::uint8_t>(x * 41), static_cast<std::uint8_t>(y * 71),
                                     231, 255};
            }
        }
        save_bmp(original, path());
        auto decoded = load_bmp(path());
        EXPECT_TRUE(std::equal(original.pixels().begin(), original.pixels().end(), decoded.pixels().begin()));
        const auto stride = (width * 3u + 3u) & ~3u;
        EXPECT_EQ(std::filesystem::file_size(path()), 54u + stride * 3u);
        const auto bytes = read();
        for (std::size_t y = 0; y < 3; ++y) {
            for (std::size_t p = width * 3; p < stride; ++p) {
                EXPECT_EQ(bytes[54 + y * stride + p], 0);
            }
        }
    }
}
TEST_F(ImageIO, RejectsEveryTruncatedPrefixWithoutLargeAllocation) {
    const auto reference = golden();
    for (std::size_t size = 0; size < reference.size(); ++size) {
        write(std::vector<unsigned char>(reference.begin(),
                                         reference.begin() + static_cast<std::ptrdiff_t>(size)));
        expect_error(ImageErrorCode::malformed);
    }
}
TEST_F(ImageIO, RejectsBadHeadersAndRanges) {
    for (auto [offset, value] : {std::pair<std::size_t, std::uint32_t>{0, 0},
                                 {6, 1},
                                 {18, 0},
                                 {18, 0xffffffffu},
                                 {22, 0},
                                 {26, (24u << 16u) | 2u},
                                 {10, 0},
                                 {10, 1000},
                                 {2, 57},
                                 {2, 999}}) {
        auto bytes = golden();
        field(bytes, offset, value);
        write(bytes);
        expect_error(ImageErrorCode::malformed);
    }
}
TEST_F(ImageIO, RejectsUnsupportedCompressionDepthAndDib) {
    for (auto [offset, value] :
         {std::pair<std::size_t, std::uint32_t>{14, 12}, {14, 108}, {28, 8}, {30, 1}, {30, 3}}) {
        auto bytes = golden();
        field(bytes, offset, value);
        write(bytes);
        expect_error(ImageErrorCode::unsupported);
    }
}
TEST_F(ImageIO, RejectsHostileDimensionsBeforePixelStorage) {
    for (auto [offset, value] : {std::pair<std::size_t, std::uint32_t>{18, 0x7fffffffu}, {22, 0x80000000u}}) {
        auto bytes = golden();
        field(bytes, offset, value);
        write(bytes);
        expect_error(ImageErrorCode::size_limit);
    }
}
TEST_F(ImageIO, HonorsPixelOffsetAndIgnoresTrailingData) {
    auto bytes = golden();
    bytes.insert(bytes.begin() + 54, 7, 0xaa);
    field(bytes, 10, 61);
    field(bytes, 2, 65);
    bytes.push_back(0xcc);
    write(bytes);
    EXPECT_EQ(load_bmp(path()).at(0, 0), (Pixel{0x11, 0x22, 0x33, 255}));
}
TEST_F(ImageIO, ReportsMissingFilesAndOutputDirectories) {
    try {
        static_cast<void>(load_bmp(path()));
        FAIL();
    } catch (const ImageError& error) {
        EXPECT_EQ(error.code(), ImageErrorCode::io);
    }
    EXPECT_THROW(save_bmp(Image{}, path()), std::invalid_argument);
    try {
        save_bmp(Image{1, 1}, root / "missing" / "file.bmp");
        FAIL();
    } catch (const ImageError& error) {
        EXPECT_EQ(error.code(), ImageErrorCode::io);
    }
}
} // namespace
