#include <particles/image/particle_renderer.hpp>
#include <particles/simulation/effect_presets.hpp>
#include <particles/simulation/particle_system.hpp>

#include <gtest/gtest.h>

#include <limits>

namespace {
using namespace particles;
using suik::Image;
using suik::Pixel;
Particle point(Color color = {1, 0, 0, 1}, Vec3 position = {0, 0, 0}) {
    return {position, {0, 0, 0}, 2, color};
}
RenderConfig view() {
    return {-1.5, 1.5, -1.5, 1.5, 0.5, 1, BlendMode::alpha, {0, 0, 0, 255}};
}

TEST(ParticleRenderer, ProjectsCenterAndPreservesPoolState) {
    ParticlePool pool{1};
    auto handle = pool.spawn(point());
    ASSERT_TRUE(handle);
    Image image{3, 3};
    const auto stats = render_particles(pool, image, view());
    EXPECT_EQ(stats.submitted, 1u);
    EXPECT_EQ(stats.drawn, 1u);
    EXPECT_EQ(stats.culled, 0u);
    EXPECT_EQ(stats.pixel_blends, 1u);
    EXPECT_EQ(image.at(1, 1), (Pixel{255, 0, 0, 255}));
    EXPECT_EQ(image.at(0, 0), (Pixel{0, 0, 0, 255}));
    EXPECT_EQ(pool.get(*handle)->lifetime, 2);
    EXPECT_EQ(pool.get(*handle)->position.x, 0);
    EXPECT_TRUE(pool.validate_invariants());
}
TEST(ParticleRenderer, AlphaMixingUsesDestinationAlphaCorrectly) {
    ParticlePool pool{1};
    ASSERT_TRUE(pool.spawn(point({1, 0, 0, 0.5f})));
    Image image{3, 3};
    auto config = view();
    config.background = {0, 0, 255, 255};
    static_cast<void>(render_particles(pool, image, config));
    EXPECT_EQ(image.at(1, 1), (Pixel{128, 0, 128, 255}));
    config.background = {0, 0, 255, 0};
    static_cast<void>(render_particles(pool, image, config));
    EXPECT_EQ(image.at(1, 1), (Pixel{255, 0, 0, 128}));
}
TEST(ParticleRenderer, AdditiveMixingAccumulatesAndClampsLight) {
    ParticlePool pool{2};
    ASSERT_TRUE(pool.spawn(point({0, 1, 0, 0.5f})));
    Image image{3, 3};
    auto config = view();
    config.blend = BlendMode::additive;
    config.background = {10, 20, 30, 255};
    static_cast<void>(render_particles(pool, image, config));
    EXPECT_EQ(image.at(1, 1), (Pixel{10, 148, 30, 255}));
    ASSERT_TRUE(pool.spawn(point({1, 1, 1, 1})));
    static_cast<void>(render_particles(pool, image, config));
    EXPECT_EQ(image.at(1, 1), (Pixel{255, 255, 255, 255}));
}
TEST(ParticleRenderer, TransparentAndOffscreenParticlesAreCulled) {
    ParticlePool pool{5};
    ASSERT_TRUE(pool.spawn(point({1, 0, 0, 0})));
    ASSERT_TRUE(pool.spawn(point({1, 1, 1, 1}, {100, 0, 0})));
    ASSERT_TRUE(pool.spawn(point({1, 1, 1, 1}, {0, -100, 0})));
    ASSERT_TRUE(pool.spawn(point({1, 1, 1, 1}, {std::numeric_limits<float>::max(), 0, 0})));
    Image image{3, 3};
    const auto stats = render_particles(pool, image, view());
    EXPECT_EQ(stats.submitted, 4u);
    EXPECT_EQ(stats.culled, 4u);
    EXPECT_EQ(stats.pixel_blends, 0u);
    for (auto pixel : image.pixels()) {
        EXPECT_EQ(pixel, (Pixel{0, 0, 0, 255}));
    }
}
TEST(ParticleRenderer, ClipsLargeDisksAndTinyProjectionWithoutIndexOverflow) {
    ParticlePool pool{1};
    ASSERT_TRUE(pool.spawn(point({1, 1, 1, 1}, {1, 0, 0})));
    Image image{3, 3};
    auto config = view();
    config.radius_pixels = 256;
    auto stats = render_particles(pool, image, config);
    EXPECT_EQ(stats.drawn, 1u);
    EXPECT_EQ(stats.pixel_blends, 9u);
    config.left = 0;
    config.right = std::numeric_limits<double>::denorm_min();
    stats = render_particles(pool, image, config);
    EXPECT_EQ(stats.culled, 1u); // Проекция бесконечна; преобразования в индекс нет.
    EXPECT_EQ(stats.pixel_blends, 0u);
}
TEST(ParticleRenderer, InvalidConfigurationIsRejectedBeforeClearingImage) {
    ParticlePool pool{0};
    Image image{3, 3, Pixel{1, 2, 3, 4}};
    const auto reject = [&](RenderConfig config) {
        EXPECT_THROW(static_cast<void>(render_particles(pool, image, config)), std::invalid_argument);
        EXPECT_EQ(image.at(0, 0), (Pixel{1, 2, 3, 4}));
    };
    auto config = view();
    config.left = config.right;
    reject(config);
    config = view();
    config.top = std::numeric_limits<double>::infinity();
    reject(config);
    config = view();
    config.radius_pixels = 0;
    reject(config);
    config = view();
    config.radius_pixels = 257;
    reject(config);
    config = view();
    config.opacity = -1;
    reject(config);
    config = view();
    config.opacity = 2;
    reject(config);
    config = view();
    config.opacity = std::numeric_limits<double>::quiet_NaN();
    reject(config);
    config = view();
    // Намеренно неизвестный enum: renderer обязан отклонить его до очистки кадра.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    config.blend = static_cast<BlendMode>(999);
    reject(config);
    config = view();
    config.left = -std::numeric_limits<double>::max();
    config.right = std::numeric_limits<double>::max();
    reject(config);
    Image empty;
    EXPECT_THROW(static_cast<void>(render_particles(pool, empty)), std::invalid_argument);
}
TEST(ParticleRenderer, EmptyPoolClearsImageAndRepeatedRenderingIsDeterministic) {
    ParticlePool pool{1};
    Image image{3, 3, Pixel{1, 2, 3, 4}};
    const auto empty = render_particles(pool, image, view());
    EXPECT_EQ(empty.submitted, 0u);
    EXPECT_EQ(image.at(0, 0), (Pixel{0, 0, 0, 255}));
    ASSERT_TRUE(pool.spawn(point()));
    static_cast<void>(render_particles(pool, image, view()));
    const auto first = image;
    static_cast<void>(render_particles(pool, image, view()));
    EXPECT_TRUE(std::equal(first.pixels().begin(), first.pixels().end(), image.pixels().begin()));
}
TEST(ParticleRenderer, DrawsTenThousandParticlesAndTailWithoutMutatingMasks) {
    ParticlePool pool{10003};
    for (int i = 0; i < 10003; ++i) {
        ASSERT_TRUE(pool.spawn(point()));
    }
    Image image{3, 3};
    const auto stats = render_particles(pool, image, view());
    EXPECT_EQ(stats.submitted, 10003u);
    EXPECT_EQ(stats.drawn, 10003u);
    EXPECT_EQ(stats.pixel_blends, 10003u);
    EXPECT_EQ(pool.size(), 10003u);
    EXPECT_TRUE(pool.validate_invariants());
}
TEST(ParticleRenderer, ScalarAndAutomaticSystemsRenderIdenticalPixelsForBothPresets) {
    for (const auto& preset : {kSmokePreset, kSparksPreset}) {
        auto table = generate_initial_states<64>(preset.emitter, 99u);
        ParticleSystem scalar{65, preset.update, UpdateBackend::scalar}, automatic{65, preset.update};
        std::size_t a = 0, b = 0;
        for (int i = 0; i < 65; ++i) {
            ASSERT_TRUE(scalar.spawn_from_table(a, table));
            ASSERT_TRUE(automatic.spawn_from_table(b, table));
        }
        for (int i = 0; i < 30; ++i) {
            static_cast<void>(scalar.update(1.0f / 60.0f));
            static_cast<void>(automatic.update(1.0f / 60.0f));
        }
        Image first{128, 96}, second{128, 96};
        const auto reference = render_particles(scalar.pool(), first);
        const auto actual = render_particles(automatic.pool(), second);
        EXPECT_EQ(actual.drawn, reference.drawn);
        EXPECT_EQ(actual.pixel_blends, reference.pixel_blends);
        EXPECT_TRUE(std::equal(first.pixels().begin(), first.pixels().end(), second.pixels().begin()));
    }
}
} // namespace
