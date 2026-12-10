// SPDX-License-Identifier: GPL-3.0-only
export module engrave.mnx.model;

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

// === mnx_model ===
// Generated by tools/mnx_codegen.py from the MNX schema; do not edit.
// SPDX-License-Identifier: GPL-3.0-only
// clang-format off



export namespace mu::iex::mnxio::model {

// The MNX schema version, the last segment of the schema $id.
inline constexpr int schema_version = 27;

enum struct AccidentalEnclosureSymbol {
    PARENTHESES,
    BRACKETS,
};

enum struct BarlineType {
    REGULAR,
    DOTTED,
    DASHED,
    HEAVY,
    DOUBLE,
    FINAL,
    HEAVY_LIGHT,
    HEAVY_HEAVY,
    TICK,
    SHORT,
    NO_BARLINE,
};

enum struct BeamHookDirection {
    LEFT,
    RIGHT,
    AUTO,
};

enum struct ClefSign {
    C,
    F,
    G,
};

enum struct DynamicGroupType {
    IMMEDIATE,
    GRADUAL,
    RELATIVE,
    ACCENT,
};

enum struct DynamicPrefix {
    S,
    R,
    NONE,
};

enum struct DynamicSuffix {
    Z,
    NONE,
};

enum struct DynamicValue {
    PPP,
    PP,
    P,
    MP,
    MF,
    F,
    FF,
    FFF,
    N,
    PPPP,
    PPPPP,
    FFFF,
    FFFFF,
    PPPPPP,
    FFFFFF,
};

enum struct EventLyricLineType {
    START,
    MIDDLE,
    END,
    WHOLE,
};

enum struct EventTag {
    VALUE,
};

enum struct FermataDuration {
    AUTO,
    NONE,
    VERY_LONG,
    LONG,
    NORMAL,
    SHORT,
    VERY_SHORT,
};

enum struct FermataSymbol {
    NORMAL,
    ANGLED,
    SQUARE,
    DOUBLE_ANGLED,
    DOUBLE_SQUARE,
    DOUBLE_DOT,
    HALF_CURVE,
    CURLEW,
};

enum struct GraceTag {
    VALUE,
};

enum struct GraceType {
    MAKE_TIME,
    STEAL_FOLLOWING,
    STEAL_PREVIOUS,
};

enum struct GroupTag {
    VALUE,
};

enum struct JumpType {
    DSALFINE,
    SEGNO,
};

enum struct LineType {
    DASHED,
    DOTTED,
    SOLID,
    WAVY,
};

enum struct MultiStaffOrientation {
    ABOVE,
    AUTO,
    BELOW,
    BETWEEN,
};

enum struct NoteValueBase {
    DUPLEX_MAXIMA,
    MAXIMA,
    LONGA,
    BREVE,
    WHOLE,
    HALF,
    QUARTER,
    EIGHTH,
    N16TH,
    N32ND,
    N64TH,
    N128TH,
    N256TH,
    N512TH,
    N1024TH,
    N2048TH,
    N4096TH,
};

enum struct Orientation {
    ABOVE,
    BELOW,
    AUTO,
};

enum struct OttavaAmount : int {
    OCTAVE_UP = 1,
    TWO_OCTAVES_UP = 2,
    OCTAVE_DOWN = -1,
    TWO_OCTAVES_DOWN = -2,
    THREE_OCTAVES_UP = 3,
    THREE_OCTAVES_DOWN = -3,
};

enum struct OttavaAmountOrZero : int {
    OCTAVE_UP = 1,
    TWO_OCTAVES_UP = 2,
    OCTAVE_DOWN = -1,
    TWO_OCTAVES_DOWN = -2,
    THREE_OCTAVES_UP = 3,
    THREE_OCTAVES_DOWN = -3,
    NONE = 0,
};

enum struct RelativeDynamicValue {
    LOUDER,
    SOFTER,
};

enum struct SlurSide {
    UP,
    DOWN,
};

enum struct SpaceTag {
    VALUE,
};

enum struct StaffGroupBarlineStyle {
    INDIVIDUAL,
    INSTRUMENT,
    UNIFIED,
    MENSURSTRICH,
};

enum struct StaffLabelref {
    NAME,
    SHORT_NAME,
};

enum struct StaffSymbol {
    BRACKET,
    BRACE,
    NO_SYMBOL,
};

enum struct StaffTag {
    VALUE,
};

enum struct StemDirection {
    UP,
    DOWN,
};

enum struct Step {
    A,
    B,
    C,
    D,
    E,
    F,
    G,
};

enum struct TieTargetType {
    NEXT_NOTE,
    CROSS_VOICE,
    ARPEGGIO,
    CROSS_JUMP,
};

enum struct TimeSignatureDisplay {
    COMMON,
    CUT,
};

enum struct TimeSignatureUnit : int {
    WHOLE = 1,
    HALF = 2,
    QUARTER = 4,
    EIGHTH = 8,
    N16TH = 16,
    N32ND = 32,
    N64TH = 64,
    N128TH = 128,
};

enum struct TremoloTag {
    VALUE,
};

enum struct TupletDisplaySetting {
    NO_NUMBER,
    INNER,
    BOTH,
};

enum struct TupletTag {
    VALUE,
};

enum struct UpDown {
    UP,
    DOWN,
};

enum struct UpDownAuto {
    UP,
    DOWN,
    AUTO,
};

enum struct WedgeType {
    INCREASING,
    DECREASING,
};

enum struct YesNoAuto {
    YES,
    NO,
    AUTO,
};

struct LyricLineMetadata;
struct LyricsGlobal;
struct Barline;
struct Ending;
struct Fermata;
struct RhythmicPosition;
struct Fine;
struct Jump;
struct Key;
struct RepeatEnd;
struct RepeatStart;
struct Segno;
struct NoteValue;
struct Tempo;
struct Time;
struct MeasureGlobal;
struct Sound;
struct Global;
struct StaffGroup;
struct StaffSource;
struct Staff;
struct SystemLayout;
struct Support;
struct Mnx;
struct KitComponent;
struct IdPair;
struct Arpeggio;
struct Beam;
struct Clef;
struct PositionedClef;
struct MeasureRhythmicPosition;
struct DynamicGroup;
struct MeasureRepeatCounter;
struct MeasureRepeat;
struct NonArpeggio;
struct Ottava;
struct PerformOptions;
struct Tie;
struct KitNote;
struct EventLyricLine;
struct Lyrics;
struct Accent;
struct BowDirection;
struct BreathMark;
struct SoftAccent;
struct Spiccato;
struct Staccatissimo;
struct Staccato;
struct StressMarking;
struct StrongAccent;
struct Tenuto;
struct TremoloSingle;
struct UnstressMarking;
struct EventMarkings;
struct AccidentalEnclosure;
struct AccidentalDisplay;
struct Pitch;
struct Written;
struct Note;
struct Rest;
struct Slur;
struct Event;
struct Grace;
struct NoteValueQuantity;
struct Tuplet;
struct Space;
struct MultiNoteTremolo;
struct FullMeasureRest;
struct Sequence;
struct PartMeasure;
struct Interval;
struct PartTransposition;
struct Part;
struct MultimeasureRest;
struct LayoutChange;
struct System;
struct Page;
struct Score;
struct Root;

using SequenceItem = loia::Variant<Event, Grace, Tuplet, Space, MultiNoteTremolo>;
using SystemLayoutItem = loia::Variant<StaffGroup, Staff>;

struct LyricLineMetadata {
    loia::Optional<Id> id;
    loia::Optional<loia::String> label;
    loia::Optional<loia::String> lang;
};

struct LyricsGlobal {
    loia::Optional<Id> id;
    loia::Optional<OrderedMap<LyricLineMetadata>> line_metadata;
    loia::Optional<loia::Vec<loia::String>> line_order;
};

struct Barline {
    loia::Optional<Id> id;
    BarlineType type{};
};

struct Ending {
    loia::Optional<Id> id;
    loia::Optional<loia::String> color;
    int duration{};
    loia::Optional<loia::Vec<int>> numbers;
    loia::Optional<bool> open;
    inline bool open_or_default() const { return open.value_or(false); }
};

struct Fermata {
    loia::Optional<Id> id;
    loia::Optional<FermataDuration> duration;
    inline FermataDuration duration_or_default() const { return duration.value_or(FermataDuration::AUTO); }
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
    loia::Optional<UpDownAuto> pointing;
    inline UpDownAuto pointing_or_default() const { return pointing.value_or(UpDownAuto::AUTO); }
    loia::Optional<FermataSymbol> symbol;
    inline FermataSymbol symbol_or_default() const { return symbol.value_or(FermataSymbol::NORMAL); }
};

struct RhythmicPosition {
    loia::Optional<Id> id;
    Fraction fraction;
    loia::Optional<int> grace_index;
};

struct Fine {
    loia::Optional<Id> id;
    loia::Optional<loia::String> color;
    RhythmicPosition location;
};

struct Jump {
    loia::Optional<Id> id;
    RhythmicPosition location;
    JumpType type{};
};

struct Key {
    loia::Optional<Id> id;
    loia::Optional<loia::String> color;
    int fifths{};
};

struct RepeatEnd {
    loia::Optional<Id> id;
    loia::Optional<int> times;
};

struct RepeatStart {
    loia::Optional<Id> id;
};

struct Segno {
    loia::Optional<Id> id;
    loia::Optional<loia::String> color;
    loia::Optional<loia::String> glyph;
    RhythmicPosition location;
};

struct NoteValue {
    loia::Optional<Id> id;
    NoteValueBase base{};
    loia::Optional<int> dots;
    inline int dots_or_default() const { return dots.value_or(0); }
};

struct Tempo {
    loia::Optional<Id> id;
    int bpm{};
    loia::Optional<RhythmicPosition> location;
    NoteValue value;
};

struct Time {
    loia::Optional<Id> id;
    int count{};
    loia::Optional<TimeSignatureDisplay> display;
    TimeSignatureUnit unit{};
};

struct MeasureGlobal {
    loia::Optional<Id> id;
    loia::Optional<Barline> barline;
    loia::Optional<Ending> ending;
    loia::Optional<Fermata> fermata;
    loia::Optional<Fine> fine;
    loia::Optional<Jump> jump;
    loia::Optional<Key> key;
    loia::Optional<int> number;
    loia::Optional<RepeatEnd> repeat_end;
    loia::Optional<RepeatStart> repeat_start;
    loia::Optional<Segno> segno;
    loia::Optional<loia::Vec<Tempo>> tempos;
    loia::Optional<Time> time;
};

struct Sound {
    loia::Optional<Id> id;
    loia::Optional<int> midi_number;
    loia::Optional<loia::String> name;
};

struct Global {
    loia::Optional<Id> id;
    loia::Optional<LyricsGlobal> lyrics;
    loia::Vec<MeasureGlobal> measures;
    loia::Optional<OrderedMap<Sound>> sounds;
};

struct StaffGroup {
    loia::Optional<Id> id;
    loia::Optional<StaffGroupBarlineStyle> barline_style;
    inline StaffGroupBarlineStyle barline_style_or_default() const { return barline_style.value_or(StaffGroupBarlineStyle::INSTRUMENT); }
    RecursiveVec<SystemLayoutItem> content;
    loia::Optional<loia::String> label;
    loia::Optional<StaffSymbol> symbol;
    GroupTag type{};
};

struct StaffSource {
    loia::Optional<Id> id;
    loia::Optional<loia::String> label;
    loia::Optional<StaffLabelref> labelref;
    Id part;
    loia::Optional<int> staff;
    inline int staff_or_default() const { return staff.value_or(1); }
    loia::Optional<StemDirection> stem;
    loia::Optional<loia::String> voice;
};

struct Staff {
    loia::Optional<Id> id;
    loia::Optional<loia::String> label;
    loia::Optional<StaffLabelref> labelref;
    loia::Vec<StaffSource> sources;
    loia::Optional<StaffSymbol> symbol;
    StaffTag type{};
};

struct SystemLayout {
    loia::Optional<Id> id;
    RecursiveVec<SystemLayoutItem> content;
};

struct Support {
    loia::Optional<Id> id;
    loia::Optional<bool> use_accidental_display;
    inline bool use_accidental_display_or_default() const { return use_accidental_display.value_or(false); }
    loia::Optional<bool> use_beams;
    inline bool use_beams_or_default() const { return use_beams.value_or(false); }
};

struct Mnx {
    loia::Optional<Id> id;
    loia::Optional<Support> support;
    int version{};
};

struct KitComponent {
    loia::Optional<Id> id;
    loia::Optional<loia::String> name;
    loia::Optional<Id> sound;
    int staff_position{};
};

struct IdPair {
    Id end;
    Id start;
};

struct Arpeggio {
    loia::Optional<Id> id;
    loia::Optional<bool> arrow;
    inline bool arrow_or_default() const { return arrow.value_or(false); }
    loia::Optional<UpDownAuto> direction;
    inline UpDownAuto direction_or_default() const { return direction.value_or(UpDownAuto::AUTO); }
    RhythmicPosition position;
    IdPair span;
};

struct Beam {
    loia::Optional<Id> id;
    loia::Optional<RecursiveVec<Beam>> beams;
    loia::Optional<BeamHookDirection> direction;
    loia::Vec<Id> events;
};

struct Clef {
    loia::Optional<Id> id;
    loia::Optional<SimpleColor> color;
    loia::Optional<loia::String> glyph;
    loia::Optional<OttavaAmountOrZero> octave;
    inline OttavaAmountOrZero octave_or_default() const { return octave.value_or(OttavaAmountOrZero::NONE); }
    loia::Optional<bool> show_octave;
    inline bool show_octave_or_default() const { return show_octave.value_or(true); }
    ClefSign sign{};
    int staff_position{};
};

struct PositionedClef {
    loia::Optional<Id> id;
    Clef clef;
    loia::Optional<RhythmicPosition> position;
    loia::Optional<int> staff;
    inline int staff_or_default() const { return staff.value_or(1); }
};

struct MeasureRhythmicPosition {
    loia::Optional<Id> id;
    Id measure;
    RhythmicPosition position;
};

struct DynamicGroup {
    loia::Optional<Id> id;
    loia::Optional<DynamicPrefix> accent_prefix;
    inline DynamicPrefix accent_prefix_or_default() const { return accent_prefix.value_or(DynamicPrefix::S); }
    loia::Optional<DynamicSuffix> accent_suffix;
    inline DynamicSuffix accent_suffix_or_default() const { return accent_suffix.value_or(DynamicSuffix::Z); }
    loia::Optional<MeasureRhythmicPosition> end;
    loia::Optional<loia::Vec<loia::String>> glyphs;
    loia::Optional<MultiStaffOrientation> orient;
    inline MultiStaffOrientation orient_or_default() const { return orient.value_or(MultiStaffOrientation::AUTO); }
    RhythmicPosition position;
    loia::Optional<loia::String> prefix;
    loia::Optional<RelativeDynamicValue> relative_value;
    loia::Optional<DynamicValue> residual_value;
    loia::Optional<int> staff;
    loia::Optional<int> staff_end;
    loia::Optional<loia::String> suffix;
    DynamicGroupType type{};
    loia::Optional<DynamicValue> value;
    loia::Optional<Id> visually_continues;
    loia::Optional<loia::String> voice;
    loia::Optional<WedgeType> wedge_type;
};

struct MeasureRepeatCounter {
    loia::Optional<Id> id;
    int count{};
    loia::Optional<MultiStaffOrientation> orient;
    inline MultiStaffOrientation orient_or_default() const { return orient.value_or(MultiStaffOrientation::AUTO); }
};

struct MeasureRepeat {
    loia::Optional<Id> id;
    loia::Optional<MeasureRepeatCounter> counter;
    loia::Optional<bool> display_number;
    int number{};
    loia::Optional<int> staff_position;
};

struct NonArpeggio {
    loia::Optional<Id> id;
    RhythmicPosition position;
    IdPair span;
};

struct Ottava {
    loia::Optional<Id> id;
    MeasureRhythmicPosition end;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
    RhythmicPosition position;
    loia::Optional<int> staff;
    inline int staff_or_default() const { return staff.value_or(1); }
    OttavaAmount value{};
    loia::Optional<loia::String> voice;
};

struct PerformOptions {
    loia::Optional<Id> id;
};

struct Tie {
    loia::Optional<Id> id;
    loia::Optional<bool> lv;
    inline bool lv_or_default() const { return lv.value_or(false); }
    loia::Optional<SlurSide> side;
    loia::Optional<Id> target;
    loia::Optional<TieTargetType> target_type;
};

struct KitNote {
    loia::Optional<Id> id;
    Id kit_component;
    loia::Optional<PerformOptions> perform;
    loia::Optional<int> staff;
    loia::Optional<loia::Vec<Tie>> ties;
};

struct EventLyricLine {
    loia::Optional<Id> id;
    loia::String text;
    loia::Optional<EventLyricLineType> type;
    inline EventLyricLineType type_or_default() const { return type.value_or(EventLyricLineType::WHOLE); }
};

struct Lyrics {
    loia::Optional<Id> id;
    loia::Optional<OrderedMap<EventLyricLine>> lines;
};

struct Accent {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct BowDirection {
    loia::Optional<Id> id;
    UpDown direction{};
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct BreathMark {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
    loia::Optional<loia::String> symbol;
};

struct SoftAccent {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct Spiccato {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct Staccatissimo {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct Staccato {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct StressMarking {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct StrongAccent {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
    loia::Optional<UpDownAuto> pointing;
    inline UpDownAuto pointing_or_default() const { return pointing.value_or(UpDownAuto::AUTO); }
};

struct Tenuto {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct TremoloSingle {
    loia::Optional<Id> id;
    int marks{};
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct UnstressMarking {
    loia::Optional<Id> id;
    loia::Optional<Orientation> orient;
    inline Orientation orient_or_default() const { return orient.value_or(Orientation::AUTO); }
};

struct EventMarkings {
    loia::Optional<Id> id;
    loia::Optional<Accent> accent;
    loia::Optional<BowDirection> bow_direction;
    loia::Optional<BreathMark> breath;
    loia::Optional<SoftAccent> soft_accent;
    loia::Optional<Spiccato> spiccato;
    loia::Optional<Staccatissimo> staccatissimo;
    loia::Optional<Staccato> staccato;
    loia::Optional<StressMarking> stress;
    loia::Optional<StrongAccent> strong_accent;
    loia::Optional<Tenuto> tenuto;
    loia::Optional<TremoloSingle> tremolo;
    loia::Optional<UnstressMarking> unstress;
};

struct AccidentalEnclosure {
    loia::Optional<Id> id;
    AccidentalEnclosureSymbol symbol{};
};

struct AccidentalDisplay {
    loia::Optional<Id> id;
    loia::Optional<AccidentalEnclosure> enclosure;
    loia::Optional<bool> force;
    inline bool force_or_default() const { return force.value_or(false); }
    bool show{};
};

struct Pitch {
    loia::Optional<Id> id;
    loia::Optional<int> alter;
    inline int alter_or_default() const { return alter.value_or(0); }
    int octave{};
    Step step{};
};

struct Written {
    loia::Optional<Id> id;
    loia::Optional<int> diatonic_delta;
    inline int diatonic_delta_or_default() const { return diatonic_delta.value_or(0); }
};

struct Note {
    loia::Optional<Id> id;
    loia::Optional<AccidentalDisplay> accidental_display;
    loia::Optional<PerformOptions> perform;
    Pitch pitch;
    loia::Optional<int> staff;
    loia::Optional<loia::Vec<Tie>> ties;
    loia::Optional<Written> written;
};

struct Rest {
    loia::Optional<Id> id;
    loia::Optional<int> staff_position;
};

struct Slur {
    loia::Optional<Id> id;
    loia::Optional<Id> end_note;
    loia::Optional<LineType> line_type;
    loia::Optional<SlurSide> side;
    loia::Optional<SlurSide> side_end;
    loia::Optional<Id> start_note;
    Id target;
};

struct Event {
    loia::Optional<Id> id;
    NoteValue duration;
    loia::Optional<Fermata> fermata;
    loia::Optional<loia::Vec<KitNote>> kit_notes;
    loia::Optional<Lyrics> lyrics;
    loia::Optional<EventMarkings> markings;
    loia::Optional<loia::Vec<Note>> notes;
    loia::Optional<Orientation> orient;
    loia::Optional<Rest> rest;
    loia::Optional<loia::Vec<Slur>> slurs;
    loia::Optional<int> staff;
    loia::Optional<StemDirection> stem_direction;
    loia::Optional<EventTag> type;
};

struct Grace {
    loia::Optional<Id> id;
    loia::Optional<loia::String> color;
    loia::Vec<Event> content;
    loia::Optional<GraceType> grace_type;
    inline GraceType grace_type_or_default() const { return grace_type.value_or(GraceType::STEAL_PREVIOUS); }
    loia::Optional<bool> slash;
    inline bool slash_or_default() const { return slash.value_or(true); }
    GraceTag type{};
};

struct NoteValueQuantity {
    loia::Optional<Id> id;
    NoteValue duration;
    int multiple{};
};

struct Tuplet {
    loia::Optional<Id> id;
    loia::Optional<YesNoAuto> bracket;
    inline YesNoAuto bracket_or_default() const { return bracket.value_or(YesNoAuto::AUTO); }
    RecursiveVec<SequenceItem> content;
    NoteValueQuantity inner;
    loia::Optional<Orientation> orient;
    NoteValueQuantity outer;
    loia::Optional<TupletDisplaySetting> show_number;
    inline TupletDisplaySetting show_number_or_default() const { return show_number.value_or(TupletDisplaySetting::INNER); }
    loia::Optional<TupletDisplaySetting> show_value;
    inline TupletDisplaySetting show_value_or_default() const { return show_value.value_or(TupletDisplaySetting::NO_NUMBER); }
    loia::Optional<int> staff;
    TupletTag type{};
};

struct Space {
    loia::Optional<Id> id;
    Fraction duration;
    SpaceTag type{};
};

struct MultiNoteTremolo {
    loia::Optional<Id> id;
    loia::Vec<Event> content;
    loia::Optional<NoteValue> individual_duration;
    int marks{};
    NoteValueQuantity outer;
    TremoloTag type{};
};

struct FullMeasureRest {
    loia::Optional<Id> id;
    loia::Optional<Fermata> fermata;
    loia::Optional<int> staff_position;
    loia::Optional<NoteValue> visual_duration;
};

struct Sequence {
    loia::Optional<Id> id;
    RecursiveVec<SequenceItem> content;
    loia::Optional<FullMeasureRest> full_measure;
    loia::Optional<Orientation> orient;
    loia::Optional<int> staff;
    inline int staff_or_default() const { return staff.value_or(1); }
    loia::Optional<loia::String> voice;
};

struct PartMeasure {
    loia::Optional<Id> id;
    loia::Optional<loia::Vec<Arpeggio>> arpeggios;
    loia::Optional<RecursiveVec<Beam>> beams;
    loia::Optional<loia::Vec<PositionedClef>> clefs;
    loia::Optional<loia::Vec<DynamicGroup>> dynamics;
    loia::Optional<MeasureRepeat> measure_repeat;
    loia::Optional<loia::Vec<NonArpeggio>> non_arpeggios;
    loia::Optional<loia::Vec<Ottava>> ottavas;
    loia::Vec<Sequence> sequences;
};

struct Interval {
    loia::Optional<Id> id;
    int half_steps{};
    int staff_distance{};
};

struct PartTransposition {
    loia::Optional<Id> id;
    Interval interval;
    loia::Optional<int> key_fifths_flip_at;
    loia::Optional<bool> prefers_written_pitches;
    inline bool prefers_written_pitches_or_default() const { return prefers_written_pitches.value_or(false); }
};

struct Part {
    loia::Optional<Id> id;
    loia::Optional<OrderedMap<KitComponent>> kit;
    loia::Vec<PartMeasure> measures;
    loia::Optional<loia::String> name;
    loia::Optional<loia::String> short_name;
    loia::Optional<loia::String> smufl_font;
    loia::Optional<int> staves;
    inline int staves_or_default() const { return staves.value_or(1); }
    loia::Optional<PartTransposition> transposition;
};

struct MultimeasureRest {
    loia::Optional<Id> id;
    int duration{};
    loia::Optional<loia::String> label;
    Id start;
};

struct LayoutChange {
    loia::Optional<Id> id;
    Id layout;
    MeasureRhythmicPosition location;
};

struct System {
    loia::Optional<Id> id;
    loia::Optional<Id> layout;
    loia::Optional<loia::Vec<LayoutChange>> layout_changes;
    Id measure;
};

struct Page {
    loia::Optional<Id> id;
    loia::Optional<Id> layout;
    loia::Vec<System> systems;
};

struct Score {
    loia::Optional<Id> id;
    loia::Optional<Id> layout;
    loia::Optional<loia::Vec<MultimeasureRest>> multimeasure_rests;
    loia::String name;
    loia::Optional<loia::Vec<Page>> pages;
    loia::Optional<bool> use_written;
    inline bool use_written_or_default() const { return use_written.value_or(false); }
};

struct Root {
    loia::Optional<Id> id;
    Global global;
    loia::Optional<loia::Vec<SystemLayout>> layouts;
    Mnx mnx;
    loia::Vec<Part> parts;
    loia::Optional<loia::Vec<Score>> scores;
};

} // namespace mu::iex::mnxio::model

export namespace loia {

template <> struct JsonEnum<mu::iex::mnxio::model::AccidentalEnclosureSymbol> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::AccidentalEnclosureSymbol>, 2> table{{{"parentheses", mu::iex::mnxio::model::AccidentalEnclosureSymbol::PARENTHESES}, {"brackets", mu::iex::mnxio::model::AccidentalEnclosureSymbol::BRACKETS}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::BarlineType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::BarlineType>, 11> table{{{"regular", mu::iex::mnxio::model::BarlineType::REGULAR}, {"dotted", mu::iex::mnxio::model::BarlineType::DOTTED}, {"dashed", mu::iex::mnxio::model::BarlineType::DASHED}, {"heavy", mu::iex::mnxio::model::BarlineType::HEAVY}, {"double", mu::iex::mnxio::model::BarlineType::DOUBLE}, {"final", mu::iex::mnxio::model::BarlineType::FINAL}, {"heavyLight", mu::iex::mnxio::model::BarlineType::HEAVY_LIGHT}, {"heavyHeavy", mu::iex::mnxio::model::BarlineType::HEAVY_HEAVY}, {"tick", mu::iex::mnxio::model::BarlineType::TICK}, {"short", mu::iex::mnxio::model::BarlineType::SHORT}, {"noBarline", mu::iex::mnxio::model::BarlineType::NO_BARLINE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::BeamHookDirection> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::BeamHookDirection>, 3> table{{{"left", mu::iex::mnxio::model::BeamHookDirection::LEFT}, {"right", mu::iex::mnxio::model::BeamHookDirection::RIGHT}, {"auto", mu::iex::mnxio::model::BeamHookDirection::AUTO}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::ClefSign> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::ClefSign>, 3> table{{{"C", mu::iex::mnxio::model::ClefSign::C}, {"F", mu::iex::mnxio::model::ClefSign::F}, {"G", mu::iex::mnxio::model::ClefSign::G}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::DynamicGroupType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::DynamicGroupType>, 4> table{{{"immediate", mu::iex::mnxio::model::DynamicGroupType::IMMEDIATE}, {"gradual", mu::iex::mnxio::model::DynamicGroupType::GRADUAL}, {"relative", mu::iex::mnxio::model::DynamicGroupType::RELATIVE}, {"accent", mu::iex::mnxio::model::DynamicGroupType::ACCENT}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::DynamicPrefix> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::DynamicPrefix>, 3> table{{{"s", mu::iex::mnxio::model::DynamicPrefix::S}, {"r", mu::iex::mnxio::model::DynamicPrefix::R}, {"", mu::iex::mnxio::model::DynamicPrefix::NONE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::DynamicSuffix> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::DynamicSuffix>, 2> table{{{"z", mu::iex::mnxio::model::DynamicSuffix::Z}, {"", mu::iex::mnxio::model::DynamicSuffix::NONE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::DynamicValue> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::DynamicValue>, 15> table{{{"ppp", mu::iex::mnxio::model::DynamicValue::PPP}, {"pp", mu::iex::mnxio::model::DynamicValue::PP}, {"p", mu::iex::mnxio::model::DynamicValue::P}, {"mp", mu::iex::mnxio::model::DynamicValue::MP}, {"mf", mu::iex::mnxio::model::DynamicValue::MF}, {"f", mu::iex::mnxio::model::DynamicValue::F}, {"ff", mu::iex::mnxio::model::DynamicValue::FF}, {"fff", mu::iex::mnxio::model::DynamicValue::FFF}, {"n", mu::iex::mnxio::model::DynamicValue::N}, {"pppp", mu::iex::mnxio::model::DynamicValue::PPPP}, {"ppppp", mu::iex::mnxio::model::DynamicValue::PPPPP}, {"ffff", mu::iex::mnxio::model::DynamicValue::FFFF}, {"fffff", mu::iex::mnxio::model::DynamicValue::FFFFF}, {"pppppp", mu::iex::mnxio::model::DynamicValue::PPPPPP}, {"ffffff", mu::iex::mnxio::model::DynamicValue::FFFFFF}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::EventLyricLineType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::EventLyricLineType>, 4> table{{{"start", mu::iex::mnxio::model::EventLyricLineType::START}, {"middle", mu::iex::mnxio::model::EventLyricLineType::MIDDLE}, {"end", mu::iex::mnxio::model::EventLyricLineType::END}, {"whole", mu::iex::mnxio::model::EventLyricLineType::WHOLE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::EventTag> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::EventTag>, 1> table{{{"event", mu::iex::mnxio::model::EventTag::VALUE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::FermataDuration> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::FermataDuration>, 7> table{{{"auto", mu::iex::mnxio::model::FermataDuration::AUTO}, {"none", mu::iex::mnxio::model::FermataDuration::NONE}, {"veryLong", mu::iex::mnxio::model::FermataDuration::VERY_LONG}, {"long", mu::iex::mnxio::model::FermataDuration::LONG}, {"normal", mu::iex::mnxio::model::FermataDuration::NORMAL}, {"short", mu::iex::mnxio::model::FermataDuration::SHORT}, {"veryShort", mu::iex::mnxio::model::FermataDuration::VERY_SHORT}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::FermataSymbol> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::FermataSymbol>, 8> table{{{"normal", mu::iex::mnxio::model::FermataSymbol::NORMAL}, {"angled", mu::iex::mnxio::model::FermataSymbol::ANGLED}, {"square", mu::iex::mnxio::model::FermataSymbol::SQUARE}, {"doubleAngled", mu::iex::mnxio::model::FermataSymbol::DOUBLE_ANGLED}, {"doubleSquare", mu::iex::mnxio::model::FermataSymbol::DOUBLE_SQUARE}, {"doubleDot", mu::iex::mnxio::model::FermataSymbol::DOUBLE_DOT}, {"halfCurve", mu::iex::mnxio::model::FermataSymbol::HALF_CURVE}, {"curlew", mu::iex::mnxio::model::FermataSymbol::CURLEW}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::GraceTag> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::GraceTag>, 1> table{{{"grace", mu::iex::mnxio::model::GraceTag::VALUE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::GraceType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::GraceType>, 3> table{{{"makeTime", mu::iex::mnxio::model::GraceType::MAKE_TIME}, {"stealFollowing", mu::iex::mnxio::model::GraceType::STEAL_FOLLOWING}, {"stealPrevious", mu::iex::mnxio::model::GraceType::STEAL_PREVIOUS}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::GroupTag> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::GroupTag>, 1> table{{{"group", mu::iex::mnxio::model::GroupTag::VALUE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::JumpType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::JumpType>, 2> table{{{"dsalfine", mu::iex::mnxio::model::JumpType::DSALFINE}, {"segno", mu::iex::mnxio::model::JumpType::SEGNO}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::LineType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::LineType>, 4> table{{{"dashed", mu::iex::mnxio::model::LineType::DASHED}, {"dotted", mu::iex::mnxio::model::LineType::DOTTED}, {"solid", mu::iex::mnxio::model::LineType::SOLID}, {"wavy", mu::iex::mnxio::model::LineType::WAVY}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::MultiStaffOrientation> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::MultiStaffOrientation>, 4> table{{{"above", mu::iex::mnxio::model::MultiStaffOrientation::ABOVE}, {"auto", mu::iex::mnxio::model::MultiStaffOrientation::AUTO}, {"below", mu::iex::mnxio::model::MultiStaffOrientation::BELOW}, {"between", mu::iex::mnxio::model::MultiStaffOrientation::BETWEEN}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::NoteValueBase> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::NoteValueBase>, 17> table{{{"duplexMaxima", mu::iex::mnxio::model::NoteValueBase::DUPLEX_MAXIMA}, {"maxima", mu::iex::mnxio::model::NoteValueBase::MAXIMA}, {"longa", mu::iex::mnxio::model::NoteValueBase::LONGA}, {"breve", mu::iex::mnxio::model::NoteValueBase::BREVE}, {"whole", mu::iex::mnxio::model::NoteValueBase::WHOLE}, {"half", mu::iex::mnxio::model::NoteValueBase::HALF}, {"quarter", mu::iex::mnxio::model::NoteValueBase::QUARTER}, {"eighth", mu::iex::mnxio::model::NoteValueBase::EIGHTH}, {"16th", mu::iex::mnxio::model::NoteValueBase::N16TH}, {"32nd", mu::iex::mnxio::model::NoteValueBase::N32ND}, {"64th", mu::iex::mnxio::model::NoteValueBase::N64TH}, {"128th", mu::iex::mnxio::model::NoteValueBase::N128TH}, {"256th", mu::iex::mnxio::model::NoteValueBase::N256TH}, {"512th", mu::iex::mnxio::model::NoteValueBase::N512TH}, {"1024th", mu::iex::mnxio::model::NoteValueBase::N1024TH}, {"2048th", mu::iex::mnxio::model::NoteValueBase::N2048TH}, {"4096th", mu::iex::mnxio::model::NoteValueBase::N4096TH}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::Orientation> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::Orientation>, 3> table{{{"above", mu::iex::mnxio::model::Orientation::ABOVE}, {"below", mu::iex::mnxio::model::Orientation::BELOW}, {"auto", mu::iex::mnxio::model::Orientation::AUTO}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::OttavaAmount> {
    static constexpr Array<Pair<int, mu::iex::mnxio::model::OttavaAmount>, 6> table{{{1, mu::iex::mnxio::model::OttavaAmount::OCTAVE_UP}, {2, mu::iex::mnxio::model::OttavaAmount::TWO_OCTAVES_UP}, {-1, mu::iex::mnxio::model::OttavaAmount::OCTAVE_DOWN}, {-2, mu::iex::mnxio::model::OttavaAmount::TWO_OCTAVES_DOWN}, {3, mu::iex::mnxio::model::OttavaAmount::THREE_OCTAVES_UP}, {-3, mu::iex::mnxio::model::OttavaAmount::THREE_OCTAVES_DOWN}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::OttavaAmountOrZero> {
    static constexpr Array<Pair<int, mu::iex::mnxio::model::OttavaAmountOrZero>, 7> table{{{1, mu::iex::mnxio::model::OttavaAmountOrZero::OCTAVE_UP}, {2, mu::iex::mnxio::model::OttavaAmountOrZero::TWO_OCTAVES_UP}, {-1, mu::iex::mnxio::model::OttavaAmountOrZero::OCTAVE_DOWN}, {-2, mu::iex::mnxio::model::OttavaAmountOrZero::TWO_OCTAVES_DOWN}, {3, mu::iex::mnxio::model::OttavaAmountOrZero::THREE_OCTAVES_UP}, {-3, mu::iex::mnxio::model::OttavaAmountOrZero::THREE_OCTAVES_DOWN}, {0, mu::iex::mnxio::model::OttavaAmountOrZero::NONE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::RelativeDynamicValue> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::RelativeDynamicValue>, 2> table{{{"louder", mu::iex::mnxio::model::RelativeDynamicValue::LOUDER}, {"softer", mu::iex::mnxio::model::RelativeDynamicValue::SOFTER}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::SlurSide> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::SlurSide>, 2> table{{{"up", mu::iex::mnxio::model::SlurSide::UP}, {"down", mu::iex::mnxio::model::SlurSide::DOWN}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::SpaceTag> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::SpaceTag>, 1> table{{{"space", mu::iex::mnxio::model::SpaceTag::VALUE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::StaffGroupBarlineStyle> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::StaffGroupBarlineStyle>, 4> table{{{"individual", mu::iex::mnxio::model::StaffGroupBarlineStyle::INDIVIDUAL}, {"instrument", mu::iex::mnxio::model::StaffGroupBarlineStyle::INSTRUMENT}, {"unified", mu::iex::mnxio::model::StaffGroupBarlineStyle::UNIFIED}, {"mensurstrich", mu::iex::mnxio::model::StaffGroupBarlineStyle::MENSURSTRICH}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::StaffLabelref> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::StaffLabelref>, 2> table{{{"name", mu::iex::mnxio::model::StaffLabelref::NAME}, {"shortName", mu::iex::mnxio::model::StaffLabelref::SHORT_NAME}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::StaffSymbol> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::StaffSymbol>, 3> table{{{"bracket", mu::iex::mnxio::model::StaffSymbol::BRACKET}, {"brace", mu::iex::mnxio::model::StaffSymbol::BRACE}, {"noSymbol", mu::iex::mnxio::model::StaffSymbol::NO_SYMBOL}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::StaffTag> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::StaffTag>, 1> table{{{"staff", mu::iex::mnxio::model::StaffTag::VALUE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::StemDirection> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::StemDirection>, 2> table{{{"up", mu::iex::mnxio::model::StemDirection::UP}, {"down", mu::iex::mnxio::model::StemDirection::DOWN}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::Step> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::Step>, 7> table{{{"A", mu::iex::mnxio::model::Step::A}, {"B", mu::iex::mnxio::model::Step::B}, {"C", mu::iex::mnxio::model::Step::C}, {"D", mu::iex::mnxio::model::Step::D}, {"E", mu::iex::mnxio::model::Step::E}, {"F", mu::iex::mnxio::model::Step::F}, {"G", mu::iex::mnxio::model::Step::G}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::TieTargetType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::TieTargetType>, 4> table{{{"nextNote", mu::iex::mnxio::model::TieTargetType::NEXT_NOTE}, {"crossVoice", mu::iex::mnxio::model::TieTargetType::CROSS_VOICE}, {"arpeggio", mu::iex::mnxio::model::TieTargetType::ARPEGGIO}, {"crossJump", mu::iex::mnxio::model::TieTargetType::CROSS_JUMP}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::TimeSignatureDisplay> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::TimeSignatureDisplay>, 2> table{{{"common", mu::iex::mnxio::model::TimeSignatureDisplay::COMMON}, {"cut", mu::iex::mnxio::model::TimeSignatureDisplay::CUT}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::TimeSignatureUnit> {
    static constexpr Array<Pair<int, mu::iex::mnxio::model::TimeSignatureUnit>, 8> table{{{1, mu::iex::mnxio::model::TimeSignatureUnit::WHOLE}, {2, mu::iex::mnxio::model::TimeSignatureUnit::HALF}, {4, mu::iex::mnxio::model::TimeSignatureUnit::QUARTER}, {8, mu::iex::mnxio::model::TimeSignatureUnit::EIGHTH}, {16, mu::iex::mnxio::model::TimeSignatureUnit::N16TH}, {32, mu::iex::mnxio::model::TimeSignatureUnit::N32ND}, {64, mu::iex::mnxio::model::TimeSignatureUnit::N64TH}, {128, mu::iex::mnxio::model::TimeSignatureUnit::N128TH}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::TremoloTag> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::TremoloTag>, 1> table{{{"tremolo", mu::iex::mnxio::model::TremoloTag::VALUE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::TupletDisplaySetting> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::TupletDisplaySetting>, 3> table{{{"noNumber", mu::iex::mnxio::model::TupletDisplaySetting::NO_NUMBER}, {"inner", mu::iex::mnxio::model::TupletDisplaySetting::INNER}, {"both", mu::iex::mnxio::model::TupletDisplaySetting::BOTH}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::TupletTag> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::TupletTag>, 1> table{{{"tuplet", mu::iex::mnxio::model::TupletTag::VALUE}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::UpDown> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::UpDown>, 2> table{{{"up", mu::iex::mnxio::model::UpDown::UP}, {"down", mu::iex::mnxio::model::UpDown::DOWN}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::UpDownAuto> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::UpDownAuto>, 3> table{{{"up", mu::iex::mnxio::model::UpDownAuto::UP}, {"down", mu::iex::mnxio::model::UpDownAuto::DOWN}, {"auto", mu::iex::mnxio::model::UpDownAuto::AUTO}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::WedgeType> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::WedgeType>, 2> table{{{"increasing", mu::iex::mnxio::model::WedgeType::INCREASING}, {"decreasing", mu::iex::mnxio::model::WedgeType::DECREASING}}};
};
template <> struct JsonEnum<mu::iex::mnxio::model::YesNoAuto> {
    static constexpr Array<Pair<StrView, mu::iex::mnxio::model::YesNoAuto>, 3> table{{{"yes", mu::iex::mnxio::model::YesNoAuto::YES}, {"no", mu::iex::mnxio::model::YesNoAuto::NO}, {"auto", mu::iex::mnxio::model::YesNoAuto::AUTO}}};
};

template <> struct JsonMeta<mu::iex::mnxio::model::SequenceItem> {
    static constexpr auto tag = json_tag("type", Array<StrView, 5>{{"event", "grace", "tuplet", "space", "tremolo"}}, usize(0));
};
template <> struct JsonMeta<mu::iex::mnxio::model::SystemLayoutItem> {
    static constexpr auto tag = json_tag("type", Array<StrView, 2>{{"group", "staff"}});
};

template <> struct JsonMeta<mu::iex::mnxio::model::LyricLineMetadata> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::LyricsGlobal> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Barline> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Ending> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Fermata> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::RhythmicPosition> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Fine> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Jump> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Key> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::RepeatEnd> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::RepeatStart> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Segno> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::NoteValue> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Tempo> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Time> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::MeasureGlobal> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Sound> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Global> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::StaffGroup> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::StaffSource> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Staff> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::SystemLayout> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Support> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Mnx> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::KitComponent> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Arpeggio> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Beam> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Clef> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::PositionedClef> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::MeasureRhythmicPosition> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::DynamicGroup> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::MeasureRepeatCounter> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::MeasureRepeat> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::NonArpeggio> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Ottava> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::PerformOptions> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Tie> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::KitNote> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::EventLyricLine> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Lyrics> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Accent> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::BowDirection> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::BreathMark> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::SoftAccent> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Spiccato> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Staccatissimo> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Staccato> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::StressMarking> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::StrongAccent> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Tenuto> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::TremoloSingle> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::UnstressMarking> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::EventMarkings> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::AccidentalEnclosure> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::AccidentalDisplay> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Pitch> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Written> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Note> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Rest> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Slur> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Event> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Grace> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::NoteValueQuantity> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Tuplet> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Space> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::MultiNoteTremolo> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::FullMeasureRest> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Sequence> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::PartMeasure> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Interval> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::PartTransposition> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Part> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::MultimeasureRest> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::LayoutChange> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::System> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Page> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Score> {
    static constexpr auto rename = JsonCase::Camel;
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};
template <> struct JsonMeta<mu::iex::mnxio::model::Root> {
    static constexpr Array<StrView, 2> ignore{{"_c", "_x"}};
};

} // namespace loia

// === music ===
// SPDX-License-Identifier: GPL-3.0-only
// Musical values computed from MNX model objects: durations, time signatures and pitches.



export namespace mu::iex::mnxio::model {

// The length of a note value in whole notes (a quarter is 1/4), dots included.
Rational duration_of(const NoteValue &value);
// `multiple` times the note value.
Rational duration_of(const NoteValueQuantity &quantity);
// The bar length of a time signature in whole notes.
Rational duration_of(const Time &time);
// The time ratio a tuplet applies to its content (outer / inner). The inner value must not be
// zero (build_index checks).
Rational tuplet_ratio(const Tuplet &tuplet);

// The number of flags (or beams) a note value carries.
int flag_count(NoteValueBase base);

// A spelled pitch.
struct SpelledPitch {
    Step step = Step::C;
    int octave = 4;
    int alter = 0;
    bool operator==(const SpelledPitch &) const = default;
};

// Diatonic step index with C = 0 through B = 6 (the schema lists steps A to G).
int step_index(Step step);
// The step at a diatonic index, taken modulo 7.
Step step_at(int index);

SpelledPitch spelled(const Pitch &pitch);
// Whether two pitches sound the same (identical or enharmonically equivalent in 12-EDO).
bool same_pitch(const Pitch &lhs, const Pitch &rhs);
// The pitch as 12-EDO half-steps from middle C's octave base, for comparing sounded heights.
int semitones(const Pitch &pitch);

// The key signature, in fifths, a transposing part shows for a concert key.
int transposed_key(const PartTransposition &transposition, int concert_fifths);
// The written pitch of a note in a part with this transposition when the concert key is
// `concert_fifths`. Without a transposition the written pitch is the stored pitch.
SpelledPitch written_pitch(const Note &note, const loia::Optional<PartTransposition> &transposition, int concert_fifths);

} // namespace mu::iex::mnxio::model

// === layout ===
// SPDX-License-Identifier: GPL-3.0-only
// System layouts flattened into staff and group spans. Ported from mnxdom's LayoutHelpers.h
// (MIT, Robert Patterson).



export namespace mu::iex::mnxio::model {

// A staff of a part.
struct StaffKey {
    loia::String part;
    int staff = 1;
    bool operator==(const StaffKey &) const = default;
};

// The part staves a layout staff shows, in source order, or nothing when a part staff appears
// more than once without a distinct voice on every occurrence.
loia::Optional<loia::Vec<StaffKey>> staff_keys(const Staff &staff);

// The layout's staves in visual (depth-first) order.
loia::Vec<const Staff *> flatten_staves(const SystemLayout &layout);

// How a group joins the barlines of its staves.
enum struct BarlineOverride {
    NONE,
    UNIFIED,
    MENSURSTRICH,
};

// Whether every staff in the group comes from one part.
bool is_part_group(const StaffGroup &group);
BarlineOverride barline_override(const StaffGroup &group);

// A staff or group of a flattened layout, covering staff indices [start, end].
struct LayoutSpan {
    enum struct Kind { STAFF, GROUP };
    Kind kind = Kind::STAFF;
    loia::usize start = 0;
    loia::usize end = 0;
    // The content tree level: groups at their container's depth, staves one deeper, so root-level
    // groups have depth 0 and ungrouped staves depth 1.
    loia::usize depth = 0;
    loia::Optional<loia::String> label;
    loia::Optional<StaffLabelref> labelref;
    loia::Optional<StaffSymbol> symbol;
    BarlineOverride barline = BarlineOverride::NONE;
    loia::Optional<loia::Vec<StaffKey>> sources; // staff spans only
};

// The spans of a layout sorted by start index, then depth (outer groups first). Groups without
// staves are skipped.
loia::Vec<LayoutSpan> layout_spans(const SystemLayout &layout);
// A layout synthesized from the parts: each part's staves, braced and unified when it has more
// than one.
loia::Vec<LayoutSpan> default_layout_spans(const Root &root);
// The layout that shows every part staff once, in part order, if there is one.
const SystemLayout *full_score_layout(const Root &root);

} // namespace mu::iex::mnxio::model

// === walk ===
// SPDX-License-Identifier: GPL-3.0-only
// Walking a sequence's content with MNX timing. Ported from mnxdom's WalkSequenceContent.h
// (MIT, Robert Patterson).



export namespace mu::iex::mnxio::model {

struct WalkContext {
    Rational elapsed;      // metric time from the start of the sequence
    Rational ratio{1};     // accumulated tuplet (and tremolo) time ratio
    bool in_grace = false; // inside grace note content
};

enum struct WalkControl {
    CONTINUE,
    SKIP_CHILDREN, // do not descend into this item's content
    STOP,          // end the walk; walk_sequence returns false
};

struct WalkHooks {
    // Called for every item of a content list (a sequence's or a tuplet's) before its children or
    // its time are taken. The events inside grace notes and tremolos are not content items; they
    // reach only on_event.
    loia::Optional<loia::FnRef<WalkControl(const SequenceItem &item, WalkContext &context)>> on_item = loia::nullopt;
    // Called for each event with its start and actual (ratio-scaled) duration; false stops.
    loia::Optional<loia::FnRef<bool(const Event &event, const Rational &start, const Rational &duration, WalkContext &context)>> on_event =
        loia::nullopt;
    // Called when the sequence is a full-measure rest; false stops.
    loia::Optional<loia::FnRef<bool(const FullMeasureRest &rest, const Rational &start, const Rational &duration, WalkContext &context)>>
        on_full_measure = loia::nullopt;
    // Called for every content list item after its children and its time.
    loia::Optional<loia::FnRef<void(const SequenceItem &item, WalkContext &context)>> on_after_item = loia::nullopt;
};

// Walks `sequence` in document order. Grace notes take no time; tuplets scale their content by
// outer / inner; a multi-note tremolo scales its events by 1 / multiple and always spans its
// outer value. `full_measure_length` is the length of a full-measure rest (the bar length).
// The document must have passed build_index. Returns false if a hook stopped the walk.
bool walk_sequence(const Sequence &sequence, const Rational &full_measure_length, const WalkHooks &hooks, WalkContext *context = nullptr);

} // namespace mu::iex::mnxio::model

// === index ===
// SPDX-License-Identifier: GPL-3.0-only
// The semantic index of an MNX document: the rules the schema cannot express, and the lookups
// the importer needs (see docs/mnx.md).



export namespace mu::iex::mnxio::model {

enum struct Severity : loia::u8 {
    ERROR,   // the document cannot be imported
    WARNING, // the document imports, but something is missing or ignored
};

// A semantic problem at a JSON pointer into the document.
struct Diagnostic {
    Severity severity = Severity::ERROR;
    loia::String pointer;
    loia::String message;
};

// Where an event sits in its sequence.
enum struct EventContainer : loia::u8 {
    SEQUENCE, // directly in the sequence content
    TUPLET,
    GRACE,
    TREMOLO, // a multi-note tremolo
};

// A rhythmic position in the global measure order. A grace index of 0 is the beat itself;
// grace notes before it count back from 1 (the one nearest the beat).
struct Position {
    loia::u32 measure = 0; // global measure index
    Rational fraction;     // within the measure
    loia::Optional<loia::u32> grace_index;
};

struct EventEntry {
    const Event *event = nullptr;
    loia::u32 part = 0;
    loia::u32 measure = 0;
    loia::u32 sequence = 0;
    EventContainer container = EventContainer::SEQUENCE;
    Rational start;    // metric time from the start of the measure
    Rational duration; // actual duration, with tuplet and tremolo ratios applied
    loia::u32 grace_index = 0;
    int ottava_shift = 0; // octaves to add to the written pitch for the sounding pitch (negated ottava)
    loia::String pointer;
};

template <class T>
struct NoteEntry {
    const T *note = nullptr;
    loia::u32 event = 0; // index into Index::events
    loia::u32 index = 0; // index within the event's notes or kit notes
};

struct BeamEntry {
    const Beam *beam = nullptr; // the top-level beam containing the event
    int start_level = 0;        // the shallowest beam level (1 = primary) that starts at the event, 0 if none
};

template <class Value>
using IdMap = loia::HashMap<loia::String, Value>;

// Lookups into a document. It points into the document's vectors, which must stay unchanged
// (moving the Root is fine; copying or mutating it is not) while the index is in use.
struct Index {
    loia::Vec<EventEntry> events; // document order
    loia::Vec<NoteEntry<Note>> notes;
    loia::Vec<NoteEntry<KitNote>> kit_notes;
    loia::HashMap<const Event *, loia::u32> event_of;
    IdMap<loia::u32> event_ids;
    IdMap<loia::u32> note_ids;
    IdMap<loia::u32> kit_note_ids;
    IdMap<loia::u32> measure_ids; // global measures
    IdMap<loia::u32> part_ids;
    IdMap<loia::u32> layout_ids;
    IdMap<BeamEntry> beams; // by event id
    loia::Vec<loia::String> lyric_line_order;
    loia::Vec<loia::Optional<loia::u32>> time_from; // per global measure: the measure whose time applies
    loia::Vec<loia::Optional<loia::u32>> key_from;  // per global measure: the measure whose key applies

    inline const EventEntry &entry(const Event &event) const { return events[event_of.at(&event)]; }

    const EventEntry *find_event(loia::StrView id) const;
    const NoteEntry<Note> *find_note(loia::StrView id) const;
    const NoteEntry<KitNote> *find_kit_note(loia::StrView id) const;
    loia::Optional<loia::u32> find_measure(loia::StrView id) const;
    loia::Optional<loia::u32> find_part(loia::StrView id) const;
    loia::Optional<loia::u32> find_layout(loia::StrView id) const;
    const BeamEntry *find_beam(loia::StrView event_id) const;
};

// -1, 0 or 1 as `lhs` is before, at or after `rhs`. With `rhs_includes_trailing_grace`, a right
// position on a beat (grace index 0) also covers the grace notes after it at the same fraction.
int compare(const Position &lhs, const Position &rhs, bool rhs_includes_trailing_grace = false);

struct IndexOptions {
    // Whether ottava spans honour the grace index and voice they target. The importer turns both
    // off because MuseScore cannot target grace notes or voices with ottavas.
    bool ottavas_respect_grace_targets = true;
    bool ottavas_respect_voice_targets = true;
};

struct Indexed {
    Index index;
    loia::Vec<Diagnostic> warnings;
};

// Checks the document's semantic rules and indexes it. Fails with every diagnostic (errors
// and warnings) when any error is found.
loia::Expected<Indexed, loia::Vec<Diagnostic>> build_index(const Root &root, const IndexOptions &options = {});

// The time signature and key in effect at a global measure, if any is set at or before it.
const Time *current_time(const Root &root, const Index &index, loia::u32 measure);
const Key *current_key(const Root &root, const Index &index, loia::u32 measure);
// The bar length at a global measure: its current time signature, or 4/4 without one.
Rational measure_length(const Root &root, const Index &index, loia::u32 measure);

} // namespace mu::iex::mnxio::model

// === document ===
// SPDX-License-Identifier: GPL-3.0-only
// Reading and writing MNX documents (see docs/mnx.md).



export namespace mu::iex::mnxio::model {

// Why a text is not an MNX document: invalid JSON or a schema violation.
struct ReadError {
    loia::String message;   // formatted error with line, column and the offending text
    loia::usize offset = 0; // byte offset of the error in the input
};

// Reads an MNX document. A leading UTF-8 byte order mark is skipped. The read enforces the
// MNX schema (docs/mnx.md lists the deliberate departures); it does not check the semantic
// rules, which build_index does.
loia::Expected<Root, ReadError> read_document(loia::StrView text);

// Writes a document as compact JSON, omitting absent optional members.
loia::String write_document(const Root &root);

// A document that passed reading and indexing, with its index and the warnings found. Its
// index points into `root`: move a Document, but do not copy it or change `root`.
struct Document {
    Root root;
    Index index;
    loia::Vec<Diagnostic> warnings;

    inline Document(Root root_in, Index index_in, loia::Vec<Diagnostic> warnings_in)
        : root(loia::move(root_in)), index(loia::move(index_in)), warnings(loia::move(warnings_in)) {}

    Document(Document &&) = default;
    Document &operator=(Document &&) = default;
    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;
};

// Why a text could not be loaded: a read error, or the semantic errors build_index found,
// one per line as "<pointer>: <message>".
struct LoadError {
    loia::String message;
};

// Reads and indexes an MNX document.
loia::Expected<Document, LoadError> load_document(loia::StrView text, const IndexOptions &options = {});

} // namespace mu::iex::mnxio::model
