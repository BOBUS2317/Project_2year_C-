#include <particles/core/initial_state.hpp>

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>

namespace {

using namespace particles;

constexpr EmitterConfig kExactConfig{
    .position = {2.0f, -3.0f, 4.0f},
    .velocity = {-1.0f, 2.0f, 3.0f},
    .lifetime = 7.0f,
    .color = {0.0f, 0.25f, 0.75f, 1.0f},
    .velocity_spread = 0.0f,
};
constexpr auto kExactStates = generate_initial_states<3>(kExactConfig, 0u);
static_assert(kExactStates[2].position.y == -3.0f);
static_assert(kExactStates[0].velocity.x == -1.0f);
static_assert(kExactStates[1].lifetime == 7.0f);
static_assert(kExactStates[2].color.g == 0.25f);
static_assert(generate_initial_states<0>(kDefaultConfig).empty());
static_assert(kInitialStates.size() == 256);
static_assert(is_valid_config(kExactConfig));

// Проверяем одинаковые данные в constexpr- и runtime-контекстах.
TEST(InitialState, RuntimeMatchesCompileTimeForEveryField) {
    auto config = kDefaultConfig;
    const auto actual = generate_initial_states<256>(config);
    for (std::size_t i = 0; i < actual.size(); ++i) {
        SCOPED_TRACE(i);
        const auto& a = actual[i];
        const auto& b = kInitialStates[i];
        EXPECT_EQ(a.position.x, b.position.x);
        EXPECT_EQ(a.position.y, b.position.y);
        EXPECT_EQ(a.position.z, b.position.z);
        EXPECT_EQ(a.velocity.x, b.velocity.x);
        EXPECT_EQ(a.velocity.y, b.velocity.y);
        EXPECT_EQ(a.velocity.z, b.velocity.z);
        EXPECT_EQ(a.lifetime, b.lifetime);
        EXPECT_EQ(a.color.r, b.color.r);
        EXPECT_EQ(a.color.g, b.color.g);
        EXPECT_EQ(a.color.b, b.color.b);
        EXPECT_EQ(a.color.a, b.color.a);
    }
}

TEST(InitialState, SpreadBoundsAndSeeds) {
    const auto first = generate_initial_states<17>(kDefaultConfig, 0u);
    const auto second = generate_initial_states<17>(kDefaultConfig, 1u);
    bool different = false;
    for (std::size_t i = 0; i < first.size(); ++i) {
        const auto& velocity = first[i].velocity;
        EXPECT_GE(velocity.x, -0.25f);
        EXPECT_LE(velocity.x, 0.25f);
        EXPECT_GE(velocity.y, 0.75f);
        EXPECT_LE(velocity.y, 1.25f);
        EXPECT_GE(velocity.z, -0.25f);
        EXPECT_LE(velocity.z, 0.25f);
        different = different || velocity.x != second[i].velocity.x;
    }
    EXPECT_TRUE(different);
}

TEST(InitialState, RejectsInvalidConfigurationEvenForEmptyArray) {
    const auto rejects = [](const EmitterConfig& config) {
        EXPECT_FALSE(is_valid_config(config));
        EXPECT_THROW((generate_initial_states<1>(config)), std::invalid_argument);
        EXPECT_THROW((generate_initial_states<0>(config)), std::invalid_argument);
    };
    auto config = kDefaultConfig;
    config.lifetime = 0.0f;
    rejects(config);
    config.lifetime = -1.0f;
    rejects(config);
    config = kDefaultConfig;
    config.color.a = 1.01f;
    rejects(config);
    config.color.a = -0.01f;
    rejects(config);
    config = kDefaultConfig;
    config.velocity_spread = -0.1f;
    rejects(config);
    config = kDefaultConfig;
    config.position.x = std::numeric_limits<float>::infinity();
    rejects(config);
    config = kDefaultConfig;
    config.velocity.y = std::numeric_limits<float>::quiet_NaN();
    rejects(config);
    config = kDefaultConfig;
    config.velocity_spread = std::numeric_limits<float>::max();
    config.velocity.x = std::numeric_limits<float>::max();
    rejects(config);
}

TEST(InitialState, ZeroSpreadPreservesAllVelocityComponents) {
    const auto states = generate_initial_states<3>(kExactConfig, 123u);
    for (const auto& particle : states) {
        EXPECT_EQ(particle.velocity.x, -1.0f);
        EXPECT_EQ(particle.velocity.y, 2.0f);
        EXPECT_EQ(particle.velocity.z, 3.0f);
    }
}

} // namespace
