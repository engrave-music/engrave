/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2021-2026 MuseScore Limited and others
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

module;
#include <loia/macros/assert.h>

#include "engrave/base/macros/global.h"

export module engrave.score.dom:infra_id;

import loia;
import engrave;
import engrave.base;
import engrave.draw;
import engrave.mpe;
import engrave.score.types;
import :fwd;

export namespace engrave::score {
enum class AuthoredChildRole : loia::u8 {
    NONE,
    STEM,
    HOOK,
    STEM_SLASH,
    DOT,
    PAREN_LEFT,
    PAREN_RIGHT,
    TUPLET_NUMBER,
    BEAM_FRAGMENT,
    SPANNER_SEGMENT,
    SEGMENT_TEXT,
    // Nested spanners use subordinal 0 for the parent, 1 for segment ordinals.
    HOLD_LINE,
    TAPPING_SLUR_ABOVE,
    TAPPING_SLUR_BELOW
};

// Direction qualifies the legacy fragment ordinal; it is not a system/page key.
struct AuthoredChildKey {
    AuthoredChildRole role = AuthoredChildRole::NONE;
    loia::u8 direction = 0;
    loia::u32 ordinal = 0;
    loia::u32 subordinal = 0;
    AuthoredChildKey() = default;

    inline AuthoredChildKey(AuthoredChildRole role, loia::u32 ordinal = 0, loia::u8 direction = 0, loia::u32 subordinal = 0)
        : role(role), direction(direction), ordinal(ordinal), subordinal(subordinal) {}

    bool operator==(const AuthoredChildKey &) const noexcept = default;

    inline loia::StrongOrdering operator<=>(const AuthoredChildKey &other) const noexcept {
        if (auto c = role <=> other.role; c != 0) return c;
        if (auto c = ordinal <=> other.ordinal; c != 0) return c;
        if (auto c = subordinal <=> other.subordinal; c != 0) return c;
        return direction <=> other.direction;
    }
};

enum class AuthoredOverrideUnit : loia::u8 { NATIVE, SPATIUM, MILLIMETRE };

struct AuthoredOverrideEntry {
    AuthoredChildKey child;
    Pid pid = Pid::END;
    PropertyValue value;
    PropertyFlags flags = PropertyFlags::NOSTYLE;
    AuthoredOverrideUnit unit = AuthoredOverrideUnit::NATIVE;
};

struct AuthoredOverrideCarrier {
    AuthoredChildKey child;
    ElementType type = ElementType::INVALID;
    EID legacy_eid = EID::invalid();
    track_idx_t track = engrave::base::nidx;
};

struct AuthoredOverrideTable {
    loia::Vec<AuthoredOverrideEntry> entries;
    loia::Vec<AuthoredOverrideCarrier> carriers;

    const AuthoredOverrideEntry *find(AuthoredChildKey child, Pid pid) const;
    void set(AuthoredOverrideEntry entry);
    void erase(AuthoredChildKey child, Pid pid);
    const AuthoredOverrideCarrier *carrier(AuthoredChildKey child) const;
    void set_carrier(AuthoredOverrideCarrier carrier);
    void erase_carrier(AuthoredChildKey child);
    bool has_entries(AuthoredChildKey child) const;
};

loia::usize spanner_segment_bound(const Spanner &spanner);
bool valid_child_key(const EngravingItem &owner, AuthoredChildKey key);
bool nested_spanner_role(AuthoredChildRole role);
AuthoredOverrideTable *authored_override_table(EngravingItem *owner);
const AuthoredOverrideTable *authored_override_table(const EngravingItem *owner);
// Values use engine property units; the table retains normalized wire coordinates.
loia::Optional<PropertyValue> child_override(const EngravingItem &owner, AuthoredChildKey key, Pid pid);
bool set_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags);
bool load_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid, const PropertyValue &value, PropertyFlags flags);
bool reset_child_override(EngravingItem &owner, AuthoredChildKey key, Pid pid);
void apply_dot_overrides(const EngravingItem &owner, loia::u32 ordinal, NoteDotData &dot);
void apply_stem_overrides(const Chord &chord, ChordStemData &stem);
void apply_hook_overrides(const Chord &chord, ChordHookData &hook);
void apply_stem_slash_overrides(const Chord &chord, ChordStemSlashData &slash);
void apply_chord_parenthesis_overrides(const Chord &chord, loia::u32 group_idx, bool is_left, const NoteParenthesisInfo &info,
                                       ParenthesisData &paren);
void apply_value_text_overrides(const EngravingItem &owner, AuthoredChildKey key, ValueTextData &text);
void apply_slur_tie_segment_overrides(const EngravingItem &owner, AuthoredChildKey key, SlurTieSegmentData &seg);
void apply_tapping_half_slur_overrides(const Tapping &tapping, AuthoredChildRole role, bool tab_staff, TappingHalfSlurData &slur);
void apply_line_segment_overrides(const SLine &owner, AuthoredChildKey key, LineSegmentDataBase &seg);
void apply_guitar_bend_segment_overrides(const GuitarBend &owner, AuthoredChildKey key, GuitarBendSegmentData &seg);
void apply_guitar_bend_hold_overrides(const GuitarBend &bend);
void apply_guitar_bend_hold_segment_overrides(const GuitarBend &bend, loia::u32 seg_idx, GuitarBendHoldSegmentData &seg);
void clone_authored_overrides(AuthoredOverrideTable &destination, const AuthoredOverrideTable &source, EIDRegister &registry);

} // namespace engrave::score

export namespace engrave::score {

static_assert(tot_element_types <= 255, "ElementType must fit in the 8-bit DomId type tag");

enum class DomPoolKind : loia::u8 {
    Heap = 0,
    AuthoredPool = 1,
    LayoutPool = 2,
};

struct DomId {
    static constexpr loia::u32 layout_pool_bit = 0x80000000u;
    static constexpr loia::u32 slot_mask = 0x7FFFFFFFu;
    static constexpr loia::u32 gen_mask = 0x00FFFFFFu;
    static constexpr loia::u32 max_generation = 0x00FFFFFFu;
    static constexpr loia::u32 type_shift = 24u;

    loia::u32 slot = 0;
    loia::u32 gen_type = 0;

    constexpr bool is_null() const noexcept { return (slot & slot_mask) == 0; }

    explicit constexpr operator bool() const noexcept { return !is_null(); }

    constexpr bool is_layout_pool() const noexcept { return (slot & layout_pool_bit) != 0; }

    constexpr loia::u32 index() const noexcept {
        LOIA_DEBUG_ASSERT(!is_null());
        return (slot & slot_mask) - 1u;
    }

    constexpr loia::u32 generation() const noexcept { return gen_type & gen_mask; }

    constexpr ElementType type() const noexcept { return static_cast<ElementType>(gen_type >> type_shift); }

    static constexpr DomId make(loia::u32 slot1, loia::u32 gen, ElementType type, bool layout_pool = false) noexcept {
        LOIA_DEBUG_ASSERT(slot1 != 0 && (slot1 & layout_pool_bit) == 0);
        LOIA_DEBUG_ASSERT(gen >= 1u && gen <= max_generation);
        return DomId{
            slot1 | (layout_pool ? layout_pool_bit : 0u),
            (static_cast<loia::u32>(static_cast<unsigned char>(type)) << type_shift) | (gen & gen_mask),
        };
    }

    constexpr auto operator<=>(const DomId &) const noexcept = default;
};

static_assert(sizeof(DomId) == 8 && alignof(DomId) == 4);

template <typename T>
struct DomHandle {
    DomId id{};

    constexpr DomHandle() noexcept = default;

    explicit constexpr DomHandle(DomId raw) noexcept : id(raw) {}

    template <typename U, loia::enable_if_t<!loia::is_same_v<T, U> && loia::is_base_of_v<T, U>, int> = 0>
    constexpr DomHandle(DomHandle<U> other) noexcept : id(other.id) {}

    template <typename Derived>
    constexpr DomHandle<Derived> as() const noexcept {
        static_assert(loia::is_base_of_v<T, Derived>);
        return DomHandle<Derived>{id};
    }

    constexpr bool is_null() const noexcept { return id.is_null(); }

    constexpr bool is_layout_pool() const noexcept { return id.is_layout_pool(); }

    explicit constexpr operator bool() const noexcept { return static_cast<bool>(id); }

    constexpr loia::u32 index() const noexcept { return id.index(); }

    constexpr loia::u32 generation() const noexcept { return id.generation(); }

    constexpr ElementType type() const noexcept { return id.type(); }

    constexpr auto operator<=>(const DomHandle &) const noexcept = default;
};

using ObjectId = DomHandle<EngravingObject>;
using ItemId = DomHandle<EngravingItem>;
using ScoreId = DomHandle<Score>;
using MasterScoreId = DomHandle<MasterScore>;
using DummyParentId = DomHandle<DummyParent>;
using NoteId = DomHandle<Note>;
using ChordId = DomHandle<Chord>;
using RestId = DomHandle<Rest>;
using ChordRestId = DomHandle<ChordRest>;
using DurationElementId = DomHandle<DurationElement>;
using SegmentId = DomHandle<Segment>;
using MeasureId = DomHandle<Measure>;
using MeasureBaseId = DomHandle<MeasureBase>;
using MeasureNumberId = DomHandle<MeasureNumber>;
using MMRestRangeId = DomHandle<MMRestRange>;
using SpacerId = DomHandle<Spacer>;
using TextId = DomHandle<Text>;
using BracketItemId = DomHandle<BracketItem>;
using SystemDividerId = DomHandle<SystemDivider>;
using SpannerId = DomHandle<Spanner>;
using TupletId = DomHandle<Tuplet>;
using BeamId = DomHandle<Beam>;
using ArpeggioId = DomHandle<Arpeggio>;
using ArticulationId = DomHandle<Articulation>;
using AccidentalId = DomHandle<Accidental>;
using BSymbolId = DomHandle<BSymbol>;
using DeadSlappedId = DomHandle<DeadSlapped>;
using FiguredBassItemId = DomHandle<FiguredBassItem>;
using HarmonyId = DomHandle<Harmony>;
using LyricsLineId = DomHandle<LyricsLine>;
using OrnamentId = DomHandle<Ornament>;
using ParenthesisId = DomHandle<Parenthesis>;
using SoundFlagId = DomHandle<SoundFlag>;
using TremoloSingleChordId = DomHandle<TremoloSingleChord>;
using TremoloTwoChordId = DomHandle<TremoloTwoChord>;
using StaffId = DomHandle<Staff>;
using PartId = DomHandle<Part>;
using SharedPartId = DomHandle<SharedPart>;
using TieId = DomHandle<Tie>;
using SlurId = DomHandle<Slur>;
using LyricsId = DomHandle<Lyrics>;
using HairpinId = DomHandle<Hairpin>;
using HarpPedalDiagramId = DomHandle<HarpPedalDiagram>;
using StringTuningsId = DomHandle<StringTunings>;
using TimeSigId = DomHandle<TimeSig>;

static_assert(sizeof(ObjectId) == 8 && alignof(ObjectId) == 4);
static_assert(sizeof(NoteId) == 8 && alignof(NoteId) == 4);

template <typename T>
T *resolve_dom_handle(const Score *score, DomHandle<T> h) noexcept;

template <typename T>
struct DomHandleRange {
    using value_type = T *;
    using size_type = loia::usize;
    using difference_type = loia::isize;

    struct Iterator {
        using value_type = T *;
        using difference_type = loia::isize;
        using pointer = void;
        using reference = T *;

        constexpr Iterator() noexcept = default;

        constexpr Iterator(const Score *score, const DomHandle<T> *ptr) noexcept : score_(score), ptr_(ptr) {}

        T *operator*() const noexcept { return resolve_dom_handle(score_, *ptr_); }

        T *operator[](difference_type n) const noexcept { return resolve_dom_handle(score_, ptr_[n]); }

        constexpr Iterator &operator++() noexcept {
            ++ptr_;
            return *this;
        }

        constexpr Iterator operator++(int) noexcept {
            Iterator tmp = *this;
            ++ptr_;
            return tmp;
        }

        constexpr Iterator &operator--() noexcept {
            --ptr_;
            return *this;
        }

        constexpr Iterator operator--(int) noexcept {
            Iterator tmp = *this;
            --ptr_;
            return tmp;
        }

        constexpr Iterator &operator+=(difference_type n) noexcept {
            ptr_ += n;
            return *this;
        }

        constexpr Iterator &operator-=(difference_type n) noexcept {
            ptr_ -= n;
            return *this;
        }

        friend constexpr Iterator operator+(Iterator it, difference_type n) noexcept { return it += n; }

        friend constexpr Iterator operator+(difference_type n, Iterator it) noexcept { return it += n; }

        friend constexpr Iterator operator-(Iterator it, difference_type n) noexcept { return it -= n; }

        friend constexpr difference_type operator-(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ - b.ptr_; }

        friend constexpr bool operator==(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ == b.ptr_; }

        friend constexpr loia::StrongOrdering operator<=>(const Iterator &a, const Iterator &b) noexcept { return a.ptr_ <=> b.ptr_; }

    private:
        const Score *score_ = nullptr;
        const DomHandle<T> *ptr_ = nullptr;
    };

    constexpr DomHandleRange() noexcept = default;

    constexpr DomHandleRange(const Score *score, loia::Span<const DomHandle<T>> handles) noexcept : score_(score), handles_(handles) {}

    constexpr Iterator begin() const noexcept { return Iterator(score_, handles_.data()); }

    constexpr Iterator end() const noexcept { return Iterator(score_, handles_.data() + handles_.size()); }

    constexpr Iterator cbegin() const noexcept { return begin(); }

    constexpr Iterator cend() const noexcept { return end(); }

    constexpr loia::usize size() const noexcept { return handles_.size(); }

    constexpr bool empty() const noexcept { return handles_.empty(); }

    T *operator[](loia::usize idx) const noexcept { return resolve_dom_handle(score_, handles_[idx]); }

    T *front() const noexcept { return resolve_dom_handle(score_, handles_.front()); }

    T *back() const noexcept { return resolve_dom_handle(score_, handles_.back()); }

    constexpr loia::Span<const DomHandle<T>> handles() const noexcept { return handles_; }

    loia::Vec<T *> to_vec() const {
        loia::Vec<T *> out;
        out.reserve(handles_.size());
        for (DomHandle<T> h : handles_) {
            out.push_back(resolve_dom_handle(score_, h));
        }
        return out;
    }

private:
    const Score *score_ = nullptr;
    loia::Span<const DomHandle<T>> handles_{};
};

} // namespace engrave::score

export namespace loia {
template <>
struct Hash<engrave::score::DomId> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const engrave::score::DomId &id) const noexcept {
        const u64 packed = (static_cast<u64>(id.gen_type) << 32) | static_cast<u64>(id.slot);
        return hash_u64(packed);
    }
};

template <typename T>
struct Hash<engrave::score::DomHandle<T>> {
    using is_avalanching = void;

    [[nodiscard]] u64 operator()(const engrave::score::DomHandle<T> &h) const noexcept { return Hash<engrave::score::DomId>{}(h.id); }
};
} // namespace loia

export namespace engrave::score {

struct ElementTypeTraits {
    bool is_engraving_item = true;
    bool is_text_base = false;
    bool allow_time_anchor = false;
    bool position_relative_to_notehead_rest = false;
    bool is_in_spanner_map = true;
    bool can_be_excluded_from_other_parts = false;
    bool has_voice_assignment_properties = false;
    unsigned char spanner_anchor = 0; // matches Spanner::Anchor (0=SEGMENT, 1=MEASURE, 2=CHORDREST, 3=NOTE)
    Sid default_pos_above = Sid::NOSTYLE;
    Sid default_pos_below = Sid::NOSTYLE;
};

extern constinit const loia::Array<ElementTypeTraits, 256> g_element_type_traits;

inline const ElementTypeTraits &element_type_traits(ElementType type) noexcept {
    return g_element_type_traits[static_cast<unsigned char>(type)];
}

} // namespace engrave::score

export namespace engrave::score {

//---------------------------------------------------------
//   Location
//---------------------------------------------------------

struct Location {
    constexpr Location(int staff, int voice, int measure, Fraction frac, int grace_index, int note, bool rel)
        : staff_(staff), voice_(voice), measure_(measure), frac_(frac), grace_index_(grace_index), note_(note), rel_(rel) {}

    static constexpr Location absolute() {
        constexpr int int_min = loia::min_value<int>();
        return Location(int_min, int_min, int_min, Fraction(int_min, 1), int_min, int_min, false);
    }

    static constexpr Location relative() { return Location(0, 0, 0, Fraction(0, 1), loia::min_value<int>(), 0, true); }

    void to_absolute(const Location &ref);
    void to_relative(const Location &ref);

    inline bool is_absolute() const { return !rel_; }

    inline bool is_relative() const { return rel_; }

    inline int staff() const { return staff_; }

    inline void set_staff(int staff) { staff_ = staff; }

    inline int voice() const { return voice_; }

    inline void set_voice(int voice) { voice_ = voice; }

    int track() const;
    void set_track(int track);

    inline int measure() const { return measure_; }

    inline void set_measure(int measure) { measure_ = measure; }

    inline Fraction frac() const { return frac_; }

    inline void set_frac(Fraction frac) { frac_ = frac; }

    inline int grace_index() const { return grace_index_; }

    inline void set_grace_index(int index) { grace_index_ = index; }

    inline int note() const { return note_; }

    inline void set_note(int note) { note_ = note; }

    void fill_for_element(const EngravingItem *e, bool absfrac = true);
    void fill_position_for_element(const EngravingItem *e, bool absfrac = true);
    static Location for_element(const EngravingItem *e, bool absfrac = true);
    static Location position_for_element(const EngravingItem *e, bool absfrac = true);
    static PropertyValue get_location_property(Pid pid, const EngravingItem *start, const EngravingItem *end);

    inline void set_is_time_tick(bool v) { is_time_tick_ = v; }

    inline bool is_time_tick() const { return is_time_tick_; }

    bool operator==(const Location &other) const;

private:

    static int track(const EngravingItem *e);
    static int measure(const EngravingItem *e);
    static int grace_index(const EngravingItem *e);
    static int note(const EngravingItem *e);

    int staff_ = 0;
    int voice_ = 0;
    int measure_ = 0;
    Fraction frac_;
    int grace_index_ = 0;
    int note_ = 0;
    bool rel_ = false;
    bool is_time_tick_ = false;
};
} // namespace engrave::score

export namespace engrave::score {
inline constexpr loia::usize voices = 4;

inline constexpr track_idx_t staff2track(staff_idx_t staff_idx, voice_idx_t voice_idx = 0) {
    return staff_idx != engrave::base::nidx ? staff_idx * ::engrave::score::voices + voice_idx : engrave::base::nidx;
}

inline constexpr staff_idx_t track2staff(track_idx_t track) {
    return track != engrave::base::nidx ? track / ::engrave::score::voices : engrave::base::nidx;
}

inline constexpr voice_idx_t track2voice(track_idx_t track) {
    return track != engrave::base::nidx ? track % ::engrave::score::voices : engrave::base::nidx;
}

inline constexpr track_idx_t track_zero_voice(track_idx_t track) {
    return track != engrave::base::nidx ? (track / ::engrave::score::voices) * ::engrave::score::voices : engrave::base::nidx;
}

inline constexpr bool is_up_voice(voice_idx_t voice_idx) { return !(voice_idx & 1); }

inline constexpr bool is_down_voice(voice_idx_t voice_idx) { return voice_idx & 1; }

inline constexpr int max_headers = 3;
inline constexpr int max_footers = 3;

// UNIVERSAL UNITS
inline constexpr double inch = 25.4; // millimitres per inch
inline constexpr double ppi = 72.0;  // typographical points per inch

// INTERNAL DRAWING UNITS
inline constexpr double dpi = 1200;
inline constexpr double dpmm = ::engrave::score::dpi / ::engrave::score::inch;

inline constexpr int max_staves = 4;

inline constexpr int invalid_string_index = -1; // no ordinal for a physical string (0 = topmost in instrument)
inline constexpr int invalid_fret_index = -1;   // no ordinal for a fret

inline constexpr engrave::base::ID invalid_id = 0;

//---------------------------------------------------------
//   TransposeDirection
//---------------------------------------------------------

enum class TransposeDirection : char { UP, DOWN, CLOSEST, UNKNOWN };

//---------------------------------------------------------
//   TransposeMode
//---------------------------------------------------------

enum class TransposeMode : char { TO_KEY, BY_INTERVAL, DIATONICALLY, UNKNOWN };

//---------------------------------------------------------
//   OffsetType
//---------------------------------------------------------

enum class OffsetType : unsigned char {
    ABS,    ///< offset in point units
    SPATIUM ///< offset in staff space units
};

//---------------------------------------------------------
//   MScoreError
//---------------------------------------------------------

enum class MsError : unsigned char {
    MS_NO_ERROR,
    CANNOT_INSERT_TUPLET,
    CANNOT_SPLIT_TUPLET,
    CANNOT_SPLIT_MEASURE_FIRST_BEAT,
    CANNOT_SPLIT_MEASURE_TUPLET,
    INSUFFICIENT_MEASURES,
    CANNOT_SPLIT_MEASURE_REPEAT,
    CANNOT_SPLIT_MEASURE_TOO_SHORT,
    CANNOT_REMOVE_TIME_TUPLET,
    CANNOT_REMOVE_TIME_MEASURE_REPEAT,
    NO_DEST,
    SOURCE_PARTIAL_TUPLET,
    DEST_TUPLET,
    TUPLET_CROSSES_BAR,
    DEST_LOCAL_TIME_SIGNATURE,
    SOURCE_PARTIAL_TREMOLO,
    DEST_TREMOLO,
    NO_MIME,
    DEST_NO_CR,
    CANNOT_CHANGE_LOCAL_TIMESIG_MEASURE_NOT_EMPTY,
    CANNOT_CHANGE_LOCAL_TIMESIG_HAS_EXCERPTS,
    CORRUPTED_MEASURE,
    CANNOT_REMOVE_KEY_SIG,
    CANNOT_JOIN_MEASURE_STAFFTYPE_CHANGE,
    TRANSPOSE_NO_FRET_DIAGRAM,
    CANNOT_EXPLODE_IMPLODE_LOCAL_TIMESIG,
};

/// \cond PLUGIN_API \private \endcond
struct MScoreError {
    MsError no;
    const char *group;
    const char *txt;
};

//---------------------------------------------------------
//   MScore
//    MuseScore application object
//---------------------------------------------------------

struct MScore {
    static constexpr bool vertical_orientation() { return false; }

    static constexpr int pedal_events_min_ticks = 1;

    static constexpr bool no_horizontal_stretch = false;
    static constexpr bool no_vertical_stretch = false;
    static constexpr bool use_fallback_font = true;
    static constexpr bool debug_mode = false;
    // Legacy MuseScore unit-test mode: skips pitch/tpc repair on read, the MusicXML
    // title-frame fit, and environment-dependent writer output. Only test code sets it.
    static bool test_mode;
    // Sequential element ids instead of random ones (EngineOptions::deterministic_ids).
    // Changes nothing but the ids.
    static bool deterministic_ids;
    static constexpr bool test_write_style_to_score = true;

    static constexpr bool save_template_mode = false;

    static constexpr bool no_images = false;

    static constexpr double vertical_page_gap = 0.35 * ::engrave::score::dpmm;
    static constexpr double horizontal_page_gap_even = 0.07 * ::engrave::score::dpmm;
    static constexpr double horizontal_page_gap_odd = 3.5 * ::engrave::score::dpmm;

    static loia::StrView error_to_string(MsError err);
};

inline loia::Unexpected<engrave::Error> edit_rejected(MsError err) {
    return loia::Unexpected(engrave::Error{
        engrave::ErrorCode::EDIT_REJECTED,
        loia::format("the engine refused it: {}", MScore::error_to_string(err)),
    });
}
} // namespace engrave::score

export namespace engrave::score {
template <typename Data>
struct Notifier;

//---------------------------------------------------------
//   Listener
//---------------------------------------------------------

template <typename Data>
struct Listener {

public:
    Listener() = default;

    Listener(Notifier<Data> *n) : notifier_(n) {}

    // do not copy notifier attachment
    Listener(const Listener<Data> &) {}

    Listener(Listener<Data> &&);

    Listener &operator=(const Listener<Data> &) { return *this; }

    Listener &operator=(Listener &&);
    virtual ~Listener();

    void set_notifier(Notifier<Data> *n);

    void detach_notifier(Notifier<Data> *n) {
        if (notifier_ == n) {
            set_notifier(nullptr);
        }
    }

    Notifier<Data> *notifier() { return notifier_; }

    const Notifier<Data> *notifier() const { return notifier_; }

    virtual void receive(Data d) = 0;

    template <typename T>
    friend void swap(Listener<T> &l1, Listener<T> &l2);

private:
    Notifier<Data> *notifier_ = nullptr;
};

//---------------------------------------------------------
//   Notifier
//---------------------------------------------------------

template <typename Data>
struct Notifier {
    Notifier() noexcept = default;

    // do not copy listeners list
    Notifier(const Notifier<Data> &) noexcept {}

    Notifier &operator=(const Notifier<Data> &) noexcept { return *this; }

    Notifier(Notifier<Data> &&) noexcept {}

    Notifier &operator=(Notifier<Data> &&) noexcept { return *this; }

    ~Notifier() noexcept {
        at_change_ = true; // we don't need to update listeners list anymore
        for (Listener<Data> *l : listeners_) {
            l->detach_notifier(this);
        }
    }

    void add_listener(Listener<Data> *l) {
        if (at_change_ || !l) {
            return;
        }
        at_change_ = true;
        listeners_.push_back(l);
        l->set_notifier(this);
        at_change_ = false;
    }

    void remove_listener(Listener<Data> *l) {
        if (at_change_ || !l) {
            return;
        }
        at_change_ = true;
        listeners_.erase_if([l](Listener<Data> *item) noexcept { return item == l; });
        l->detach_notifier(this);
        at_change_ = false;
    }

    void notify(Data d) const {
        for (Listener<Data> *l : listeners_) {
            l->receive(d);
        }
    }

private:

    loia::Vec<Listener<Data> *> listeners_;
    bool at_change_ = false;
};

template <typename Data>
Listener<Data>::Listener(Listener<Data> &&other) {
    if (Notifier<Data> *n = other.notifier()) {
        n->remove_listener(other);
        set_notifier(n);
    }
}

template <typename Data>
Listener<Data> &Listener<Data>::operator=(Listener<Data> &&other) {
    if (Notifier<Data> *n = other.notifier()) {
        n->remove_listener(other);
        set_notifier(n);
    } else {
        set_notifier(nullptr);
    }

    return *this;
}

template <typename Data>
Listener<Data>::~Listener() {
    if (notifier_) {
        notifier_->remove_listener(this);
    }
}

template <typename Data>
void Listener<Data>::set_notifier(Notifier<Data> *n) {
    if (n == notifier_) {
        return;
    }
    Notifier<Data> *old_notifier = notifier_;
    notifier_ = n;
    if (old_notifier) {
        old_notifier->remove_listener(this);
    }
    if (notifier_) {
        notifier_->add_listener(this);
    }
}

template <typename Data>
void swap(Listener<Data> &l1, Listener<Data> &l2) {
    Notifier<Data> *n1 = l1.notifier();
    Notifier<Data> *n2 = l2.notifier();
    l1.set_notifier(n2);
    l2.set_notifier(n1);
}
} // namespace engrave::score

export namespace engrave::score {

// Move-only pointer owning an object allocated with `new` (e.g. Factory / clone).
// Uses `delete` rather than `loia::free_bytes` so allocator pairing stays exact,
// and automatically routes through EngravingObject's destroying delete.
template <typename T>
struct OwnedPtr {
    using trivially_relocatable_self = OwnedPtr;

    constexpr OwnedPtr() noexcept = default;

    constexpr OwnedPtr(loia::nullptr_t) noexcept {}

    explicit constexpr OwnedPtr(T *ptr) noexcept : ptr_(ptr) {}

    OwnedPtr(const OwnedPtr &) = delete;
    OwnedPtr &operator=(const OwnedPtr &) = delete;

    constexpr OwnedPtr(OwnedPtr &&other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }

    template <typename U>
        requires(loia::is_convertible_v<U *, T *> && (loia::is_same_v<loia::remove_cv_t<U>, loia::remove_cv_t<T>> ||
                                                      loia::is_base_of_v<EngravingObject, T> || __is_polymorphic(T)))
    constexpr OwnedPtr(OwnedPtr<U> &&other) noexcept : ptr_(other.release()) {}

    OwnedPtr &operator=(OwnedPtr &&other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    template <typename U>
        requires(loia::is_convertible_v<U *, T *> && (loia::is_same_v<loia::remove_cv_t<U>, loia::remove_cv_t<T>> ||
                                                      loia::is_base_of_v<EngravingObject, T> || __is_polymorphic(T)))
    OwnedPtr &operator=(OwnedPtr<U> &&other) noexcept {
        reset(other.release());
        return *this;
    }

    OwnedPtr &operator=(loia::nullptr_t) noexcept {
        reset();
        return *this;
    }

    ~OwnedPtr() noexcept { delete ptr_; }

    void reset(T *ptr = nullptr) noexcept {
        T *old = ptr_;
        ptr_ = ptr;
        delete old;
    }

    [[nodiscard]] T *release() noexcept {
        T *old = ptr_;
        ptr_ = nullptr;
        return old;
    }

    constexpr T *get() const noexcept { return ptr_; }

    constexpr T &operator*() const noexcept { return *ptr_; }

    constexpr T *operator->() const noexcept { return ptr_; }

    explicit constexpr operator bool() const noexcept { return ptr_ != nullptr; }

    friend constexpr bool operator==(const OwnedPtr &a, const OwnedPtr &b) noexcept { return a.ptr_ == b.ptr_; }

    friend constexpr bool operator==(const OwnedPtr &a, loia::nullptr_t) noexcept { return a.ptr_ == nullptr; }

private:
    T *ptr_ = nullptr;
};

template <typename T, typename... Args>
[[nodiscard]] OwnedPtr<T> make_owned(Args &&...args) {
    return OwnedPtr<T>(new T(static_cast<Args &&>(args)...));
}
} // namespace engrave::score

export namespace engrave::score {

struct SmallLinkList {
    static constexpr loia::usize inline_capacity = 8;

    using value_type = EngravingObject *;
    using iterator = EngravingObject **;
    using const_iterator = EngravingObject *const *;

    SmallLinkList() = default;
    SmallLinkList(const SmallLinkList &) = default;
    SmallLinkList &operator=(const SmallLinkList &) = default;

    inline SmallLinkList(SmallLinkList &&other) noexcept
        : inline_(other.inline_), overflow_(loia::move(other.overflow_)), size_(other.size_) {
        other.overflow_.clear();
        other.size_ = 0;
    }

    inline SmallLinkList &operator=(SmallLinkList &&other) noexcept {
        if (this == &other) {
            return *this;
        }
        inline_ = other.inline_;
        overflow_ = loia::move(other.overflow_);
        size_ = other.size_;
        other.overflow_.clear();
        other.size_ = 0;
        return *this;
    }

    template <typename It>
    SmallLinkList(It first, It last) {
        for (; first != last; ++first) {
            push_back(*first);
        }
    }

    inline void push_back(EngravingObject *item) {
        if (!overflow_.empty()) {
            overflow_.push_back(item);
            size_ = overflow_.size();
            return;
        }
        if (size_ < inline_capacity) {
            inline_[size_++] = item;
            return;
        }
        overflow_.reserve(inline_capacity * 2);
        overflow_.assign(inline_.begin(), inline_.end());
        overflow_.push_back(item);
        size_ = overflow_.size();
    }

    inline EngravingObject **data() noexcept { return overflow_.empty() ? inline_.data() : overflow_.data(); }

    inline EngravingObject *const *data() const noexcept { return overflow_.empty() ? inline_.data() : overflow_.data(); }

    inline iterator begin() noexcept { return data(); }

    inline iterator end() noexcept { return data() + size_; }

    inline const_iterator begin() const noexcept { return data(); }

    inline const_iterator end() const noexcept { return data() + size_; }

    inline const_iterator cbegin() const noexcept { return begin(); }

    inline const_iterator cend() const noexcept { return end(); }

    inline loia::usize size() const noexcept { return size_; }

    inline bool empty() const noexcept { return size_ == 0; }

    inline EngravingObject *&front() noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[0];
    }

    inline EngravingObject *front() const noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[0];
    }

    inline EngravingObject *&back() noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[size_ - 1];
    }

    inline EngravingObject *back() const noexcept {
        LOIA_DEBUG_ASSERT(size_ > 0);
        return data()[size_ - 1];
    }

    inline EngravingObject *&operator[](loia::usize index) noexcept {
        LOIA_DEBUG_ASSERT(index < size_);
        return data()[index];
    }

    inline EngravingObject *operator[](loia::usize index) const noexcept {
        LOIA_DEBUG_ASSERT(index < size_);
        return data()[index];
    }

    inline const_iterator find(const EngravingObject *item) const noexcept { return loia::find(begin(), end(), item); }

    inline bool contains(const EngravingObject *item) const noexcept { return find(item) != end(); }

private:
    loia::Array<EngravingObject *, inline_capacity> inline_{};
    loia::Vec<EngravingObject *> overflow_;
    loia::usize size_ = 0;
};
} // namespace engrave::score

export namespace engrave::score {

// The engine services a score uses. The engine context owns the only instance
// and outlives every score built with it; scores keep a reference.
struct EngravingServices {
    // Borrowed from the context; null only during initialization or teardown.
    EngravingConfiguration *configuration = nullptr;
    EngravingFontsProvider *engraving_fonts = nullptr;
    rendering::score::ScoreRenderer *renderer = nullptr;
};
} // namespace engrave::score

export namespace engrave::score {
void report_bad_cast(const char *from, const char *to, const char *file, int line);

template <typename T>
constexpr const char *type_name() noexcept {
    return __PRETTY_FUNCTION__;
}

// An inherited classof still tests the declaring class's exact tag.
template <typename T>
concept DeclaresItemType = requires(const T &item) {
    requires loia::is_same_v<decltype(&T::declared_item_type), decltype(item.declared_item_type()) (T::*)() const noexcept>;
};

template <typename Tag>
constexpr bool is_text_line_base_concrete_type(Tag type) noexcept {
    switch (type) {
        case Tag::HAIRPIN:
        case Tag::LET_RING:
        case Tag::GRADUAL_TEMPO_CHANGE:
        case Tag::TEXTLINE:
        case Tag::OTTAVA:
        case Tag::PALM_MUTE:
        case Tag::PICK_SCRAPE:
        case Tag::WHAMMY_BAR:
        case Tag::RASGUEADO:
        case Tag::HARMONIC_MARK:
        case Tag::PEDAL:
        case Tag::VOLTA:
        case Tag::NOTELINE: return true;
        default: return false;
    }
}

template <typename Tag>
constexpr bool is_s_line_concrete_type(Tag type) noexcept {
    switch (type) {
        case Tag::TRILL:
        case Tag::GLISSANDO:
        case Tag::VIBRATO:
        case Tag::GUITAR_BEND:
        case Tag::LYRICSLINE:
        case Tag::PARTIAL_LYRICSLINE: return true;
        default: return is_text_line_base_concrete_type(type);
    }
}

template <typename Tag>
constexpr bool is_text_base_concrete_type(Tag type) noexcept {
    switch (type) {
        case Tag::TEXT:
        case Tag::LYRICS:
        case Tag::DYNAMIC:
        case Tag::EXPRESSION:
        case Tag::FINGERING:
        case Tag::HARMONY:
        case Tag::MARKER:
        case Tag::JUMP:
        case Tag::STAFF_TEXT:
        case Tag::STAVE_SHARING_LABEL:
        case Tag::SYSTEM_TEXT:
        case Tag::TRIPLET_FEEL:
        case Tag::PLAY_COUNT_TEXT:
        case Tag::PLAYTECH_ANNOTATION:
        case Tag::CAPO:
        case Tag::STRING_TUNINGS:
        case Tag::REHEARSAL_MARK:
        case Tag::INSTRUMENT_CHANGE:
        case Tag::FIGURED_BASS:
        case Tag::TEMPO_TEXT:
        case Tag::INSTRUMENT_NAME:
        case Tag::MEASURE_NUMBER:
        case Tag::MMREST_RANGE:
        case Tag::STICKING:
        case Tag::HARP_DIAGRAM:
        case Tag::TAPPING_TEXT: return true;
        default: return false;
    }
}

template <typename T, typename From>
    requires DeclaresItemType<T> || loia::is_same_v<T, ChordRest> || loia::is_same_v<T, MeasureBase> || loia::is_same_v<T, SLine> ||
             loia::is_same_v<T, Spanner> || loia::is_same_v<T, StaffTextBase> || loia::is_same_v<T, TextBase> ||
             loia::is_same_v<T, TextLineBase>
bool item_type_allows(const From *item) noexcept {
    const auto type = item->type();
    using Tag = decltype(type);
    if constexpr (loia::is_same_v<T, Arpeggio>) {
        return type == Tag::ARPEGGIO || type == Tag::CHORD_BRACKET;
    } else if constexpr (loia::is_same_v<T, Articulation>) {
        return type == Tag::ARTICULATION || type == Tag::ORNAMENT || type == Tag::TAPPING;
    } else if constexpr (loia::is_same_v<T, BeamBase>) {
        return type == Tag::BEAM || type == Tag::TREMOLO_TWOCHORD;
    } else if constexpr (loia::is_same_v<T, ChordRest>) {
        return type == Tag::CHORD || type == Tag::REST || type == Tag::MMREST || type == Tag::MEASURE_REPEAT;
    } else if constexpr (loia::is_same_v<T, LyricsLine>) {
        return type == Tag::LYRICSLINE || type == Tag::PARTIAL_LYRICSLINE;
    } else if constexpr (loia::is_same_v<T, MeasureBase>) {
        return type == Tag::MEASURE || type == Tag::HBOX || type == Tag::VBOX || type == Tag::TBOX || type == Tag::FBOX;
    } else if constexpr (loia::is_same_v<T, Part>) {
        return type == Tag::PART || type == Tag::SHARED_PART;
    } else if constexpr (loia::is_same_v<T, Rest>) {
        return type == Tag::REST || type == Tag::MMREST || type == Tag::MEASURE_REPEAT;
    } else if constexpr (loia::is_same_v<T, SLine>) {
        return is_s_line_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, Slur>) {
        return type == Tag::SLUR || type == Tag::HAMMER_ON_PULL_OFF;
    } else if constexpr (loia::is_same_v<T, Spanner>) {
        return type == Tag::SLUR || type == Tag::HAMMER_ON_PULL_OFF || type == Tag::TIE || type == Tag::LAISSEZ_VIB ||
               type == Tag::PARTIAL_TIE || is_s_line_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, StaffTextBase>) {
        return type == Tag::STAFF_TEXT || type == Tag::STAVE_SHARING_LABEL || type == Tag::SYSTEM_TEXT || type == Tag::TRIPLET_FEEL ||
               type == Tag::PLAYTECH_ANNOTATION || type == Tag::CAPO || type == Tag::STRING_TUNINGS;
    } else if constexpr (loia::is_same_v<T, Symbol>) {
        return type == Tag::SYMBOL || type == Tag::HOOK || type == Tag::NOTEHEAD || type == Tag::SYSTEM_DIVIDER;
    } else if constexpr (loia::is_same_v<T, SystemText>) {
        return type == Tag::SYSTEM_TEXT || type == Tag::TRIPLET_FEEL;
    } else if constexpr (loia::is_same_v<T, TextBase>) {
        return is_text_base_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, TextLineBase>) {
        return is_text_line_base_concrete_type(type);
    } else if constexpr (loia::is_same_v<T, Tie>) {
        return type == Tag::TIE || type == Tag::LAISSEZ_VIB || type == Tag::PARTIAL_TIE;
    } else if constexpr (loia::is_same_v<T, VBox>) {
        return type == Tag::VBOX || type == Tag::TBOX || type == Tag::FBOX;
    } else {
        return T::classof(type);
    }
}

template <typename To, typename From>
bool is_classof(From *p) noexcept {
    using ResultType = loia::remove_pointer_t<To>;
    return p ? ResultType::classof(p) : false;
}

enum class CastMode {
    CHECK = 0, // should be correct; assert if still not
    BAD,       // known to be bad; don’t assert, we’ll fix it later
    MAYBE_BAD  // in this case it’s okay if type mismatch
};

template <typename To, typename From>
To item_cast(From from, CastMode mode = CastMode::CHECK) noexcept {
    if constexpr (loia::is_convertible_v<From, To>) {
        return static_cast<To>(from);
    } else {
        using Target = loia::remove_cv_t<loia::remove_pointer_t<To>>;
        To casted;
        if constexpr (requires {
                          static_cast<To>(from);
                          item_type_allows<Target>(from);
                      }) {
            const bool matches = from && item_type_allows<Target>(from);
            casted = matches ? static_cast<To>(from) : nullptr;
        } else {
            static_assert(loia::is_same_v<To, void>, "item_cast target must satisfy item_type_allows");
        }
        if (mode == CastMode::CHECK) {
            if (!(casted || !from)) {
                report_bad_cast(type_name<From>(), type_name<To>(), __FILE__, __LINE__);
            }
            LOIA_DEBUG_ASSERT(casted || !from);
        }
        return casted;
    }
}
} // namespace engrave::score

export namespace engrave::score::rtti {
/* ===============================================
This visitor to foreaching the list of given types
How to use:
1. Make types list:
using SomeTypeList = TypeList<ItemA, ItemB>;

2. Create subclass like this, and implement the `doVisit` method:
struct FooVisitor : public rtti::Visitor<FooVisitor>
{
public:
    template<typename T>
    static bool doVisit(EngravingItem* item, ...)
    {
        if (T::classof(item)) {
            ...
            return true;
        }
        return false;
    }
};

3. Call the `visit` method:

FooVisitor::visit(SomeTypeList {}, item, ...);

*/

template <typename... Types>
struct TypeList {};

template <typename Impl>
struct Visitor {
    enum Policy { MAY_BE_NOT_FOUND = 0, SHOULD_BE_FOUND };

    template <typename... Types, typename... Args>
    static bool visit(TypeList<Types...> types, Args &&...args) {
        return visit(Policy::MAY_BE_NOT_FOUND, types, loia::forward<Args>(args)...);
    }

    template <typename... Types, typename... Args>
    static bool visit(Policy policy, TypeList<Types...> types, Args &&...args) {
        bool found = visit_helper(types, loia::forward<Args>(args)...);
        if (policy == Policy::SHOULD_BE_FOUND) {
            DO_ASSERT(found);
        }
        return found;
    }

private:
    template <typename... Args>
    static bool visit_helper(TypeList<>, Args &&...) {
        return false;
    }

    template <class Head, class... Tail, typename... Args>
    static bool visit_helper(TypeList<Head, Tail...>, Args &&...args) {
        bool found = Impl::template do_visit<Head>(args...);
        if (!found) {
            found = visit_helper(TypeList<Tail...>{}, loia::forward<Args>(args)...);
        }
        return found;
    }
};
} // namespace engrave::score::rtti

export namespace engrave::score {

// Process-wide unique stamps: equal stamps imply equal content, even across
// copies, rollbacks and different scores.
loia::u64 next_content_revision() noexcept;

struct ScoreCheckpoint {
    struct Data;

    ScoreCheckpoint() noexcept;
    ScoreCheckpoint(ScoreCheckpoint &&) noexcept;
    ScoreCheckpoint &operator=(ScoreCheckpoint &&) noexcept;
    ~ScoreCheckpoint() noexcept;

    ScoreCheckpoint(const ScoreCheckpoint &) = delete;
    ScoreCheckpoint &operator=(const ScoreCheckpoint &) = delete;

    inline explicit operator bool() const noexcept { return data_.has_value(); }

    static ScoreCheckpoint capture(MasterScore &master);
    void rollback(MasterScore &master) &&;

    // What capture() had to copy; unchanged values share the previous checkpoint's images.
    struct Stats {
        loia::usize styles_copied = 0;
        loia::usize chord_lists_copied = 0;
        bool eid_register_copied = false;
    };

    Stats stats() const noexcept;

private:
    explicit ScoreCheckpoint(loia::Box<Data> data) noexcept;

    loia::Optional<loia::Box<Data>> data_;
};

} // namespace engrave::score

export namespace engrave::score {
struct EngravingConfiguration {
    bool read_external_images = false;

    EngravingConfiguration();

    loia::String default_style_file_path() const;
    loia::String part_style_file_path() const;

    SizeF default_page_size() const;

    Color default_color() const;
    Color note_background_color() const;

    bool dynamics_apply_to_all_voices() const;
    bool auto_update_fretboard_diagrams() const;

    bool allow_reading_images_from_outside_mscz() const;

    bool guitar_pro_import_experimental() const;
    bool negative_frets_allowed() const;
    void set_guitar_pro_multivoice_enabled(bool multi_voice);
    bool guitar_pro_multivoice_enabled() const;
    bool specific_slurs_layout_workaround() const;
    bool prefer_same_string_for_transpose() const;
    bool keep_dead_notes_unchanged_on_transpose() const;

private:
    bool multi_voice_ = false;
};
} // namespace engrave::score

export namespace engrave::score {

enum struct SourceCollection { SEGMENTS, MEASURES, STAVES };

// Runtime identity only. EIDs, not these handles, are stored in score files.
struct SourceHandle {
    loia::u64 document = 0;
    DomId id{};

    constexpr bool is_valid() const noexcept { return document != 0 && !id.is_null() && id.generation() != 0; }

    constexpr bool valid() const noexcept { return is_valid(); }

    explicit constexpr operator bool() const noexcept { return is_valid(); }

    friend constexpr auto operator<=>(const SourceHandle &, const SourceHandle &) noexcept = default;
};

static_assert(sizeof(SourceHandle) == 16 && alignof(SourceHandle) == 8);

// Actual collection membership, distinct from constructor parentage.
void source_child_added(EngravingObject &owner, EngravingObject *item);
void source_child_removed(EngravingObject &owner, EngravingObject *item);
void touch_source_subtree(EngravingObject &item);
bool source_attached(EngravingObject &item);
bool source_object(const EngravingObject &item);
void source_collection_cleared(EngravingObject &owner, SourceCollection collection);

} // namespace engrave::score

export namespace loia {
template <>
struct Hash<engrave::score::SourceHandle> {
    using is_avalanching = void;

    [[nodiscard]] inline u64 operator()(const engrave::score::SourceHandle &h) const noexcept {
        return hash_combine(hash_u64(h.document), Hash<engrave::score::DomId>{}(h.id));
    }
};
} // namespace loia

export namespace engrave::score {

//---------------------------------------------------------
//   @@ ConnectorInfo
///    Stores a general information on various connecting
///    elements (currently only spanners) including their
///    endpoints locations.
///    Base class of helper classes used to read and write
///    such elements.
//---------------------------------------------------------

struct ConnectorInfo {

public:
    ConnectorInfo(const EngravingItem *current, int track = -1, Fraction = {-1, 1});
    ConnectorInfo(const Score *score, const Location &current_location);
    virtual ~ConnectorInfo() = default;

    inline ConnectorInfo *prev() const { return prev_; }

    inline ConnectorInfo *next() const { return next_; }

    ConnectorInfo *start();
    ConnectorInfo *end();

    inline ElementType type() const { return type_; }

    inline const Location &location() const { return current_loc_; }

    bool connect(ConnectorInfo *other);
    bool finished() const;

    // for reconnection of broken connectors
    int connection_distance(const ConnectorInfo &c2) const;
    void force_connect(ConnectorInfo *c2);

    inline bool has_previous() const { return prev_loc_.measure() != loia::min_value<int>(); }

    inline bool has_next() const { return next_loc_.measure() != loia::min_value<int>(); }

    inline bool is_start() const { return !has_previous() && has_next(); }

    inline bool is_middle() const { return has_previous() && has_next(); }

    inline bool is_end() const { return has_previous() && !has_next(); }

protected:

    void update_location(const EngravingItem *e, Location &i, bool clipboardmode);
    void update_current_info(bool clipboardmode);

    inline bool current_updated() const { return current_updated_; }

    inline void set_current_updated(bool v) { current_updated_ = v; }

    ConnectorInfo *find_first();
    const ConnectorInfo *find_first() const;
    ConnectorInfo *find_last();
    const ConnectorInfo *find_last() const;

    ElementType type_ = ElementType::INVALID;
    Location current_loc_;
    Location prev_loc_ = Location::absolute();
    Location next_loc_ = Location::absolute();

    ConnectorInfo *prev_ = nullptr;
    ConnectorInfo *next_ = nullptr;

private:
    bool finished_left() const;
    bool finished_right() const;

    static int ordered_connection_distance(const ConnectorInfo &c1, const ConnectorInfo &c2);

    const EngravingItem *current_ = nullptr;
    bool current_updated_ = false;
    const Score *score_ = nullptr;
};
} // namespace engrave::score

export namespace engrave::score {

struct LinkGroup {
    loia::SmallVec<DomId, 2> members;
    loia::u32 next_free = 0;
};

static_assert(loia::is_nothrow_move_constructible_v<LinkGroup>);
static_assert(loia::is_nothrow_move_assignable_v<LinkGroup>);
static_assert(loia::is_nothrow_destructible_v<LinkGroup>);

struct LinkGroupPool {
    explicit LinkGroupPool(const DomPoolStore *dom_pool = nullptr);
    ~LinkGroupPool() noexcept;
    LinkGroupPool(const LinkGroupPool &) = delete;
    LinkGroupPool &operator=(const LinkGroupPool &) = delete;

    // 1-based group id; 0 means unlinked.
    loia::u32 create_group(DomId first, DomId second);
    void add_member(loia::u32 group_id, DomId member);
    void remove_member(loia::u32 group_id, DomId member) noexcept;
    loia::u32 merge_groups(loia::u32 dst_group_id, loia::u32 src_group_id);

    loia::usize group_size(loia::u32 group_id) const noexcept;
    bool contains(loia::u32 group_id, DomId member) const noexcept;
    SmallLinkList members(loia::u32 group_id) const;
    EngravingObject *main_element(loia::u32 group_id) const;

    inline loia::u32 live_group_count() const noexcept { return live_group_count_; }

private:
    friend struct CheckpointAccess;
    loia::u32 allocate_group();
    void free_group(loia::u32 group_id) noexcept;
    EngravingObject *resolve(DomId id) const noexcept;

    const DomPoolStore *dom_pool_ = nullptr;
    loia::Vec<LinkGroup> groups_; // index 0 is unused sentinel (group_id == 0 is unlinked)
    loia::u32 free_head_ = 0;
    loia::u32 live_group_count_ = 0;
};

} // namespace engrave::score
