#include <particles/image/image_processor.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>
#include <utility>

namespace {
using namespace particles::suik;

TEST(ImageProcessing, BrightnessClampsAndPreservesAlpha) {
    Image image(2, 1, {10, 100, 250, 42});
    adjust_brightness(image, 20);
    EXPECT_EQ(image.at(0, 0), (Pixel{30, 120, 255, 42}));
    adjust_brightness(image, -100);
    EXPECT_EQ(image.at(1, 0), (Pixel{0, 20, 155, 42}));
}

TEST(ImageProcessing, InvalidBrightnessDoesNotModify) {
    Image image(1, 1, {1, 2, 3, 4});
    for (int value : {-256, 256, std::numeric_limits<int>::max(), std::numeric_limits<int>::min()}) {
        EXPECT_THROW(adjust_brightness(image, value), std::invalid_argument);
        EXPECT_EQ(image.at(0, 0), (Pixel{1, 2, 3, 4}));
    }
}

TEST(ImageProcessing, TintRoundsClampsAndPreservesAlpha) {
    Image image(1, 1, {200, 101, 30, 50});
    tint(image, {2, 0.5, 0});
    EXPECT_EQ(image.at(0, 0), (Pixel{255, 51, 0, 50}));
}

TEST(ImageProcessing, InvalidTintDoesNotModify) {
    Image image(1, 1, {1, 2, 3, 4});
    for (double value :
         {-0.1, 16.1, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        for (Tint factors : {Tint{value, 1, 1}, Tint{1, value, 1}, Tint{1, 1, value}}) {
            EXPECT_THROW(tint(image, factors), std::invalid_argument);
            EXPECT_EQ(image.at(0, 0), (Pixel{1, 2, 3, 4}));
        }
    }
}

TEST(ImageProcessing, EmptyImagesStillValidateArguments) {
    Image image;
    EXPECT_NO_THROW(adjust_brightness(image, 10));
    EXPECT_NO_THROW(tint(image, {}));
    EXPECT_NO_THROW(overlay(image, image, 0, 0));
    EXPECT_THROW(adjust_brightness(image, 256), std::invalid_argument);
    EXPECT_THROW(tint(image, {-1, 1, 1}), std::invalid_argument);
    EXPECT_THROW(overlay(image, image, 0, 0, -1), std::invalid_argument);
}

TEST(ImageProcessing, GlobalAndPixelAlphaHaveKnownResults) {
    Image dst(1, 1, {0, 0, 255, 255});
    Image src(1, 1, {255, 0, 0, 255});
    overlay(dst, src, 0, 0, 0.5);
    EXPECT_EQ(dst.at(0, 0), (Pixel{128, 0, 128, 255}));
    dst.fill({0, 0, 255, 255});
    src.fill({255, 0, 0, 128});
    overlay(dst, src, 0, 0);
    EXPECT_EQ(dst.at(0, 0), (Pixel{128, 0, 127, 255}));
    EXPECT_EQ(src.at(0, 0), (Pixel{255, 0, 0, 128}));
}

TEST(ImageProcessing, TransparentDestinationUsesStraightAlpha) {
    Image dst(1, 1, {17, 81, 11, 0});
    Image src(1, 1, {200, 100, 50, 128});
    overlay(dst, src, 0, 0);
    EXPECT_EQ(dst.at(0, 0), (Pixel{200, 100, 50, 128}));
    dst.fill({0, 0, 255, 128});
    src.fill({255, 0, 0, 128});
    overlay(dst, src, 0, 0);
    EXPECT_EQ(dst.at(0, 0), (Pixel{170, 0, 85, 192}));
}

TEST(ImageProcessing, TransparentSourceAndZeroOpacityKeepHiddenRgb) {
    Image dst(1, 1, {1, 2, 3, 0});
    Image src(1, 1, {255, 255, 255, 0});
    overlay(dst, src, 0, 0);
    EXPECT_EQ(dst.at(0, 0), (Pixel{1, 2, 3, 0}));
    src.fill({255, 255, 255, 255});
    overlay(dst, src, 0, 0, 0);
    EXPECT_EQ(dst.at(0, 0), (Pixel{1, 2, 3, 0}));
}

TEST(ImageProcessing, OpaqueSourceReplacesPixel) {
    Image dst(1, 1, {1, 2, 3, 4});
    const Image src(1, 1, {100, 200, 50, 255});
    overlay(dst, src, 0, 0);
    EXPECT_EQ(dst.at(0, 0), src.at(0, 0));
}

TEST(ImageProcessing, ClipsBothAxesAndExtremeOffsets) {
    Image dst(3, 3, {0, 0, 0, 255});
    Image src(2, 2, {100, 100, 100, 255});
    src.at(1, 1) = {200, 0, 0, 255};
    overlay(dst, src, -1, -1);
    EXPECT_EQ(dst.at(0, 0), src.at(1, 1));
    EXPECT_EQ(dst.at(1, 0), (Pixel{0, 0, 0, 255}));
    overlay(dst, src, 2, 2);
    EXPECT_EQ(dst.at(2, 2), src.at(0, 0));
    const Image before(dst);
    for (auto offset : {std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::max(),
                        std::int64_t{-2}, std::int64_t{3}}) {
        overlay(dst, src, offset, 0);
        overlay(dst, src, 0, offset);
    }
    EXPECT_TRUE(std::equal(dst.pixels().begin(), dst.pixels().end(), before.pixels().begin()));
}

TEST(ImageProcessing, SelfOverlayUsesSnapshotInBothDirections) {
    for (std::int64_t offset : {-1, 1}) {
        Image image(5, 3);
        for (std::uint32_t y = 0; y < 3; ++y) {
            for (std::uint32_t x = 0; x < 5; ++x) {
                image.at(x, y) = {static_cast<std::uint8_t>(x * 20 + y), 0, 0, 128};
            }
        }
        const Image source(image);
        Image expected(image);
        overlay(expected, source, offset, offset, 0.75);
        overlay(image, image, offset, offset, 0.75);
        EXPECT_TRUE(std::equal(image.pixels().begin(), image.pixels().end(), expected.pixels().begin()));
    }
}

TEST(ImageProcessing, InvalidOpacityDoesNotModifyEvenWhenOffscreen) {
    Image dst(1, 1, {1, 2, 3, 4});
    const Image src(1, 1);
    for (double value :
         {-0.1, 1.1, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        EXPECT_THROW(overlay(dst, src, 100, 100, value), std::invalid_argument);
        EXPECT_EQ(dst.at(0, 0), (Pixel{1, 2, 3, 4}));
    }
}

TEST(ImageProcessing, BlendingAgreesWithIndependentFloatingPointReference) {
    Image dst(1, 1);
    Image src(1, 1);
    for (int da : {0, 1, 50, 128, 254, 255}) {
        for (int sa : {0, 1, 127, 128, 254, 255}) {
            for (double opacity : {0.0, 0.125, 0.5, 0.75, 1.0}) {
                const Pixel background{13, 91, 233, static_cast<std::uint8_t>(da)};
                const Pixel foreground{221, 130, 9, static_cast<std::uint8_t>(sa)};
                dst.fill(background);
                src.fill(foreground);
                overlay(dst, src, 0, 0, opacity);
                if (sa == 0 || opacity == 0) {
                    EXPECT_EQ(dst.at(0, 0), background);
                    continue;
                }
                const double a = sa / 255.0 * opacity;
                const double b = da / 255.0 * (1 - a);
                const auto actual = dst.at(0, 0);
                // Допуск 1 для значений на границе округления double.
                EXPECT_NEAR(actual.a, std::round((a + b) * 255), 1);
                EXPECT_NEAR(actual.r, std::round((foreground.r * a + background.r * b) / (a + b)), 1);
                EXPECT_NEAR(actual.g, std::round((foreground.g * a + background.g * b) / (a + b)), 1);
                EXPECT_NEAR(actual.b, std::round((foreground.b * a + background.b * b) / (a + b)), 1);
            }
        }
    }
}

Image patterned(std::uint32_t width, std::uint32_t height) {
    Image image(width, height);
    std::uint32_t state = 0x12345678;
    for (auto& pixel : image.pixels()) {
        state = state * 1664525u + 1013904223u;
        pixel = {static_cast<std::uint8_t>(state), static_cast<std::uint8_t>(state >> 8),
                 static_cast<std::uint8_t>(state >> 16), static_cast<std::uint8_t>(state >> 24)};
    }
    return image;
}

void expect_equal(const Image& actual, const Image& expected) {
    ASSERT_EQ(actual.width(), expected.width());
    ASSERT_EQ(actual.height(), expected.height());
    EXPECT_TRUE(std::equal(actual.pixels().begin(), actual.pixels().end(), expected.pixels().begin()));
}

TEST(ParallelImageProcessing, AllOperationsMatchSerialOnOddAndTinyImages) {
    for (std::size_t count : {1u, 2u, 4u, 8u, 16u}) {
        ImageProcessor processor(count);
        EXPECT_EQ(processor.thread_count(), count);
        for (std::uint32_t height : {1u, 3u, 17u, 67u}) {
            const auto original = patterned(103, height);
            const auto layer = patterned(79, height);
            for (int iteration = 0; iteration < 10; ++iteration) {
                auto expected = original;
                auto actual = original;
                const int offset = iteration * 37 - 160;
                adjust_brightness(expected, offset);
                processor.adjust_brightness(actual, offset);
                expect_equal(actual, expected);
                tint(expected, {1.5, 0.25, 1});
                processor.tint(actual, {1.5, 0.25, 1});
                expect_equal(actual, expected);
                const std::int64_t x = iteration * 13 - 60;
                const std::int64_t y = iteration - 5;
                overlay(expected, layer, x, y, 0.37);
                processor.overlay(actual, layer, x, y, 0.37);
                expect_equal(actual, expected);
            }
            expect_equal(layer, patterned(79, height));
        }
    }
}

TEST(ParallelImageProcessing, SelfOverlayMatchesSnapshotWithCrossStripeShift) {
    ImageProcessor processor(8);
    for (std::int64_t offset : {-3, 0, 3}) {
        auto actual = patterned(23, 19);
        auto expected = actual;
        const auto source = actual;
        overlay(expected, source, offset, offset, 0.73);
        processor.overlay(actual, actual, offset, offset, 0.73);
        expect_equal(actual, expected);
    }
}

TEST(ParallelImageProcessing, RejectsInvalidArgumentsAndRemainsUsable) {
    EXPECT_THROW((void)ImageProcessor{0}, std::invalid_argument);
    EXPECT_THROW((void)ImageProcessor{65}, std::invalid_argument);
    EXPECT_THROW((void)ImageProcessor{std::numeric_limits<std::size_t>::max()}, std::invalid_argument);
    ImageProcessor processor(4);
    Image image(1, 1, {12, 34, 56, 78});
    EXPECT_THROW(processor.adjust_brightness(image, 256), std::invalid_argument);
    EXPECT_THROW(processor.tint(image, {1, -1, 1}), std::invalid_argument);
    EXPECT_THROW(processor.overlay(image, image, 0, 0, 2), std::invalid_argument);
    EXPECT_EQ(image.at(0, 0), (Pixel{12, 34, 56, 78}));
    processor.adjust_brightness(image, 1);
    EXPECT_EQ(image.at(0, 0), (Pixel{13, 35, 57, 78}));
}

TEST(ParallelImageProcessing, EmptyAndClippedJobsDoNotBreakPhases) {
    ImageProcessor processor(8);
    Image empty;
    Image image(1, 1, {1, 2, 3, 4});
    for (int i = 0; i < 50; ++i) {
        processor.adjust_brightness(empty, 1);
        processor.tint(empty, {});
        processor.overlay(image, empty, 0, 0);
        processor.overlay(image, image, std::numeric_limits<std::int64_t>::min(), 0);
        processor.overlay(image, image, 0, 0, 0);
        processor.adjust_brightness(image, 0);
    }
    EXPECT_EQ(image.at(0, 0), (Pixel{1, 2, 3, 4}));
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ParallelImageProcessing, MoveTransfersWorkersAndJoinsOldTeam) {
    ImageProcessor first(4);
    ImageProcessor second(std::move(first));
    // Контракт API: moved-from безопасен и сообщает нулевое число потоков.

    EXPECT_EQ(first.thread_count(), 0u);
    EXPECT_EQ(second.thread_count(), 4u);
    Image image(1, 1, {1, 2, 3, 4});
    EXPECT_THROW(first.adjust_brightness(image, 1), std::logic_error);
    EXPECT_THROW(first.tint(image, {}), std::logic_error);
    EXPECT_THROW(first.overlay(image, image, 0, 0), std::logic_error);
    ImageProcessor third(2);
    third = std::move(second);
    // Тот же контракт после перемещающего присваивания.

    EXPECT_EQ(second.thread_count(), 0u);
    third.adjust_brightness(image, 1);
    EXPECT_EQ(image.at(0, 0), (Pixel{2, 3, 4, 4}));
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

TEST(ParallelImageProcessing, IndependentTeamsCanRunConcurrentlyAndShutdown) {
    Image a(31, 17, {1, 2, 3, 4});
    Image b(31, 17, {5, 6, 7, 8});
    {
        std::jthread first([&] {
            for (int cycle = 0; cycle < 10; ++cycle) {
                ImageProcessor processor(4);
                processor.adjust_brightness(a, 1);
            }
        });
        std::jthread second([&] {
            for (int cycle = 0; cycle < 10; ++cycle) {
                ImageProcessor processor(2);
                processor.adjust_brightness(b, 1);
            }
        });
    }
    EXPECT_EQ(a.at(0, 0), (Pixel{11, 12, 13, 4}));
    EXPECT_EQ(b.at(30, 16), (Pixel{15, 16, 17, 8}));
}
} // namespace
