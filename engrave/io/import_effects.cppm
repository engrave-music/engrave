// SPDX-License-Identifier: GPL-3.0-only
export module engrave.io.effects;

import loia.core;
import engrave;

export namespace engrave::io {

enum struct ImportRecovery : loia::u8 {
    Skip,
    Abort,
};

struct OnImportDiagnostic {
    struct Request {
        engrave::Severity severity = engrave::Severity::WARNING;
        loia::StrView detail;
    };

    using Reply = ImportRecovery;

    // Without a handler, a diagnostic fails the import.
    static inline Reply default_handle(const Request &) noexcept { return ImportRecovery::Abort; }
};

static_assert(loia::EffectTag<OnImportDiagnostic>);

} // namespace engrave::io
