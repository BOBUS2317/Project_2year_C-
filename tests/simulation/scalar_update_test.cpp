#include <particles/simulation/effect_presets.hpp>
#include <particles/simulation/particle_system.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>
#include <type_traits>

namespace {

using namespace particles;
static_assert(is_valid_update_config(kDefaultUpdateConfig));
static_assert(!is_valid_update_config(UpdateConfig{{0, 0, 0}, -1, {0, 0, 0, 0}}));
static_assert(!std::is_copy_constructible_v<ParticleSystem>);
static_assert(std::same_as<decltype(std::declval<ParticleSystem&>().pool()), const ParticlePool&>);

Particle initial(float life = 2.0f) {
    return {{1, 2, 3}, {2, -4, 6}, life, {0.8f, 0.4f, 0.2f, 1}};
}

TEST(ScalarUpdate, InertialStepMovesAllCoordinatesAndFadesFromBirthState) {
    ParticleSystem system{1};
    const auto handle = system.spawn(initial());
    ASSERT_TRUE(handle);
    auto stats = system.update_scalar(0.5f);
    auto state = system.get(*handle);
    ASSERT_TRUE(state);
    EXPECT_EQ(state->position.x, 2.0f);
    EXPECT_EQ(state->position.y, 0.0f);
    EXPECT_EQ(state->position.z, 6.0f);
    EXPECT_EQ(state->velocity.x, 2.0f);
    EXPECT_EQ(state->lifetime, 1.5f);
    EXPECT_FLOAT_EQ(state->color.r, 0.6f);
    EXPECT_FLOAT_EQ(state->color.g, 0.3f);
    EXPECT_FLOAT_EQ(state->color.b, 0.15f);
    EXPECT_EQ(state->color.a, 0.75f);
    EXPECT_EQ(stats.updated, 1u);
    EXPECT_EQ(stats.expired, 0u);
    EXPECT_EQ(stats.numerical_failures, 0u);
    stats = system.update_scalar(0.5f);
    state = system.get(*handle);
    ASSERT_TRUE(state);
    EXPECT_EQ(state->position.x, 3.0f);
    EXPECT_EQ(state->lifetime, 1.0f);
    EXPECT_EQ(state->color.a, 0.5f); // Не умножаем затухание повторно.
    EXPECT_EQ(system.pool().block(0).initial_color_a[0], 1.0f);
    EXPECT_EQ(system.pool().block(0).initial_lifetime[0], 2.0f);
    EXPECT_TRUE(system.pool().validate_invariants());
}

TEST(ScalarUpdate, AccelerationAndDragUseNewVelocityForPosition) {
    ParticleSystem system{1, UpdateConfig{{2, -4, 0}, 2, {0, 0, 0, 0}}};
    const auto handle = system.spawn(Particle{{0, 0, 0}, {2, 0, 1}, 3, {1, 1, 1, 1}});
    ASSERT_TRUE(handle);
    static_cast<void>(system.update_scalar(0.5f));
    const auto state = system.get(*handle);
    ASSERT_TRUE(state);
    EXPECT_EQ(state->velocity.x, 1.5f); // (2 + 2*0.5)/(1 + 2*0.5).
    EXPECT_EQ(state->velocity.y, -1.0f);
    EXPECT_EQ(state->velocity.z, 0.5f);
    EXPECT_EQ(state->position.x, 0.75f);
    EXPECT_EQ(state->position.y, -0.5f);
    EXPECT_EQ(state->position.z, 0.25f);
}

TEST(ScalarUpdate, ColorCanInterpolateTowardAnyValidEndpoint) {
    ParticleSystem system{1, UpdateConfig{{0, 0, 0}, 0, {1, 0.2f, 0.8f, 0.4f}}};
    const auto handle = system.spawn(Particle{{0, 0, 0}, {0, 0, 0}, 2, {0, 0.6f, 0, 1}});
    ASSERT_TRUE(handle);
    static_cast<void>(system.update_scalar(1));
    const auto value = system.get(*handle);
    ASSERT_TRUE(value);
    EXPECT_EQ(value->color.r, 0.5f);
    EXPECT_FLOAT_EQ(value->color.g, 0.4f);
    EXPECT_FLOAT_EQ(value->color.b, 0.4f);
    EXPECT_FLOAT_EQ(value->color.a, 0.7f);
}

TEST(ScalarUpdate, ZeroTimeIsExactNoOp) {
    ParticleSystem system{1};
    const auto handle = system.spawn(initial());
    ASSERT_TRUE(handle);
    const auto before = *system.get(*handle);
    for (float dt : {0.0f, -0.0f}) {
        const auto stats = system.update_scalar(dt);
        EXPECT_EQ(stats.updated, 0u);
        EXPECT_EQ(stats.expired, 0u);
        const auto after = *system.get(*handle);
        EXPECT_EQ(after.position.x, before.position.x);
        EXPECT_EQ(after.lifetime, before.lifetime);
        EXPECT_EQ(after.color.a, before.color.a);
        EXPECT_TRUE(system.pool().validate_invariants());
    }
}

TEST(ScalarUpdate, InvalidTimeStepsDoNotChangeStateEvenForEmptySystem) {
    ParticleSystem system{1};
    const auto handle = system.spawn(initial());
    ASSERT_TRUE(handle);
    ParticleSystem empty{0};
    for (float dt : {-1.0f, std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                     std::numeric_limits<float>::quiet_NaN()}) {
        EXPECT_THROW(static_cast<void>(system.update_scalar(dt)), std::invalid_argument);
        EXPECT_THROW(static_cast<void>(empty.update_scalar(dt)), std::invalid_argument);
        EXPECT_EQ(system.get(*handle)->lifetime, 2.0f);
        EXPECT_EQ(system.get(*handle)->position.x, 1.0f);
    }
}

TEST(ScalarUpdate, InvalidConfigurationIsRejectedBeforeReplacingCurrentRules) {
    ParticleSystem system{1};
    auto bad = kDefaultUpdateConfig;
    bad.drag = -0.1f;
    EXPECT_THROW((ParticleSystem{1, bad}), std::invalid_argument);
    EXPECT_THROW(system.set_update_config(bad), std::invalid_argument);
    EXPECT_EQ(system.update_config().drag, 0.0f);
    bad = kDefaultUpdateConfig;
    bad.acceleration.x = std::numeric_limits<float>::quiet_NaN();
    EXPECT_THROW(system.set_update_config(bad), std::invalid_argument);
    bad = kDefaultUpdateConfig;
    bad.end_color.a = 1.01f;
    EXPECT_THROW(system.set_update_config(bad), std::invalid_argument);
}

TEST(ScalarUpdate, OversizedStepStopsAtDeathAndReturnsSlotToPool) {
    ParticleSystem system{1};
    const auto old = system.spawn(Particle{{0, 0, 0}, {4, 0, 0}, 0.25f, {1, 1, 1, 1}});
    ASSERT_TRUE(old);
    const auto stats = system.update_scalar(1);
    EXPECT_EQ(stats.updated, 1u);
    EXPECT_EQ(stats.expired, 1u);
    EXPECT_EQ(stats.numerical_failures, 0u);
    EXPECT_FALSE(system.get(*old));
    EXPECT_EQ(system.pool().block(0).position_x[0], 1.0f); // Только 0.25 с движения.
    EXPECT_EQ(system.pool().block(0).lifetime[0], 0.0f);
    EXPECT_EQ(system.pool().block(0).color_a[0], 0.0f);
    EXPECT_EQ(system.pool().active_block_count(), 0u);
    EXPECT_EQ(system.pool().available(), 1u);
    const auto next = system.spawn(initial());
    ASSERT_TRUE(next);
    EXPECT_NE(old->generation, next->generation);
    EXPECT_FALSE(system.kill(*old));
    EXPECT_TRUE(system.pool().validate_invariants());
}

TEST(ScalarUpdate, RemovingCurrentActiveBlockDoesNotSkipFollowingBlocks) {
    ParticleSystem system{19};
    for (std::size_t i = 0; i < 19; ++i) {
        ASSERT_TRUE(system.spawn(initial(i >= 8 && i < 16 ? 1.0f : 0.1f)));
    }
    auto stats = system.update_scalar(0.2f);
    EXPECT_EQ(stats.updated, 19u);
    EXPECT_EQ(stats.expired, 11u);
    EXPECT_EQ(system.size(), 8u);
    EXPECT_EQ(system.pool().active_block_count(), 1u);
    EXPECT_TRUE(system.pool().validate_invariants());
    stats = system.update_scalar(10);
    EXPECT_EQ(stats.updated, 8u);
    EXPECT_EQ(stats.expired, 8u);
    EXPECT_EQ(system.size(), 0u);
    EXPECT_TRUE(system.pool().validate_invariants());
}

TEST(ScalarUpdate, DeadAndInvalidTailLanesAreNotModified) {
    ParticleSystem system{10};
    std::array<ParticleHandle, 9> handles{};
    for (auto& handle : handles) {
        const auto born = system.spawn(initial());
        ASSERT_TRUE(born);
        handle = *born;
    }
    EXPECT_TRUE(system.kill(handles[3]));
    std::array<std::array<BlockArray, 16>, 2> before{};
    for (std::size_t b = 0; b < 2; ++b) {
        std::size_t field = 0;
        for_each_block_field(system.pool().block(b), [&](const BlockField&, const BlockArray& values) {
            before[b][field++] = values;
        });
    }
    static_cast<void>(system.update_scalar(0.25f));
    for (std::size_t b = 0; b < 2; ++b) {
        std::size_t field = 0;
        for_each_block_field(system.pool().block(b), [&](const BlockField&, const BlockArray& values) {
            for (std::size_t lane = 0; lane < kParticleLanes; ++lane) {
                if ((b == 0 && lane == 3) || (b == 1 && lane != 0)) {
                    EXPECT_EQ(values[lane], before[b][field][lane]);
                }
            }
            ++field;
        });
    }
    EXPECT_TRUE(system.pool().validate_invariants());
}

TEST(ScalarUpdate, UnrepresentableMotionIsRemovedAndReportedWithoutPublishingInfinity) {
    ParticleSystem system{2};
    constexpr float max = std::numeric_limits<float>::max();
    const auto bad = system.spawn(Particle{{max, 0, 0}, {max, 0, 0}, 2, {1, 1, 1, 1}});
    const auto good = system.spawn(initial());
    ASSERT_TRUE(bad && good);
    const auto stats = system.update_scalar(1);
    EXPECT_EQ(stats.updated, 2u);
    EXPECT_EQ(stats.numerical_failures, 1u);
    EXPECT_EQ(stats.expired, 0u);
    EXPECT_FALSE(system.get(*bad));
    EXPECT_TRUE(system.get(*good));
    EXPECT_TRUE(std::isfinite(system.pool().block(0).position_x[0]));
    EXPECT_EQ(system.pool().block(0).position_x[0], max);
    EXPECT_TRUE(system.pool().validate_invariants());
}

TEST(ScalarUpdate, SmokeAndSparksUseSameSystemWithIndependentRules) {
    ParticleSystem smoke{8, kSmokePreset.update};
    ParticleSystem sparks{8, kSparksPreset.update};
    std::size_t a = 0;
    std::size_t b = 0;
    const auto smoke_handle = smoke.spawn_from_table(a, kSmokeInitialStates);
    const auto spark_handle = sparks.spawn_from_table(b, kSparksInitialStates);
    ASSERT_TRUE(smoke_handle && spark_handle);
    for (int step = 0; step < 10; ++step) {
        static_cast<void>(smoke.update_scalar(0.1f));
        static_cast<void>(sparks.update_scalar(0.1f));
    }
    const auto mist = smoke.get(*smoke_handle);
    const auto spark = sparks.get(*spark_handle);
    ASSERT_TRUE(mist && spark);
    EXPECT_GT(mist->velocity.y, 0);
    EXPECT_LT(spark->velocity.y, 0);
    EXPECT_LT(mist->color.a, kSmokePreset.emitter.color.a);
    EXPECT_LT(spark->color.a, kSparksPreset.emitter.color.a);
    EXPECT_EQ(smoke.update_config().acceleration.y, 0.4f);
    EXPECT_EQ(sparks.update_config().acceleration.y, -9.81f);
    EXPECT_TRUE(smoke.pool().validate_invariants());
    EXPECT_TRUE(sparks.pool().validate_invariants());
}

TEST(ScalarUpdate, RulesCanChangeWithoutRestartingParticleLifetime) {
    ParticleSystem system{1};
    const auto handle = system.spawn(Particle{{0, 0, 0}, {0, 0, 0}, 2, {1, 1, 1, 1}});
    ASSERT_TRUE(handle);
    static_cast<void>(system.update_scalar(0.5f));
    system.set_update_config(UpdateConfig{{0, 4, 0}, 0, {0, 0, 0, 0}});
    static_cast<void>(system.update_scalar(0.5f));
    const auto value = system.get(*handle);
    ASSERT_TRUE(value);
    EXPECT_EQ(value->lifetime, 1.0f);
    EXPECT_EQ(value->velocity.y, 2.0f);
    EXPECT_EQ(value->position.y, 1.0f);
    EXPECT_EQ(value->color.a, 0.5f);
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(ScalarUpdate, MovedSystemPreservesHandleAndRules) {
    ParticleSystem original{1, kSmokePreset.update};
    const auto handle = original.spawn(initial());
    ASSERT_TRUE(handle);
    ParticleSystem moved{std::move(original)};
    EXPECT_EQ(original.update_scalar(0.1f).updated, 0u);
    EXPECT_FALSE(original.get(*handle));
    EXPECT_EQ(moved.update_scalar(0.1f).updated, 1u);
    EXPECT_TRUE(moved.get(*handle));
    EXPECT_EQ(moved.update_config().drag, kSmokePreset.update.drag);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)

} // namespace
