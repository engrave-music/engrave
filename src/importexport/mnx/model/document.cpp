// SPDX-License-Identifier: GPL-3.0-only
#include "document.h"

#include <base/fmt.h>
#include <base/json.h>
#include <base/json_reflect.h>

namespace mu::iex::mnxio::model {

std::expected<Root, ReadError> read_document(std::string_view text) {
    std::size_t skipped = 0;
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.remove_prefix(3);
        skipped = 3;
    }
    const base::StrView view(text.data(), text.size());
    auto parsed = base::from_json<Root>(view, {.allow_bom = false, .max_depth = 256, .validate_utf8 = true});
    if (!parsed) {
        const base::String msg = base::format_json_error(parsed.error(), view);
        return std::unexpected(ReadError{std::string(msg.data(), msg.size()), skipped + parsed.error().offset});
    }
    return std::move(*parsed);
}

std::string write_document(const Root &root) {
    const base::String json = base::to_json(root);
    return std::string(json.data(), json.size());
}

std::expected<Document, LoadError> load_document(std::string_view text, const IndexOptions &options) {
    auto root = read_document(text);
    if (!root) return std::unexpected(LoadError{std::move(root.error().message)});
    auto indexed = build_index(*root, options);
    if (!indexed) {
        constexpr std::size_t shown = 20;
        base::StrBuf message;
        std::size_t errors = 0;
        for (const auto &diagnostic : indexed.error()) {
            if (diagnostic.severity != Severity::ERROR) continue;
            if (errors++ < shown) {
                base::format_to(message, "{}{}: {}", message.empty() ? "" : "\n", diagnostic.pointer, diagnostic.message);
            }
        }
        if (errors > shown) base::format_to(message, "\n(and {} more errors)", errors - shown);
        const base::StrView view = message.view();
        return std::unexpected(LoadError{std::string(view.data(), view.size())});
    }
    // The index points into the vectors of `root`, whose buffers survive these moves.
    return Document{std::move(*root), std::move(indexed->index), std::move(indexed->warnings)};
}

} // namespace mu::iex::mnxio::model
