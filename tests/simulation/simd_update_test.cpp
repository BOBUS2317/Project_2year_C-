#include <particles/simulation/effect_presets.hpp>
#include <particles/simulation/particle_system.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <limits>
#include <random>

namespace {
using namespace particles;

void same_block(const ParticleBlock& expected, const ParticleBlock& actual) {
    EXPECT_EQ(actual.valid_mask, expected.valid_mask);
    EXPECT_EQ(actual.alive_mask, expected.alive_mask);
    std::apply(
        [&](const auto&... field) {
            const auto compare = [&](const BlockField& entry) {
                for (std::size_t i = 0; i < kParticleLanes; ++i) {
                    EXPECT_EQ(std::bit_cast<std::uint32_t>((actual.*entry.member)[i]),
                              std::bit_cast<std::uint32_t>((expected.*entry.member)[i]))
                        << entry.name << " lane=" << i;
                }
            };
            (compare(field), ...);
        },
        kBlockFields);
}

void compare_step(const ParticleBlock& input, const UpdateConfig& config, float dt) {
    auto block = input;
    auto expected = block;
    const auto scalar = detail::update_scalar_block(expected, config, dt);
    const auto vector = detail::block_updater(UpdateBackend::avx2)(block, config, dt);
    EXPECT_EQ(vector.survivors, scalar.survivors);
    EXPECT_EQ(vector.expired, scalar.expired);
    EXPECT_EQ(vector.numerical_failures, scalar.numerical_failures);
    same_block(expected, block);
}

Particle sample(float life = 2.0f) {
    return {{1, -2, 3}, {-4, 5, -6}, life, {0.25f, 0.5f, 0.75f, 1}};
}

TEST(UpdateBackend, RequiresBothProcessorAndOperatingSystemSupport) {
    EXPECT_TRUE(detail::can_use_avx2({true, true, true, true, 6}));
    EXPECT_TRUE(detail::can_use_avx2({true, true, true, true, 0xff}));
    EXPECT_FALSE(detail::can_use_avx2({false, true, true, true, 6}));
    EXPECT_FALSE(detail::can_use_avx2({true, false, true, true, 6}));
    EXPECT_FALSE(detail::can_use_avx2({true, true, false, true, 6}));
    EXPECT_FALSE(detail::can_use_avx2({true, true, true, false, 6}));
    for (std::uint64_t state : {0u, 2u, 4u}) {
        EXPECT_FALSE(detail::can_use_avx2({true, true, true, true, state}));
    }
}

TEST(UpdateBackend, AutomaticSelectionAndUnavailableRequests) {
    const auto expected = avx2_available() ? UpdateBackend::avx2 : UpdateBackend::scalar;
    EXPECT_EQ(select_backend(UpdateBackend::automatic), expected);
    ParticleSystem system{1};
    EXPECT_EQ(system.backend(), expected);
    system.set_backend(UpdateBackend::scalar);
    EXPECT_EQ(system.backend(), UpdateBackend::scalar);
    if (avx2_available()) {
        system.set_backend(UpdateBackend::avx2);
        EXPECT_EQ(system.backend(), UpdateBackend::avx2);
    } else {
        EXPECT_THROW(system.set_backend(UpdateBackend::avx2), std::invalid_argument);
        EXPECT_EQ(system.backend(), UpdateBackend::scalar);
        EXPECT_THROW((ParticleSystem{0, kDefaultUpdateConfig, UpdateBackend::avx2}), std::invalid_argument);
    }
    const auto old = system.backend();
    EXPECT_THROW(system.set_backend(static_cast<UpdateBackend>(999)), std::invalid_argument);
    EXPECT_EQ(system.backend(), old);
    EXPECT_THROW(static_cast<void>(select_backend(static_cast<UpdateBackend>(999))), std::invalid_argument);
}

TEST(SimdUpdate, EveryMaskAndTailPreservesInactiveFieldsExactly) {
    if (!avx2_available()) {
        GTEST_SKIP() << "AVX2 unavailable";
    }
    for (std::size_t lanes = 0; lanes <= kParticleLanes; ++lanes) {
        for (unsigned mask = 0; mask <= 255; ++mask) {
            auto block = make_particle_block(lanes);
            for_each_block_field(block, [](const auto&, auto& values) {
                values.fill(std::numeric_limits<float>::quiet_NaN());
            });
            set_alive_mask(block, static_cast<LaneMask>(mask));
            for (std::size_t i = 0; i < lanes; ++i) {
                if (lane_alive(block, i)) {
                    store_particle(block, i, sample());
                }
            }
            compare_step(block, kSparksPreset.update, 0.2f);
        }
    }
}

TEST(SimdUpdate, RandomFullBlocksMatchAllFieldsBitForBit) {
    if (!avx2_available()) {
        GTEST_SKIP() << "AVX2 unavailable";
    }
    std::mt19937 engine{12345};
    std::uniform_real_distribution<float> motion{-10000, 10000};
    std::uniform_real_distribution<float> life{0.001f, 10};
    std::uniform_real_distribution<float> unit{0, 1};
    std::uniform_real_distribution<float> time{0, 12};
    for (int iteration = 0; iteration < 1000; ++iteration) {
        auto block = make_particle_block();
        for (std::size_t i = 0; i < kParticleLanes; ++i) {
            store_particle(block, i,
                           Particle{{motion(engine), motion(engine), motion(engine)},
                                    {motion(engine), motion(engine), motion(engine)},
                                    life(engine),
                                    {unit(engine), unit(engine), unit(engine), unit(engine)}});
        }
        set_alive_mask(block, 255);
        const UpdateConfig config{{motion(engine), motion(engine), motion(engine)},
                                  unit(engine) * 10,
                                  {unit(engine), unit(engine), unit(engine), unit(engine)}};
        compare_step(block, config, time(engine));
    }
}

TEST(SimdUpdate, NumericalFailureInEitherHalfPreservesUncommittedCoordinates) {
    if (!avx2_available()) {
        GTEST_SKIP() << "AVX2 unavailable";
    }
    for (std::size_t bad_lane = 0; bad_lane < kParticleLanes; ++bad_lane) {
        auto block = make_particle_block();
        for (std::size_t i = 0; i < kParticleLanes; ++i) {
            store_particle(block, i, sample(i % 2 == 0 ? 0.25f : 2.0f));
        }
        block.position_x[bad_lane] = std::numeric_limits<float>::max();
        block.velocity_x[bad_lane] = std::numeric_limits<float>::max();
        block.lifetime[bad_lane] = block.initial_lifetime[bad_lane] = 2;
        set_alive_mask(block, 255);
        compare_step(block, kDefaultUpdateConfig, 1.0f);
    }
}

TEST(SimdUpdate, ExtremeFiniteInputsSubnormalsAndZeroSteps) {
    if (!avx2_available()) {
        GTEST_SKIP() << "AVX2 unavailable";
    }
    const auto max = std::numeric_limits<float>::max();
    const auto tiny = std::numeric_limits<float>::denorm_min();
    for (float dt : {0.0f, -0.0f, tiny, 0.125f, max}) {
        auto block = make_particle_block();
        for (std::size_t i = 0; i < kParticleLanes; ++i) {
            store_particle(block, i, sample(i % 2 == 0 ? tiny : max));
        }
        set_alive_mask(block, 255);
        compare_step(block, UpdateConfig{{max, -max, 0}, max, {0, 1, 0, 1}}, dt);
    }
}

TEST(SimdUpdate, PublicSystemsKeepPoolAndHandlesConsistentAcrossManyFrames) {
    if (!avx2_available()) {
        GTEST_SKIP() << "AVX2 unavailable";
    }
    for (const auto& preset : {kSmokePreset, kSparksPreset}) {
        const auto table = generate_initial_states<64>(preset.emitter, 19u);
        ParticleSystem scalar{65, preset.update, UpdateBackend::scalar};
        ParticleSystem simd{65, preset.update, UpdateBackend::avx2};
        std::size_t a = 0, b = 0;
        for (int i = 0; i < 65; ++i) {
            ASSERT_TRUE(scalar.spawn_from_table(a, table));
            ASSERT_TRUE(simd.spawn_from_table(b, table));
        }
        for (int frame = 0; frame < 250; ++frame) {
            const auto reference = scalar.update(0.03f);
            const auto actual = simd.update(0.03f);
            ASSERT_EQ(actual.updated, reference.updated);
            ASSERT_EQ(actual.expired, reference.expired);
            ASSERT_EQ(actual.numerical_failures, reference.numerical_failures);
            ASSERT_EQ(simd.size(), scalar.size());
            for (std::size_t i = 0; i < scalar.pool().block_count(); ++i) {
                same_block(scalar.pool().block(i), simd.pool().block(i));
            }
            ASSERT_TRUE(simd.pool().validate_invariants());
        }
    }
}

TEST(SimdUpdate, TenThousandParticlesPlusTailUseOneUniversalSystem) {
    ParticleSystem scalar{10003, kSparksPreset.update, UpdateBackend::scalar};
    ParticleSystem automatic{10003, kSparksPreset.update};
    std::size_t a = 0, b = 0;
    for (int i = 0; i < 10003; ++i) {
        ASSERT_TRUE(scalar.spawn_from_table(a, kSparksInitialStates));
        ASSERT_TRUE(automatic.spawn_from_table(b, kSparksInitialStates));
    }
    for (int step = 0; step < 3; ++step) {
        const auto reference = scalar.update(0.1f);
        const auto actual = automatic.update(0.1f);
        ASSERT_EQ(actual.updated, reference.updated);
        ASSERT_EQ(actual.updated, 10003u);
        for (std::size_t i = 0; i < scalar.pool().block_count(); ++i) {
            same_block(scalar.pool().block(i), automatic.pool().block(i));
        }
    }
    EXPECT_TRUE(automatic.pool().validate_invariants());
}

// Проверяем контракт владения, включая допустимые операции после move.
// NOLINTBEGIN(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
TEST(SimdUpdate, InvalidTimeAndBackendSwitchDoNotChangeParticleState) {
    ParticleSystem system{8};
    const auto first = system.spawn(sample());
    ASSERT_TRUE(first);
    for (float dt :
         {-1.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        EXPECT_THROW(static_cast<void>(system.update(dt)), std::invalid_argument);
        EXPECT_EQ(system.get(*first)->position.x, 1);
    }
    system.set_backend(UpdateBackend::scalar);
    EXPECT_EQ(system.get(*first)->lifetime, 2);
    system.set_backend(UpdateBackend::automatic);
    ParticleSystem moved{std::move(system)};
    EXPECT_EQ(moved.backend(), select_backend(UpdateBackend::automatic));
    EXPECT_EQ(moved.update(0).updated, 0u);
    EXPECT_EQ(system.update(1).updated, 0u);
    EXPECT_EQ(moved.update(0.5f).updated, 1u);
    EXPECT_EQ(moved.get(*first)->lifetime, 1.5f);
}
// NOLINTEND(bugprone-use-after-move,clang-analyzer-cplusplus.Move)
} // namespace
