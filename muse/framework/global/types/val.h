/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <string>
#include <vector>

#include <loia/box.h>
#include <loia/optional.h>
#include <loia/str_view.h>
#include <loia/traits.h>
#include <loia/variant.h>
#include <loia/vec.h>

#include "global/flatmap.h"
#include "io/path.h"
#include "number.h"

namespace muse {
struct Val;
using ValList = std::vector<Val>;
using ValMap = muse::FlatMap<std::string, Val>;

// Indirection keeps ValMap uninstantiated while Val is incomplete.
struct ValMapBox {
    loia::Optional<loia::Box<ValMap>> ptr;

    ValMapBox();
    static ValMapBox from_map(const ValMap &map);
    ValMapBox(const ValMapBox &other);
    ValMapBox(ValMapBox &&) noexcept;
    ValMapBox &operator=(const ValMapBox &other);
    ValMapBox &operator=(ValMapBox &&) noexcept;
    ~ValMapBox();

    const ValMap &get() const noexcept;
    bool operator==(const ValMapBox &other) const noexcept;
    bool operator<(const ValMapBox &other) const noexcept;
};

struct Val {
    enum class Type { UNDEFINED = 0, BOOL, INT, INT64, DOUBLE, STRING, LIST, MAP, COLOR };

    Val() = default;
    explicit Val(bool val);
    explicit Val(int val);
    explicit Val(int64_t val);
    explicit Val(double val);

    template <typename T>
    explicit Val(NumberT<T> val) : Val{val.raw()} {}

    explicit Val(const std::string &str);
    explicit Val(const char *str);
    explicit Val(const io::PathT &path);
    explicit Val(const ValList &list);
    explicit Val(const ValMap &map);

    template <class E, typename = loia::enable_if_t<loia::is_enum_v<E>>>
    explicit Val(E val) : Val{static_cast<loia::underlying_type_t<E>>(val)} {}

    void set_type(Type t);
    Type type() const;

    bool is_null() const;
    bool to_bool() const;
    int to_int() const;
    int64_t to_int64() const;
    double to_double() const;
    float to_float() const;
    std::string to_string() const;
    io::PathT to_path() const;
    ValList to_list() const;
    ValMap to_map() const;

    template <class E, typename = loia::enable_if_t<loia::is_enum_v<E>>>
    E to_enum() const {
        return static_cast<E>(to_int());
    }

    template <typename T>
    loia::Optional<T> to_type() const {
        if constexpr (loia::is_same_v<T, bool>) {
            return do_to_bool();
        } else if constexpr (loia::is_same_v<T, int>) {
            return do_to_int();
        } else if constexpr (loia::is_same_v<T, int64_t>) {
            return do_to_int64();
        } else if constexpr (loia::is_same_v<T, double>) {
            return do_to_double();
        } else if constexpr (IsNumber<T>()) {
            auto value = to_type<typename T::value_type>();
            if (!value.has_value()) {
                return loia::nullopt;
            }
            return T(*value);
        } else if constexpr (loia::is_same_v<T, std::string>) {
            return do_to_string();
        } else if constexpr (loia::is_same_v<T, io::PathT>) {
            return do_to_path();
        } else if constexpr (loia::is_same_v<T, Val>) {
            return *this;
        } else if constexpr (loia::is_same_v<T, ValList>) {
            return do_to_list();
        } else if constexpr (loia::is_same_v<T, ValMap>) {
            return do_to_map();
        } else if constexpr (IsVector<T>::value) {
            auto list = do_to_list();
            if (!list.has_value()) {
                return loia::nullopt;
            }
            T result;
            for (const auto &item : *list) {
                auto value = item.to_type<typename T::value_type>();
                if (!value.has_value()) {
                    return loia::nullopt;
                }
                result.push_back(*value);
            }
            return result;
        } else if constexpr (is_string_map<T>) {
            auto map = do_to_map();
            if (!map.has_value()) {
                return loia::nullopt;
            }
            T result;
            for (const auto &item : *map) {
                auto value = item.second.to_type<typename T::mapped_type>();
                if (!value.has_value()) {
                    return loia::nullopt;
                }
                result[item.first] = *value;
            }
            return result;
        } else {
            static_assert(loia::is_same_v<T, void>, "Unsupported type");
            return loia::nullopt;
        }
    }

    template <typename T>
    static Val from_type(const T &value) {
        if constexpr (loia::is_same_v<T, bool>) {
            return Val(value);
        } else if constexpr (loia::is_same_v<T, int>) {
            return Val(value);
        } else if constexpr (loia::is_same_v<T, int64_t>) {
            return Val(value);
        } else if constexpr (loia::is_same_v<T, double>) {
            return Val(value);
        } else if constexpr (IsNumber<T>()) {
            return Val(value);
        } else if constexpr (loia::is_same_v<T, std::string>) {
            return Val(value);
        } else if constexpr (loia::is_same_v<T, io::PathT>) {
            return Val(value);
        } else if constexpr (loia::is_same_v<T, Val>) {
            return value;
        } else if constexpr (loia::is_same_v<T, ValList>) {
            return Val(value);
        } else if constexpr (loia::is_same_v<T, ValMap>) {
            return Val(value);
        } else if constexpr (IsVector<T>::value) {
            ValList list;
            for (const auto &item : value) {
                list.push_back(from_type(item));
            }
            return Val(list);
        } else if constexpr (is_string_map<T>) {
            ValMap map;
            for (const auto &item : value) {
                map[item.first] = from_type(item.second);
            }
            return Val(map);
        } else {
            static_assert(loia::is_same_v<T, void>, "Unsupported type");
            return Val();
        }
    }

    bool operator==(const Val &v) const noexcept;
    bool operator<(const Val &v) const noexcept;


private:

    template <typename T>
    struct IsNumber : loia::false_type {};

    template <typename T>
    struct IsNumber<NumberT<T>> : loia::true_type {};

    template <typename T>
    struct IsVector : loia::false_type {};

    template <typename U, typename A>
    struct IsVector<std::vector<U, A>> : loia::true_type {};

    template <typename T>
    static constexpr bool is_string_map = requires(T &m, const std::string &k) {
        typename T::mapped_type;
        requires loia::is_same_v<typename T::key_type, std::string>;
        m[k];
    };

    Type value_type() const;

    loia::Optional<bool> do_to_bool() const;
    loia::Optional<int> do_to_int() const;
    loia::Optional<int64_t> do_to_int64() const;
    loia::Optional<double> do_to_double() const;
    loia::Optional<std::string> do_to_string() const;
    loia::Optional<io::PathT> do_to_path() const;
    loia::Optional<ValList> do_to_list() const;
    loia::Optional<ValMap> do_to_map() const;

    //! NOTE Should be sync with valueType method
    using Value = loia::Variant<loia::Monostate, bool, int, int64_t, double, std::string, ValList, ValMapBox>;
    Value val_;
    Type type_ = Type::UNDEFINED;
};

//! NOTE Helper class for the serialization/deserialization of lists and maps
struct ValJson {
    static bool to_string(const ValList &list, std::string &str);
    static bool to_string(const ValMap &map, std::string &str);
    static bool from_string(const std::string &str, ValList &list);
    static bool from_string(const std::string &str, ValMap &map);

private:
    static loia::StrView trim(loia::StrView str);
    static bool is_integer_token(loia::StrView str);
    static bool is_double_token(loia::StrView str);
    static bool split_top_level(loia::StrView str, loia::Vec<loia::StrView> &out);
    static loia::Optional<loia::usize> top_level_colon(loia::StrView str);
    static loia::Optional<Val> parse_value(loia::StrView token);
    static bool parse_list(loia::StrView str, ValList &list);
    static bool parse_map(loia::StrView str, ValMap &map);
};
} // namespace muse
