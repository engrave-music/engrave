// SPDX-License-Identifier: GPL-3.0-only
module engrave.mnx.model;

import engrave.mnx.model.codecs;
import loia;
import loia.reflect;

namespace mu::iex::mnxio::model {

loia::Expected<Root, ReadError> read_document(loia::StrView text) {
    loia::usize skipped = 0;
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.remove_prefix(3);
        skipped = 3;
    }
    auto parsed = loia::from_json<Root>(text, {.allow_bom = false, .max_depth = 256, .validate_utf8 = true});
    if (!parsed) {
        return loia::Unexpected(ReadError{loia::format_json_error(parsed.error(), text), skipped + parsed.error().offset});
    }
    return loia::move(*parsed);
}

loia::Expected<Document, LoadError> load_document(loia::StrView text, const IndexOptions &options) {
    auto root = read_document(text);
    if (!root) return loia::Unexpected(LoadError{loia::move(root.error().message)});
    auto indexed = build_index(*root, options);
    if (!indexed) {
        constexpr loia::usize shown = 20;
        loia::StrBuf message;
        loia::usize errors = 0;
        for (const auto &diagnostic : indexed.error()) {
            if (diagnostic.severity != Severity::ERROR) continue;
            if (errors++ < shown) {
                loia::format_to(message, "{}{}: {}", message.empty() ? "" : "\n", diagnostic.pointer, diagnostic.message);
            }
        }
        if (errors > shown) loia::format_to(message, "\n(and {} more errors)", errors - shown);
        return loia::Unexpected(LoadError{message.take()});
    }
    // The index points into the vectors of `root`, whose buffers survive these moves.
    return Document{loia::move(*root), loia::move(indexed->index), loia::move(indexed->warnings)};
}

} // namespace mu::iex::mnxio::model
