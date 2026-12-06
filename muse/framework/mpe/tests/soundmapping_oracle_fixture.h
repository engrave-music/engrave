// SPDX-License-Identifier: GPL-3.0-only
// Generated from main (d6691101b0) reference implementation.
#pragma once

#include <cstdint>
#include <vector>

#include "midi/miditypes.h"
#include "mpe/events.h"

namespace muse::mpe::test {
struct ChannelCallbackEntry {
    midi::channel_t channel = 0;
    midi::Program program;
    bool operator==(const ChannelCallbackEntry &other) const = default;
};

struct StoredChannelEntry {
    mpe::layer_idx_t layer = 0;
    mpe::ArticulationType articulation = mpe::ArticulationType::UNDEFINED;
    midi::channel_t channel = 0;
    midi::Program program;
    bool operator==(const StoredChannelEntry &other) const = default;
};

struct ChannelTraceStep {
    mpe::staff_layer_idx_t staff = 0;
    mpe::voice_layer_idx_t voice = 0;
    mpe::ArticulationType articulation = mpe::ArticulationType::UNDEFINED;
    midi::channel_t expected_channel = 0;
    midi::channel_t expected_channel_count = 0;
    std::vector<ChannelCallbackEntry> expected_callbacks;
    std::vector<StoredChannelEntry> expected_stored;
};

inline const std::vector<ChannelCallbackEntry> &expected_channel_init_callbacks() {
    static const std::vector<ChannelCallbackEntry> k_callbacks = {{0, midi::Program(20, 48)}};
    return k_callbacks;
}

inline const std::vector<StoredChannelEntry> &expected_channel_init_stored() {
    static const std::vector<StoredChannelEntry> k_stored = {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)}};
    return k_stored;
}

inline const std::vector<ChannelTraceStep> &expected_channel_trace_steps() {
    static const std::vector<ChannelTraceStep> k_steps = {
        {0,
         0,
         static_cast<mpe::ArticulationType>(16),
         1,
         2,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)}}},
        {0,
         0,
         static_cast<mpe::ArticulationType>(13),
         1,
         2,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)}}},
        {0,
         0,
         static_cast<mpe::ArticulationType>(17),
         1,
         2,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)}}},
        {0,
         0,
         static_cast<mpe::ArticulationType>(16),
         1,
         2,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)}}},
        {1,
         0,
         static_cast<mpe::ArticulationType>(14),
         2,
         3,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}, {2, midi::Program(20, 48)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(0), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(14), 2, midi::Program(20, 48)}}},
        {1,
         0,
         static_cast<mpe::ArticulationType>(16),
         1,
         3,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}, {2, midi::Program(20, 48)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(0), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(14), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)}}},
        {0,
         0,
         static_cast<mpe::ArticulationType>(14),
         0,
         3,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}, {2, midi::Program(20, 48)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(14), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(0), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(14), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)}}},
        {2,
         1,
         static_cast<mpe::ArticulationType>(64),
         0,
         3,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}, {2, midi::Program(20, 48)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(14), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(0), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(14), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {9, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {9, static_cast<mpe::ArticulationType>(64), 0, midi::Program(20, 48)}}},
        {1,
         0,
         static_cast<mpe::ArticulationType>(61),
         2,
         3,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}, {2, midi::Program(20, 48)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(14), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(0), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(14), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(61), 2, midi::Program(20, 48)},
          {9, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {9, static_cast<mpe::ArticulationType>(64), 0, midi::Program(20, 48)}}},
        {0,
         0,
         static_cast<mpe::ArticulationType>(0),
         0,
         3,
         {{0, midi::Program(20, 48)}, {1, midi::Program(20, 45)}, {2, midi::Program(20, 48)}},
         {{0, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(13), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(14), 0, midi::Program(20, 48)},
          {0, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {0, static_cast<mpe::ArticulationType>(17), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(0), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(14), 2, midi::Program(20, 48)},
          {4, static_cast<mpe::ArticulationType>(16), 1, midi::Program(20, 45)},
          {4, static_cast<mpe::ArticulationType>(61), 2, midi::Program(20, 48)},
          {9, static_cast<mpe::ArticulationType>(0), 0, midi::Program(20, 48)},
          {9, static_cast<mpe::ArticulationType>(64), 0, midi::Program(20, 48)}}},
    };
    return k_steps;
}
} // namespace muse::mpe::test
