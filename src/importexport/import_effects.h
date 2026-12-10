// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <loia/effect.h>
#include <loia/str_view.h>
#include <loia/types.h>

#include <engrave/error.h>

namespace mu::iex {

enum class ImportRecovery : loia::u8 {
    Skip,
    Abort,
};

struct OnImportDiagnostic {
    struct Request {
        engrave::Severity severity = engrave::Severity::WARNING;
        loia::StrView detail;
    };

    using Reply = ImportRecovery;

    static inline Reply default_handle(const Request &) noexcept { return ImportRecovery::Skip; }
};

static_assert(loia::EffectTag<OnImportDiagnostic>);

} // namespace mu::iex
