// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/effect.h>
#include <loia/types.h>

#include <engrave/export_warning.h>

namespace mu::engraving::write {

enum class LossyAction : loia::u8 {
    Default,
    Warn,
    Refuse,
};

struct OnLossyFeature {
    struct Request {
        const engrave::ExportWarning *warning = nullptr;
    };

    using Reply = LossyAction;

    static inline Reply default_handle(const Request &) noexcept { return LossyAction::Default; }
};

static_assert(loia::EffectTag<OnLossyFeature>);

} // namespace mu::engraving::write
