#include "score_imports.h"

#include <exception>
#include <new>
#include <stdexcept>

#include <loia/fmt.h>
#include <loia/span.h>
#include <loia/traits.h>

#include "engrave/src/runtime/resource_filesystem.h"
#include "engraving/dom/masterscore.h"
#include "engraving/editing/editstyle.h"
#include "engraving/editing/transaction/transaction.h"
#include "engraving/engravingerrors.h"
#include "global/io/byteview.h"
#include "importexport/guitarpro/internal/importgtp.h"

namespace music {
namespace {
constexpr loia::usize max_import_bytes = 8 * 1024 * 1024;

void load_guitarpro_style(mu::engraving::MasterScore *score) {
    const auto style = muse::io::file_system()->read_file(":/engraving/styles/gp-style.mss");
    if (!style) throw std::runtime_error("Failed to load the Guitar Pro style");
    muse::io::ByteView style_view(loia::Span<const loia::u8>(style->const_data(), style->size()));
    // 5.0 loads styles through EditStyle::loadStyle on a transaction. The import
    // is not an undoable user edit, so this uses the dummy transaction, exactly
    // like GuitarProReader::read() and the MasterScore::loadStyle that 4.x had.
    if (!mu::engraving::EditStyle::load_style(score->transaction_manager()->current_or_dummy_transaction(), score, style_view)) {
        throw std::runtime_error("Failed to load the Guitar Pro style");
    }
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

    mu::engraving::Err err = mu::engraving::Err::FILE_BAD_FORMAT;
    std::exception_ptr oom;
    try {
        err = mu::iex::guitarpro::import_gtp(score, &buffer, false);
    } catch (const std::bad_alloc &) {
        oom = std::current_exception();
    } catch (const std::exception &e) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, loia::format("Guitar Pro import failed: {}", e.what())});
    }
    if (oom) std::rethrow_exception(oom);

    if (err != mu::engraving::Err::NO_ERROR) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT,
                                               loia::format("Guitar Pro import failed with error {}", static_cast<int>(err))});
    }
    if (!score->first_measure() || score->parts().empty()) {
        return loia::Unexpected(engrave::Error{engrave::ErrorCode::INVALID_INPUT, "Guitar Pro import produced an empty score"});
    }

    // GuitarProReader loads the same style after import. Linked tab staves are
    // deliberately not created; the no-linked-tab default is preserved.
    load_guitarpro_style(score);
    return {};
}
} // namespace music
