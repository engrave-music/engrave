// SPDX-License-Identifier: GPL-3.0-only
#include "document.h"

#include <loia/fmt.h>
#include <loia/hash_map.h>
#include <loia/json.h>
#include <loia/json_reflect.h>

namespace loia {

template <>
struct JsonCodec<mu::iex::mnxio::model::Fraction> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::Array;

    static bool read(JsonReader &r, mu::iex::mnxio::model::Fraction &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize arr_start = r.offset();
        if (!r.begin_array()) return false;
        bool first = true;
        if (!r.next_array_elem(first)) {
            if (!r.has_error()) {
                err.code = JsonErrorCode::ConstraintViolated;
                err.offset = arr_start;
                err.detail.assign("a fraction must have exactly two elements");
            }
            return false;
        }
        int numerator = 0;
        if (!r.read_int(numerator)) return false;
        if (!r.next_array_elem(first)) {
            if (!r.has_error()) {
                err.code = JsonErrorCode::ConstraintViolated;
                err.offset = arr_start;
                err.detail.assign("a fraction must have exactly two elements");
            }
            return false;
        }
        int denominator = 0;
        if (!r.read_int(denominator)) return false;
        if (r.next_array_elem(first)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = r.offset();
            err.detail.assign("a fraction must have exactly two elements");
            return false;
        }
        if (r.has_error()) return false;
        out.numerator = numerator;
        out.denominator = denominator;
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::Fraction &value) {
        w.begin_array();
        w.write_int(value.numerator);
        w.write_int(value.denominator);
        w.end_array();
    }
};

template <>
struct JsonCodec<mu::iex::mnxio::model::Id> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::String;

    static bool read(JsonReader &r, mu::iex::mnxio::model::Id &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize start = r.offset();
        StrView raw{};
        String scratch;
        if (!r.read_string_view(raw, scratch)) return false;
        if (!mu::iex::mnxio::model::is_valid_id(raw)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("an id must be 1 to 256 printable ASCII characters without spaces");
            return false;
        }
        out.assign(raw);
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::Id &value) { w.write_string(value.view()); }
};

template <>
struct JsonCodec<mu::iex::mnxio::model::SimpleColor> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::String;

    static bool read(JsonReader &r, mu::iex::mnxio::model::SimpleColor &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize start = r.offset();
        StrView raw{};
        String scratch;
        if (!r.read_string_view(raw, scratch)) return false;
        if (!mu::iex::mnxio::model::is_valid_simple_color(raw)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("a color must be #rrggbb in lowercase hex");
            return false;
        }
        out.assign(raw);
        return true;
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::SimpleColor &value) { w.write_string(value.view()); }
};

template <class V>
struct JsonCodec<mu::iex::mnxio::model::OrderedMap<V>> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::Object;

    static bool read(JsonReader &r, mu::iex::mnxio::model::OrderedMap<V> &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        if (!r.begin_object()) return false;
        out.clear();
        loia::HashSet<String> seen;
        StrView key{};
        String scratch;
        usize key_start = 0;
        bool first = true;
        while (r.next_object_key_view_with_offset(first, key, key_start, scratch)) {
            String owned_key(key);
            if (!seen.insert(owned_key).second) {
                err.code = JsonErrorCode::DuplicateKey;
                err.offset = key_start;
                err.detail.assign("duplicate key");
                err.prepend_field(key);
                return false;
            }
            r.skip_ws();
            const usize val_start = r.offset();
            StrView raw;
            if (!r.read_raw_value(raw)) return false;
            auto parsed = from_json<V>(raw, r.options());
            if (!parsed) {
                err = move(parsed.error());
                err.offset += val_start;
                err.prepend_field(key);
                return false;
            }
            out.emplace_back(move(owned_key), move(*parsed));
        }
        return !r.has_error();
    }

    static void write(JsonWriter &w, const mu::iex::mnxio::model::OrderedMap<V> &value) {
        w.begin_object();
        for (const auto &[k, v] : value) {
            w.key(k.view());
            to_json(w, v);
        }
        w.end_object();
    }
};

} // namespace loia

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

loia::String write_document(const Root &root) { return loia::to_json(root); }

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
