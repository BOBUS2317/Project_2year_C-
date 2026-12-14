#pragma once

#include <particles/core/initial_state.hpp>
#include <particles/simulation/update_config.hpp>

namespace particles {

struct EffectPreset {
    EmitterConfig emitter;
    UpdateConfig update;
};

inline constexpr EffectPreset kSmokePreset{
    .emitter = {{0, 0, 0}, {0, 0.6f, 0}, 6.0f, {0.55f, 0.55f, 0.55f, 0.6f}, 0.15f},
    .update = {{0, 0.4f, 0}, 0.8f, {0.3f, 0.3f, 0.3f, 0}},
};
inline constexpr EffectPreset kSparksPreset{
    .emitter = {{0, 0, 0}, {0, 4.0f, 0}, 1.5f, {1, 0.8f, 0.2f, 1}, 3.0f},
    .update = {{0, -9.81f, 0}, 0.05f, {1, 0.1f, 0, 0}},
};

static_assert(is_valid_config(kSmokePreset.emitter) && is_valid_update_config(kSmokePreset.update));
static_assert(is_valid_config(kSparksPreset.emitter) && is_valid_update_config(kSparksPreset.update));
inline constexpr auto kSmokeInitialStates =
    generate_initial_states<kInitialStateCount>(kSmokePreset.emitter, 42u);
inline constexpr auto kSparksInitialStates =
    generate_initial_states<kInitialStateCount>(kSparksPreset.emitter, 17u);

} // namespace particles
