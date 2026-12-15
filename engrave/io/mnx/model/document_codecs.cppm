// SPDX-License-Identifier: GPL-3.0-only
export module engrave.io.mnx.model.codecs;

import engrave.io.mnx.model;
import loia;
import loia.reflect;

export namespace loia {

template <>
struct JsonCodec<engrave::io::mnx::model::Fraction> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::Array;

    static bool read(JsonReader &r, engrave::io::mnx::model::Fraction &out, JsonDecodeError &err) {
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

    static void write(JsonWriter &w, const engrave::io::mnx::model::Fraction &value) {
        w.begin_array();
        w.write_int(value.numerator);
        w.write_int(value.denominator);
        w.end_array();
    }
};

template <>
struct JsonCodec<engrave::io::mnx::model::Id> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::String;

    static bool read(JsonReader &r, engrave::io::mnx::model::Id &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize start = r.offset();
        StrView raw{};
        String scratch;
        if (!r.read_string_view(raw, scratch)) return false;
        if (!engrave::io::mnx::model::is_valid_id(raw)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("an id must be 1 to 256 printable ASCII characters without spaces");
            return false;
        }
        out.assign(raw);
        return true;
    }

    static void write(JsonWriter &w, const engrave::io::mnx::model::Id &value) { w.write_string(value.view()); }
};

template <>
struct JsonCodec<engrave::io::mnx::model::SimpleColor> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::String;

    static bool read(JsonReader &r, engrave::io::mnx::model::SimpleColor &out, JsonDecodeError &err) {
        if (r.has_error()) return false;
        r.skip_ws();
        const usize start = r.offset();
        StrView raw{};
        String scratch;
        if (!r.read_string_view(raw, scratch)) return false;
        if (!engrave::io::mnx::model::is_valid_simple_color(raw)) {
            err.code = JsonErrorCode::ConstraintViolated;
            err.offset = start;
            err.detail.assign("a color must be #rrggbb in lowercase hex");
            return false;
        }
        out.assign(raw);
        return true;
    }

    static void write(JsonWriter &w, const engrave::io::mnx::model::SimpleColor &value) { w.write_string(value.view()); }
};

template <class V>
struct JsonCodec<engrave::io::mnx::model::OrderedMap<V>> {
    static constexpr JsonKindMask json_kind_mask = JsonKindMask::Object;

    static bool read(JsonReader &r, engrave::io::mnx::model::OrderedMap<V> &out, JsonDecodeError &err) {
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

    static void write(JsonWriter &w, const engrave::io::mnx::model::OrderedMap<V> &value) {
        w.begin_object();
        for (const auto &[k, v] : value) {
            w.key(k.view());
            to_json(w, v);
        }
        w.end_object();
    }
};

} // namespace loia
