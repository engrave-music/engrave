#include "score_imports.h"

#include <loia/diag.h>
#include <loia/fmt.h>
#include <loia/span.h>
#include <loia/traits.h>
#include <loia/try.h>

#include "engrave/src/runtime/resource_filesystem.h"
#include "engraving/dom/masterscore.h"
#include "engraving/editing/editstyle.h"
#include "engraving/engravingerrors.h"
#include "global/io/byteview.h"
#include "importexport/guitarpro/internal/importgtp.h"

namespace music {
namespace {
constexpr loia::usize max_import_bytes = 8 * 1024 * 1024;

engrave::Result<void> load_guitarpro_style(mu::engraving::MasterScore *score) {
    const auto style = muse::io::file_system()->read_file(":/engraving/styles/gp-style.mss");
    if (!style) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Failed to load the Guitar Pro style"});
    }
    muse::io::ByteView style_view(loia::Span<const loia::u8>(style->data(), style->size()));
    if (!mu::engraving::EditStyle::load_style(score, style_view)) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::ENGINE_FAILURE, "Failed to load the Guitar Pro style"});
    }
    return {};
}
} // namespace

engrave::Result<void> import_guitarpro_score(mu::engraving::MasterScore *score, loia::StrView bytes) {
    if (!score) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_ARGUMENT, "Guitar Pro import requires a score"});
    }
    if (bytes.empty() || bytes.size() > ::music::max_import_bytes) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, "Input must contain 1..8388608 bytes"});
    }

    muse::io::ByteView buffer(loia::Span<const loia::u8>(reinterpret_cast<const loia::u8 *>(bytes.data()), bytes.size()));

    loia::DiagScope<loia::String> diag;
    const mu::engraving::Err err = mu::iex::guitarpro::import_gtp(score, &buffer, false);
    if (err != mu::engraving::Err::NO_ERROR) {
        if (const auto *msg = diag.get_if()) {
            return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, loia::format("Guitar Pro import failed: {}", *msg)});
        }
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT,
                                               loia::format("Guitar Pro import failed with error {}", static_cast<int>(err))});
    }
    if (!score->first_measure() || score->parts().empty()) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, "Guitar Pro import produced an empty score"});
    }

    // GuitarProReader loads the same style after import. Linked tab staves are
    // deliberately not created; the no-linked-tab default is preserved.
    LOIA_TRY_VOID(load_guitarpro_style(score));
    return {};
}
} // namespace music
