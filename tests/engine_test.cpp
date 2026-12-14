#include <array>
#include <gtest/gtest.h>
#include <limits>
#include <particles/engine.hpp>
#include <utility>

namespace {
using namespace particles;
Particle value() {
    return {{0, 0, 0}, {1, 0, 0}, 2, {1, 1, 1, 1}};
}
TEST(Engine, OwnsPoolAndDistinguishesFullFromError) {
    auto result = Engine::create({1, kDefaultUpdateConfig, UpdateBackend::scalar});
    ASSERT_TRUE(result);
    auto& engine = *result;
    auto born = engine.spawn(value());
    ASSERT_TRUE(born);
    ASSERT_TRUE(*born);
    auto full = engine.spawn(value());
    ASSERT_TRUE(full);
    EXPECT_FALSE(*full);
    auto invalid = value();
    invalid.lifetime = -1;
    auto failed = engine.spawn(invalid);
    ASSERT_FALSE(failed);
    EXPECT_EQ(failed.error().code, ErrorCode::invalid_argument);
    ASSERT_TRUE(engine.update(0.5f));
    EXPECT_FLOAT_EQ(engine.get(**born)->position.x, 0.5f);
    EXPECT_TRUE(engine.kill(**born));
    EXPECT_FALSE(engine.get(**born));
    EXPECT_EQ(engine.capacity(), 1u);
}
TEST(Engine, RejectsInvalidConfigurationAndStepWithoutMutation) {
    auto result = Engine::create({2, kDefaultUpdateConfig, UpdateBackend::scalar});
    ASSERT_TRUE(result);
    auto born = result->spawn(value());
    ASSERT_TRUE(born);
    ASSERT_TRUE(*born);
    auto config = kDefaultUpdateConfig;
    config.drag = -1;
    EXPECT_FALSE(Engine::create({2, config, UpdateBackend::scalar}));
    EXPECT_FALSE(result->configure(config, UpdateBackend::automatic));
    // Намеренно неизвестное значение: проверяем отказ API до изменения состояния.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    EXPECT_FALSE(result->configure(kDefaultUpdateConfig, static_cast<UpdateBackend>(999)));
    EXPECT_EQ(*result->backend(), UpdateBackend::scalar);
    for (float dt :
         {-1.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        const auto step = result->update(dt);
        ASSERT_FALSE(step);
        EXPECT_EQ(step.error().code, ErrorCode::invalid_argument);
    }
    EXPECT_FLOAT_EQ(result->get(**born)->lifetime, 2);
    ASSERT_TRUE(result->configure(kDefaultUpdateConfig, UpdateBackend::automatic));
}
TEST(Engine, TableCursorAndRenderWorkThroughFacade) {
    auto result = Engine::create({8});
    ASSERT_TRUE(result);
    const std::array<Particle, 2> table{value(), value()};
    std::size_t cursor = 0;
    auto spawned = result->spawn_from_table(cursor, table);
    ASSERT_TRUE(spawned);
    ASSERT_TRUE(*spawned);
    EXPECT_EQ(cursor, 1u);
    EXPECT_FALSE(result->spawn_from_table(cursor, {}));
    EXPECT_EQ(cursor, 1u);
    suik::Image canvas(16, 16);
    const auto rendered = result->render(canvas);
    ASSERT_TRUE(rendered);
    EXPECT_EQ(rendered->submitted, 1u);
    RenderConfig bad;
    bad.left = bad.right;
    canvas.fill({1, 2, 3, 4});
    EXPECT_FALSE(result->render(canvas, bad));
    EXPECT_EQ(canvas.at(0, 0), (suik::Pixel{1, 2, 3, 4}));
    result->clear();
    EXPECT_EQ(result->size(), 0u);
}
// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(Engine, MoveTransfersIdentityAndMovedFromIsSafe) {
    auto result = Engine::create({1});
    ASSERT_TRUE(result);
    auto born = result->spawn(value());
    ASSERT_TRUE(born);
    ASSERT_TRUE(*born);
    Engine owner(std::move(*result));
    EXPECT_TRUE(owner.get(**born));
    EXPECT_FALSE(result->get(**born));
    EXPECT_EQ(result->capacity(), 0u);
    EXPECT_EQ(result->size(), 0u);
    EXPECT_FALSE(result->kill(**born));
    result->clear();
    EXPECT_EQ(result->spawn(value()).error().code, ErrorCode::moved_from);
    EXPECT_EQ(result->update(0).error().code, ErrorCode::moved_from);
    EXPECT_EQ(result->configure({}, UpdateBackend::scalar).error().code, ErrorCode::moved_from);
    EXPECT_EQ(result->backend().error().code, ErrorCode::moved_from);
    suik::Image image(1, 1);
    EXPECT_EQ(result->render(image).error().code, ErrorCode::moved_from);
    auto other = Engine::create({1});
    ASSERT_TRUE(other);
    *other = std::move(owner);
    EXPECT_TRUE(other->get(**born));
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(Engine, ImageFailuresUseExpected) {
    EXPECT_EQ(read_image(std::filesystem::path{}).error().code, ErrorCode::io);
    const suik::Image image(1, 1);
    EXPECT_EQ(write_image(image, std::filesystem::path{}).error().code, ErrorCode::io);
}
} // namespace
