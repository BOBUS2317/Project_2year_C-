#include <particles/core/concepts.hpp>
#include <particles/core/config.hpp>

#include <gtest/gtest.h>

#include <string>
#include <type_traits>

namespace {

using particles::Color;
using particles::Particle;
using particles::PODParticle;
using particles::Vec3;

static_assert(std::is_trivial_v<Vec3> && std::is_standard_layout_v<Vec3>);
static_assert(std::is_trivial_v<Color> && std::is_standard_layout_v<Color>);
static_assert(PODParticle<Particle>);
static_assert(!PODParticle<int>);
static_assert(!PODParticle<Vec3>);
static_assert(!PODParticle<Particle*>);

struct NamedParticle {
    Vec3 position;
    Vec3 velocity;
    float lifetime;
    Color color;
    std::string name;
};
static_assert(!PODParticle<NamedParticle>);

struct ConstructedParticle {
    Vec3 position;
    Vec3 velocity;
    float lifetime;
    Color color;

    ConstructedParticle() : position{}, velocity{}, lifetime{}, color{} {}
};
static_assert(!PODParticle<ConstructedParticle>);

struct VirtualParticle {
    Vec3 position;
    Vec3 velocity;
    float lifetime;
    Color color;

    virtual ~VirtualParticle() = default;
};
static_assert(!PODParticle<VirtualParticle>);

struct WrongLifetimeParticle {
    Vec3 position;
    Vec3 velocity;
    double lifetime;
    Color color;
};
static_assert(!PODParticle<WrongLifetimeParticle>);

// Проверяем не только выражение Concept, но и применение к шаблону.
template <PODParticle T> constexpr T make_particle(const particles::EmitterConfig& config) {
    return T{config.position, config.velocity, config.lifetime, config.color};
}

constexpr auto kParticle = make_particle<Particle>(particles::kDefaultConfig);
static_assert(kParticle.velocity.y == 1.0f);
static_assert(kParticle.lifetime == 5.0f);
static_assert(kParticle.color.a == 1.0f);

TEST(Particle, ValueInitializationProducesZeroState) {
    const Particle particle{};
    EXPECT_FLOAT_EQ(particle.position.x, 0.0f);
    EXPECT_FLOAT_EQ(particle.position.y, 0.0f);
    EXPECT_FLOAT_EQ(particle.position.z, 0.0f);
    EXPECT_FLOAT_EQ(particle.velocity.x, 0.0f);
    EXPECT_FLOAT_EQ(particle.velocity.y, 0.0f);
    EXPECT_FLOAT_EQ(particle.velocity.z, 0.0f);
    EXPECT_FLOAT_EQ(particle.lifetime, 0.0f);
    EXPECT_FLOAT_EQ(particle.color.r, 0.0f);
    EXPECT_FLOAT_EQ(particle.color.g, 0.0f);
    EXPECT_FLOAT_EQ(particle.color.b, 0.0f);
    EXPECT_FLOAT_EQ(particle.color.a, 0.0f);
}

} // namespace
