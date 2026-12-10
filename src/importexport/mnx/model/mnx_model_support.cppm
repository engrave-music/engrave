// SPDX-License-Identifier: GPL-3.0-only
export module engrave.mnx.model:support;

import loia;
import loia.json_meta;
import loia.compare;

// === model_support ===
// SPDX-License-Identifier: GPL-3.0-only
// Hand-written types used by the generated MNX model (mnx_model.h).
// JSON codecs for MNX types live privately in document.cpp so non-codec MNX TUs
// do not pull <loia/json.h> or <loia/json_reflect.h>.

export namespace mu::iex::mnxio::model {

// An MNX fraction, written as [numerator, denominator].
struct Fraction {
    int numerator = 0;
    int denominator = 1;
    bool operator==(const Fraction &) const = default;
};

// String types the schema constrains with a pattern; reading rejects other values.
struct Id {
    using trivially_relocatable_self = Id;

    constexpr Id() = default;
    constexpr Id(const Id &) = default;
    constexpr Id(Id &&) = default;
    constexpr Id &operator=(const Id &) = default;
    constexpr Id &operator=(Id &&) = default;
    constexpr ~Id() = default;

    constexpr explicit Id(loia::String value) noexcept : value_(loia::move(value)) {}

    constexpr explicit Id(loia::StrView value) : value_(value) {}

    constexpr explicit Id(const char *value) : value_(value) {}

    constexpr Id(const char *value, loia::usize count) : value_(value, count) {}

    [[nodiscard]] constexpr const loia::String &str() const noexcept { return value_; }

    [[nodiscard]] constexpr loia::StrView view() const noexcept { return value_.view(); }

    [[nodiscard]] constexpr const char *data() const noexcept { return value_.data(); }

    [[nodiscard]] constexpr const char *c_str() const noexcept { return value_.c_str(); }

    [[nodiscard]] constexpr loia::usize size() const noexcept { return value_.size(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return value_.empty(); }

    inline void clear() noexcept { value_.clear(); }

    inline void assign(loia::StrView value) { value_.assign(value); }

    friend constexpr bool operator==(const Id &a, const Id &b) noexcept = default;

    friend constexpr bool operator==(const Id &a, const loia::String &b) noexcept { return a.value_ == b; }

    friend constexpr bool operator==(const Id &a, loia::StrView b) noexcept { return a.view() == b; }

    friend constexpr bool operator==(const Id &a, const char *b) noexcept { return a.view() == loia::StrView(b); }

    friend constexpr bool operator<(const Id &a, const Id &b) noexcept { return a.value_ < b.value_; }

private:
    loia::String value_;
};

struct SimpleColor {
    using trivially_relocatable_self = SimpleColor;

    constexpr SimpleColor() = default;
    constexpr SimpleColor(const SimpleColor &) = default;
    constexpr SimpleColor(SimpleColor &&) = default;
    constexpr SimpleColor &operator=(const SimpleColor &) = default;
    constexpr SimpleColor &operator=(SimpleColor &&) = default;
    constexpr ~SimpleColor() = default;

    constexpr explicit SimpleColor(loia::String value) noexcept : value_(loia::move(value)) {}

    constexpr explicit SimpleColor(loia::StrView value) : value_(value) {}

    constexpr explicit SimpleColor(const char *value) : value_(value) {}

    constexpr SimpleColor(const char *value, loia::usize count) : value_(value, count) {}

    [[nodiscard]] constexpr const loia::String &str() const noexcept { return value_; }

    [[nodiscard]] constexpr loia::StrView view() const noexcept { return value_.view(); }

    [[nodiscard]] constexpr const char *data() const noexcept { return value_.data(); }

    [[nodiscard]] constexpr const char *c_str() const noexcept { return value_.c_str(); }

    [[nodiscard]] constexpr loia::usize size() const noexcept { return value_.size(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return value_.empty(); }

    inline void clear() noexcept { value_.clear(); }

    inline void assign(loia::StrView value) { value_.assign(value); }

    friend constexpr bool operator==(const SimpleColor &a, const SimpleColor &b) noexcept = default;

    friend constexpr bool operator==(const SimpleColor &a, const loia::String &b) noexcept { return a.value_ == b; }

    friend constexpr bool operator==(const SimpleColor &a, loia::StrView b) noexcept { return a.view() == b; }

    friend constexpr bool operator==(const SimpleColor &a, const char *b) noexcept { return a.view() == loia::StrView(b); }

    friend constexpr bool operator<(const SimpleColor &a, const SimpleColor &b) noexcept { return a.value_ < b.value_; }

private:
    loia::String value_;
};

// Ordered key/value map for MNX patternProperties objects; decoded in O(N) time with hash-indexed duplicate rejection.
template <class V>
struct OrderedMap {
    using trivially_relocatable_self = OrderedMap;
    using entry_type = loia::Pair<loia::String, V>;
    using value_type = entry_type;
    using size_type = loia::usize;
    using iterator = entry_type *;
    using const_iterator = const entry_type *;

    constexpr OrderedMap() noexcept = default;
    OrderedMap(const OrderedMap &) = default;
    OrderedMap(OrderedMap &&) noexcept = default;
    OrderedMap &operator=(const OrderedMap &) = default;
    OrderedMap &operator=(OrderedMap &&) noexcept = default;
    ~OrderedMap() = default;

    [[nodiscard]] constexpr loia::usize size() const noexcept { return entries_.size(); }

    [[nodiscard]] constexpr bool empty() const noexcept { return entries_.empty(); }

    void clear() noexcept { entries_.clear(); }

    void reserve(loia::usize min_cap) { entries_.reserve(min_cap); }

    [[nodiscard]] constexpr entry_type *begin() noexcept { return entries_.begin(); }

    [[nodiscard]] constexpr entry_type *end() noexcept { return entries_.end(); }

    [[nodiscard]] constexpr const entry_type *begin() const noexcept { return entries_.begin(); }

    [[nodiscard]] constexpr const entry_type *end() const noexcept { return entries_.end(); }

    [[nodiscard]] constexpr const entry_type *cbegin() const noexcept { return entries_.cbegin(); }

    [[nodiscard]] constexpr const entry_type *cend() const noexcept { return entries_.cend(); }

    [[nodiscard]] entry_type &operator[](loia::usize i) noexcept { return entries_[i]; }

    [[nodiscard]] const entry_type &operator[](loia::usize i) const noexcept { return entries_[i]; }

    [[nodiscard]] entry_type &front() noexcept { return entries_.front(); }

    [[nodiscard]] const entry_type &front() const noexcept { return entries_.front(); }

    [[nodiscard]] entry_type &back() noexcept { return entries_.back(); }

    [[nodiscard]] const entry_type &back() const noexcept { return entries_.back(); }

    void push_back(const entry_type &entry) { entries_.push_back(entry); }

    void push_back(entry_type &&entry) { entries_.push_back(loia::move(entry)); }

    template <class K, class... Args>
    entry_type &emplace_back(K &&key, Args &&...args) {
        return entries_.emplace_back(entry_type{loia::String(loia::forward<K>(key)), V(loia::forward<Args>(args)...)});
    }

    friend bool operator==(const OrderedMap &lhs, const OrderedMap &rhs) = default;

private:
    loia::Vec<entry_type> entries_;
};

// Owning contiguous sequence allowing incomplete T at class-definition time (for cyclic MNX
// schema types like Beam::beams, StaffGroup::content, and Tuplet::content, where loia::Vec's
// constrained copy constructor would require complete T during struct definition).
template <class T>
struct RecursiveVec {
    using trivially_relocatable_self = RecursiveVec;
    using value_type = T;
    using size_type = loia::usize;
    using difference_type = loia::isize;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;

    constexpr RecursiveVec() noexcept = default;

    RecursiveVec(const RecursiveVec &other) {
        if (other.size_ == 0) return;
        reserve(other.size_);
        loia::usize i = 0;
        auto guard = loia::make_defer([this, &i]() noexcept {
            loia::destroy_n(data_, i);
            loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            data_ = nullptr;
            cap_ = 0;
        });
        for (; i < other.size_; ++i) loia::construct_at(data_ + i, other.data_[i]);
        size_ = other.size_;
        guard.dismiss();
    }

    RecursiveVec &operator=(const RecursiveVec &other) {
        if (this == &other) return *this;
        RecursiveVec tmp(other);
        *this = loia::move(tmp);
        return *this;
    }

    constexpr RecursiveVec(RecursiveVec &&other) noexcept
        : data_(loia::exchange(other.data_, nullptr)), size_(loia::exchange(other.size_, 0)), cap_(loia::exchange(other.cap_, 0)) {}

    RecursiveVec &operator=(RecursiveVec &&other) noexcept {
        if (this == &other) return *this;
        // Detach incoming storage before destroying old storage: other may live inside *this.
        T *new_data = loia::exchange(other.data_, nullptr);
        const loia::usize new_size = loia::exchange(other.size_, 0);
        const loia::usize new_cap = loia::exchange(other.cap_, 0);
        if (data_) destroy_nonempty();
        data_ = new_data;
        size_ = new_size;
        cap_ = new_cap;
        return *this;
    }

    constexpr ~RecursiveVec() noexcept {
        if (data_) destroy_nonempty();
    }

    [[nodiscard]] constexpr T *data() noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr const T *data() const noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr loia::usize size() const noexcept { return size_; }

    [[nodiscard]] constexpr loia::usize capacity() const noexcept { return cap_; }

    [[nodiscard]] constexpr bool empty() const noexcept { return size_ == 0; }

    [[nodiscard]] constexpr T *begin() noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr const T *begin() const noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr T *end() noexcept [[clang::lifetimebound]] { return data_ + size_; }

    [[nodiscard]] constexpr const T *end() const noexcept [[clang::lifetimebound]] { return data_ + size_; }

    [[nodiscard]] constexpr const T *cbegin() const noexcept [[clang::lifetimebound]] { return data_; }

    [[nodiscard]] constexpr const T *cend() const noexcept [[clang::lifetimebound]] { return data_ + size_; }

    [[nodiscard]] constexpr loia::Span<T> as_span() noexcept [[clang::lifetimebound]] { return loia::Span<T>(data_, size_); }

    [[nodiscard]] constexpr loia::Span<const T> as_span() const noexcept [[clang::lifetimebound]] {
        return loia::Span<const T>(data_, size_);
    }

    [[nodiscard]] constexpr loia::Span<T> span() noexcept [[clang::lifetimebound]] { return as_span(); }

    [[nodiscard]] constexpr loia::Span<const T> span() const noexcept [[clang::lifetimebound]] { return as_span(); }

    [[nodiscard]] T &operator[](loia::usize i) noexcept [[clang::lifetimebound]] { return data_[i]; }

    [[nodiscard]] const T &operator[](loia::usize i) const noexcept [[clang::lifetimebound]] { return data_[i]; }

    [[nodiscard]] T &front() noexcept [[clang::lifetimebound]] { return data_[0]; }

    [[nodiscard]] const T &front() const noexcept [[clang::lifetimebound]] { return data_[0]; }

    [[nodiscard]] T &back() noexcept [[clang::lifetimebound]] { return data_[size_ - 1]; }

    [[nodiscard]] const T &back() const noexcept [[clang::lifetimebound]] { return data_[size_ - 1]; }

    void clear() noexcept {
        if (size_ > 0) {
            loia::destroy_n(data_, size_);
            size_ = 0;
        }
    }

    void reserve(loia::usize min_cap) noexcept {
        if (min_cap <= cap_) return;
        const loia::usize new_cap = grow_capacity(min_cap);
        if (new_cap == 0) loia::oom_abort();
        reallocate_to(new_cap);
    }

    template <class... Args>
    T &emplace_back(Args &&...args) [[clang::lifetimebound]] {
        if (size_ == cap_) {
            static_assert(loia::NothrowRelocatable<T>, "RecursiveVec requires nothrow-relocatable element types");
            const loia::usize new_cap = grow_capacity(size_ + 1);
            if (new_cap == 0) loia::oom_abort();
            void *mem = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!mem) loia::oom_abort();
            T *new_data = static_cast<T *>(mem);
            auto guard = loia::make_defer([new_data, new_cap]() noexcept { loia::free_bytes(new_data, new_cap * sizeof(T), alignof(T)); });
            // Construct the new element before relocating existing storage so args aliasing *this stay valid.
            T *slot = loia::construct_at(new_data + size_, loia::forward<Args>(args)...);
            guard.dismiss();
            if (size_ > 0) loia::relocate_n(data_, size_, new_data);
            if (data_) loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            data_ = new_data;
            cap_ = new_cap;
            ++size_;
            return *slot;
        }
        T *slot = loia::construct_at(data_ + size_, loia::forward<Args>(args)...);
        ++size_;
        return *slot;
    }

    void push_back(const T &val) { loia::ignore = emplace_back(val); }

    void push_back(T &&val) noexcept { loia::ignore = emplace_back(loia::move(val)); }

    void pop_back() noexcept {
        --size_;
        loia::destroy_at(data_ + size_);
    }

    void swap(RecursiveVec &other) noexcept {
        loia::swap(data_, other.data_);
        loia::swap(size_, other.size_);
        loia::swap(cap_, other.cap_);
    }

    friend bool operator==(const RecursiveVec &lhs, const RecursiveVec &rhs) noexcept {
        if (lhs.size_ != rhs.size_) return false;
        for (loia::usize i = 0; i < lhs.size_; ++i) {
            if (!static_cast<bool>(lhs.data_[i] == rhs.data_[i])) return false;
        }
        return true;
    }

private:
    void destroy_nonempty() noexcept {
        static_assert(loia::NothrowRelocatable<T>, "RecursiveVec requires nothrow-relocatable element types");
        loia::destroy_n(data_, size_);
        loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
    }

    [[nodiscard]] loia::usize grow_capacity(loia::usize min_cap) const noexcept {
        constexpr loia::usize max_elems = static_cast<loia::usize>(-1) / sizeof(T);
        if (min_cap > max_elems) return 0;
        if (cap_ == 0) {
            constexpr loia::usize init_cap = sizeof(T) <= 8 ? 8 : 4;
            const loia::usize c = min_cap > init_cap ? min_cap : init_cap;
            return c > max_elems ? max_elems : c;
        }
        const loia::usize half = cap_ >> 1;
        loia::usize grown = (half > max_elems - cap_) ? max_elems : (cap_ + half);
        if (grown < min_cap) grown = min_cap;
        return grown;
    }

    void reallocate_to(loia::usize new_cap) noexcept {
        static_assert(loia::NothrowRelocatable<T>, "RecursiveVec requires nothrow-relocatable element types");
        if constexpr (loia::TriviallyRelocatable<T>) {
            void *p = loia::realloc_bytes(data_, cap_ * sizeof(T), new_cap * sizeof(T), alignof(T));
            if (!p) loia::oom_abort();
            data_ = static_cast<T *>(p);
            cap_ = new_cap;
        } else {
            void *p = loia::alloc_bytes(new_cap * sizeof(T), alignof(T));
            if (!p) loia::oom_abort();
            T *new_data = static_cast<T *>(p);
            if (size_ > 0) loia::relocate_n(data_, size_, new_data);
            if (data_) loia::free_bytes(data_, cap_ * sizeof(T), alignof(T));
            data_ = new_data;
            cap_ = new_cap;
        }
    }

    T *data_ = nullptr;
    loia::usize size_ = 0;
    loia::usize cap_ = 0;
};

// ^[\x21-\x7E]{1,256}$
constexpr bool is_valid_id(loia::StrView text) {
    if (text.empty() || text.size() > 256) return false;
    for (const char c : text)
        if (c < 0x21 || c > 0x7E) return false;
    return true;
}

// ^#[0-9a-f]{6}$
constexpr bool is_valid_simple_color(loia::StrView text) {
    if (text.size() != 7 || text[0] != '#') return false;
    for (const char c : text.substr(1))
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

template <class Enum>
    requires loia::is_enum_v<Enum> && requires { loia::JsonEnum<Enum>::table; } &&
             loia::ConvertibleTo<loia::remove_cvref_t<decltype(loia::JsonEnum<Enum>::table[0].first)>, loia::StrView>
constexpr loia::StrView enum_name(Enum value) noexcept {
    for (const auto &[name, e] : loia::JsonEnum<Enum>::table) {
        if (e == value) return loia::StrView(name);
    }
    return loia::StrView(loia::JsonEnum<Enum>::table[0].first);
}

} // namespace mu::iex::mnxio::model

// === rational ===
// SPDX-License-Identifier: GPL-3.0-only
// Exact rational numbers for MNX durations and rhythmic positions.

export namespace mu::iex::mnxio::model {

// A reduced fraction with a positive denominator. build_index rejects documents whose
// durations or positions are not bounded (|terms| < 2^31), so one operation on two values
// from an accepted document cannot overflow 64 bits.
struct Rational {
    static constexpr loia::i64 bound = loia::i64{1} << 31;

    loia::i64 numerator = 0;
    loia::i64 denominator = 1;

    constexpr Rational() = default;

    // `den` must not be zero.
    constexpr Rational(loia::i64 num, loia::i64 den = 1) : numerator(num), denominator(den) {
        if (denominator < 0) {
            numerator = -numerator;
            denominator = -denominator;
        }
        const loia::i64 divisor = loia::gcd(numerator, denominator);
        if (divisor > 1) {
            numerator /= divisor;
            denominator /= divisor;
        }
    }

    // An MNX fraction; its denominator must not be zero (build_index checks).
    constexpr explicit Rational(const Fraction &value) : Rational(value.numerator, value.denominator) {}

    constexpr Rational operator+(const Rational &rhs) const {
        return {numerator * rhs.denominator + rhs.numerator * denominator, denominator * rhs.denominator};
    }

    constexpr Rational operator-(const Rational &rhs) const {
        return {numerator * rhs.denominator - rhs.numerator * denominator, denominator * rhs.denominator};
    }

    constexpr Rational operator*(const Rational &rhs) const { return {numerator * rhs.numerator, denominator * rhs.denominator}; }

    // `rhs` must not be zero.
    constexpr Rational operator/(const Rational &rhs) const { return {numerator * rhs.denominator, denominator * rhs.numerator}; }

    constexpr Rational &operator+=(const Rational &rhs) { return *this = *this + rhs; }

    constexpr Rational &operator-=(const Rational &rhs) { return *this = *this - rhs; }

    constexpr bool operator==(const Rational &) const noexcept = default;

    constexpr loia::StrongOrdering operator<=>(const Rational &rhs) const noexcept {
        return (numerator * rhs.denominator) <=> (rhs.numerator * denominator);
    }

    constexpr double to_double() const { return double(numerator) / double(denominator); }

    constexpr bool is_bounded() const { return numerator > -bound && numerator < bound && denominator < bound; }
};

} // namespace mu::iex::mnxio::model

