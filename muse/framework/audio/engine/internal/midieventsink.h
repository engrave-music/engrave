// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/fn.h>
#include <loia/optional.h>

#include "midi/midievent.h"

namespace muse::audio::engine {
using MidiEventSink = loia::Optional<loia::FnRef<void(const midi::Event &)>>;
} // namespace muse::audio::engine
