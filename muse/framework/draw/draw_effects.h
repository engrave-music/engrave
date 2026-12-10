// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/effect.h>
#include <loia/optional.h>
#include <loia/str_view.h>

#include "types/font.h"
#include "types/fontstypes.h"

namespace muse::draw {

struct OnMissingFont {
    struct Request {
        loia::StrView family;
        Font::Type type = Font::Type::UNDEFINED;
        bool bold = false;
        bool italic = false;
    };

    using Reply = loia::Optional<FontData>;

    static inline Reply default_handle(const Request &) noexcept { return loia::nullopt; }
};

static_assert(loia::EffectTag<OnMissingFont>);

} // namespace muse::draw
