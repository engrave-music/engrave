// SPDX-License-Identifier: GPL-3.0-only
export module engrave.iex.effects;

import loia.core;
import engrave;

export namespace mu::iex {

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
